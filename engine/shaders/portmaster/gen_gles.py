#!/usr/bin/env python3
"""Translate OpenSK's Cg shaders to GLSL ES 3.00 and emit the PortMaster shader library.

Usage:
  gen_gles.py --cg DIR --out-c FILE [--cc cc] [--many-lights]

The output C file contains:
  * osk_pm_program_table[]: the same text table gfmxcheck's program_table.py writes, used by the
    portmaster GLES backend for shader reflection (attributes, uniforms, samplers).
  * osk_pm_glsl_sources[]: name -> GLSL ES 3.00 source, sorted by name for binary search.

Only Cg features used by the engine are handled; unknown syntax fails loudly at build time.
"""
import argparse
import glob
import importlib.util
import os
import re
import subprocess
import sys

TOKEN = re.compile(r"[A-Za-z_]\w*|0[xX][0-9a-fA-F]+[uUlL]*|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?[fFhH]?|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||\+\+|--|\+=|-=|\*=|/=|%=|&=|\|=|\^=|\S")

TYPE_MAP_STRICT = {
    "float": "float", "half": "float", "fixed": "float",
    "float2": "vec2", "half2": "vec2", "fixed2": "vec2",
    "float3": "vec3", "half3": "vec3", "fixed3": "vec3",
    "float4": "vec4", "half4": "vec4", "fixed4": "vec4",
    "int2": "ivec2", "int3": "ivec3", "int4": "ivec4",
    "bool2": "bvec2", "bool3": "bvec3", "bool4": "bvec4",
    "sampler2D": "sampler2D", "samplerCUBE": "samplerCube",
    "float4x4": "mat4",
}
# Lax variant: faithful to the Cg types. What the shader author wrote as float stays highp
# (world positions, hardware-interpolated UVs, shadow UVs); what they wrote as half/fixed runs
# at mediump, which is both what the Vita did and the fast path on Mali/Adreno fragment units.
TYPE_MAP_LAX = {
    "float": "highp float", "half": "mediump float", "fixed": "mediump float",
    "float2": "highp vec2", "half2": "mediump vec2", "fixed2": "mediump vec2",
    "float3": "highp vec3", "half3": "mediump vec3", "fixed3": "mediump vec3",
    "float4": "highp vec4", "half4": "mediump vec4", "fixed4": "mediump vec4",
    "int2": "ivec2", "int3": "ivec3", "int4": "ivec4",
    "bool2": "bvec2", "bool3": "bvec3", "bool4": "bvec4",
    "sampler2D": "sampler2D", "samplerCUBE": "samplerCube",
    "float4x4": "mat4",
}
TYPE_MAP = TYPE_MAP_STRICT
CAST_TYPES = {"float", "int", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4", "bvec2", "bvec3", "bvec4"}
UNARY = {"+", "-", "!", "~", "++", "--"}

QUALIFIERS = {"uniform", "in", "out", "inout", "const", "static", "varying", "inline"}


class Param:
    def __init__(self):
        self.quals = []
        self.type = ""
        self.name = ""
        self.dims = []
        self.semantic = ""


class Func:
    def __init__(self, ret, name, params, semantic, body):
        self.ret = ret
        self.name = name
        self.params = params
        self.semantic = semantic
        self.body = body


def match(tokens, i, open_, close):
    depth = 0
    while True:
        if tokens[i] == open_:
            depth += 1
        elif tokens[i] == close:
            depth -= 1
            if depth == 0:
                return i
        i += 1


def split_commas(tokens):
    out, cur, depth = [], [], 0
    for t in tokens:
        if t in "([{":
            depth += 1
        elif t in ")]}":
            depth -= 1
        if t == "," and depth == 0:
            out.append(cur)
            cur = []
        else:
            cur.append(t)
    if cur:
        out.append(cur)
    return out


def parse_param(tokens):
    p = Param()
    toks = list(tokens)
    i = 0
    while i < len(toks) and toks[i] in QUALIFIERS:
        p.quals.append(toks[i])
        i += 1
    if i + 1 >= len(toks):
        raise ValueError("bad parameter: " + " ".join(tokens))
    p.type = toks[i]
    p.name = toks[i + 1]
    i += 2
    while i < len(toks) and toks[i] == "[":
        j = match(toks, i, "[", "]")
        p.dims.append("".join(toks[i + 1:j]))
        i = j + 1
    if i < len(toks) and toks[i] == ":":
        p.semantic = "".join(toks[i + 1:])
    return p


def parse_source(text):
    tokens = TOKEN.findall(text)
    globals_, functions = [], {}
    i = 0
    while i < len(tokens):
        if tokens[i] == ";":
            i += 1
            continue
        # find a function header or the end of a declaration
        j = i
        func_found = False
        while j < len(tokens):
            t = tokens[j]
            if t in (";", "=", "{"):
                break
            if t == "(" and j > i and tokens[j - 1] != "BUFFER":
                end = match(tokens, j, "(", ")")
                k = end + 1
                sem = ""
                while k < len(tokens) and tokens[k] not in "{;":
                    if tokens[k] != ":":
                        sem += tokens[k]
                    k += 1
                if k < len(tokens) and tokens[k] == "{":
                    stop = match(tokens, k, "{", "}")
                    name = tokens[j - 1]
                    ret = tokens[j - 2]
                    params = [parse_param(p) for p in split_commas(tokens[j + 1:end]) if p != ["void"]]
                    functions[name] = Func(ret, name, params, sem, tokens[k + 1:stop])
                    i = stop + 1
                    func_found = True
                    break
                j = end + 1
                continue
            j += 1
        if func_found:
            continue
        j = i
        while j < len(tokens) and tokens[j] != ";":
            j += 1
        globals_.append(tokens[i:j])
        i = j + 1
    return globals_, functions


def canonical_type(t):
    if t not in TYPE_MAP:
        raise ValueError("unknown type " + t)
    return TYPE_MAP[t]


def clean_number(tok):
    if tok and tok[-1] in "fFhH" and re.fullmatch(r"(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?[fFhH]", tok):
        return tok[:-1]
    return tok


def scan_operand(tokens, i):
    """End index of a Cg unary expression starting at tokens[i] (for a C-style cast operand)."""
    n = len(tokens)
    while i < n and tokens[i] in UNARY:
        i += 1
    if i >= n:
        return i
    t = tokens[i]
    if t == "(":
        i = match(tokens, i, "(", ")") + 1
    elif re.match(r"[A-Za-z_]", t) or re.match(r"\d", t) or t.startswith("."):
        i += 1
    else:
        raise ValueError("cannot parse cast operand at " + " ".join(tokens[max(0, i - 4):i + 8]))
    while i < n:
        if tokens[i] == ".":
            i += 2
            if i < n and tokens[i] == "(":  # swizzle never calls, but keep safe
                pass
        elif tokens[i] == "[":
            i = match(tokens, i, "[", "]") + 1
        elif tokens[i] == "(":
            i = match(tokens, i, "(", ")") + 1
        else:
            break
    return i


def emit_args(args, ctx=None):
    return [xform(t, ctx) for t in args]


def xform(tokens, main_ctx=None):
    """Translate a token stream to GLSL ES 3.00 tokens."""
    out = []
    i = 0
    n = len(tokens)
    rename = main_ctx["rename"] if main_ctx else {}
    while i < n:
        t = tokens[i]
        if t == "return" and main_ctx and main_ctx.get("rewrite_return"):
            # main returns the fragment colour
            j = i + 1
            depth = 0
            while j < n:
                if tokens[j] in "([":
                    depth += 1
                elif tokens[j] in ")]":
                    depth -= 1
                elif tokens[j] == ";" and depth == 0:
                    break
                j += 1
            expr = xform(tokens[i + 1:j], main_ctx)
            if expr:
                out += ["osk_color", "="] + expr + [";", "return", ";"]
            else:
                out += ["return", ";"]
            i = j + 1
            continue
        if t in ("saturate", "lerp", "tex2D", "texCUBE", "tex2Dlod") and i + 1 < n and tokens[i + 1] == "(":
            end = match(tokens, i + 1, "(", ")")
            args = [a for a in split_commas(tokens[i + 2:end])]
            if t == "tex2Dlod":
                a = emit_args(args, main_ctx)
                if len(a) != 2:
                    raise ValueError("tex2Dlod argument count")
                out += ["textureLod", "("] + a[0] + [",", "("] + a[1] + [")", ".", "xy", ",", "("] + a[1] + [")", ".", "w", ")"]
            elif t == "saturate":
                a = emit_args(args, main_ctx)
                if len(a) != 1:
                    raise ValueError("saturate argument count")
                out += ["clamp", "(", "("] + a[0] + [")", ",", "0.0", ",", "1.0", ")"]
            elif t == "lerp":
                a = emit_args(args, main_ctx)
                if len(a) != 3:
                    raise ValueError("lerp argument count")
                out += ["mix", "("] + a[0] + [","] + a[1] + [","] + a[2] + [")"]
            else:  # tex2D / texCUBE
                a = emit_args(args, main_ctx)
                out += ["texture", "("] + a[0] + [","] + a[1] + [")"]
            i = end + 1
            continue
        if t == "mul" and i + 1 < n and tokens[i + 1] == "(":
            end = match(tokens, i + 1, "(", ")")
            args = split_commas(tokens[i + 2:end])
            if len(args) != 2:
                raise ValueError("mul argument count")
            a0 = args[0]
            a1 = xform(args[1], main_ctx)
            if len(a0) == 1 and a0[0].endswith("MVP"):
                m = a0[0]
                out += ["vec4", "("]
                for r in range(4):
                    if r:
                        out += [","]
                    out += ["dot", "(", m, "[", str(r), "]", ",", "("] + a1 + [")", ")"]
                out += [")"]
            else:
                out += ["(", "("] + xform(a0, main_ctx) + [")", "*", "("] + a1 + [")", ")"]
            i = end + 1
            continue
        if t == "(" and i + 2 < n and tokens[i + 2] == ")":
            # casts/constructors cannot carry a precision qualifier in GLSL ES (several drivers
            # reject it), so they always emit the plain type; the destination declaration's
            # precision applies instead
            cty = TYPE_MAP_STRICT.get(tokens[i + 1], tokens[i + 1])
            if cty in CAST_TYPES:
                end = scan_operand(tokens, i + 3)
                operand = xform(tokens[i + 3:end], main_ctx)
                out += [cty, "("] + operand + [")"]
                i = end
                continue
        if t in ("frac",):
            out.append("fract")
            i += 1
            continue
        if t in ("rsqrt",):
            out.append("inversesqrt")
            i += 1
            continue
        if t in TYPE_MAP:
            # constructor calls (type followed by '(') take the plain type, declarations the
            # (possibly qualified) mapped type
            if i + 1 < n and tokens[i + 1] == "(":
                out.append(TYPE_MAP_STRICT[t])
            else:
                out.append(TYPE_MAP[t])
            i += 1
            continue
        if t in ("samplerCUBE",):
            out.append("samplerCube")
            i += 1
            continue
        if re.match(r"(?:\d+\.\d*|\.\d+|\d+)", t) and t[-1] in "fFhH":
            out.append(clean_number(t))
            i += 1
            continue
        if t in rename and not (out and out[-1] == "."):
            out.append(rename[t])
            i += 1
            continue
        if t == "const":
            i += 1
            continue
        out.append(t)
        i += 1
    return out


def translate(path, cc, defines, stage, lax=False):
    global TYPE_MAP
    TYPE_MAP = TYPE_MAP_LAX if lax else TYPE_MAP_STRICT
    text = subprocess.run(cc + ["-E", "-P", "-x", "c", "-w", "-I", os.path.dirname(path)] + defines + [path],
                          check=True, capture_output=True, text=True).stdout
    globals_, functions = parse_source(text)
    pre = []
    post = []
    blocks = []
    # global declarations
    for decl in globals_:
        if not decl:
            continue
        # uniform ... : BUFFER[n];
        try:
            p = parse_param(decl)
        except ValueError:
            # skip a stray const or other declaration by translating it as-is
            post_line = " ".join(xform(decl)) + ";"
            pre.append(post_line)
            continue
        if "uniform" in p.quals:
            ty = p.type
            nm = p.name
            dims = "".join("[%s]" % d for d in p.dims)
            buf = re.match(r"BUFFER\[(\d+)\]", p.semantic or "")
            if ty == "float4x4":
                pre.append("uniform %s %s[4];" % (canonical_type("float4"), nm))
            elif buf:
                n = int(buf.group(1))
                arr = p.dims[0] if p.dims else "1"
                if n == 0:
                    blocks.append(("OskFrameBlock", nm, arr))
                elif n == 1:
                    blocks.append(("OskMatBlock", nm, arr))
                else:
                    raise ValueError("unsupported uniform buffer %d for %s" % (n, nm))
            elif ty.startswith("sampler"):
                pre.append("uniform %s %s%s;" % (canonical_type(ty), nm, dims))
            else:
                pre.append("uniform %s %s%s;" % (canonical_type(ty), nm, dims))
        else:
            pre.append(" ".join(xform(decl)) + ";")

    if stage == "v":
        entry = "main"
        if entry not in functions:
            raise ValueError("no main in " + path)
    else:
        entry = "main"
        if entry not in functions:
            raise ValueError("no main in " + path)

    # translate all functions except main
    for name, fn in functions.items():
        if name == "main":
            continue
        params = []
        for p in fn.params:
            quals = [q for q in p.quals if q in ("out", "inout", "const")]
            if "uniform" in p.quals:
                # Cg allows uniform on algorithm parameters; GLSL has no such qualifier
                pass
            ty = canonical_type(p.type) if p.type != "float4x4" else "mat4"
            dims = "".join("[%s]" % d for d in p.dims)
            params.append(" ".join(quals + [ty, p.name + dims]))
        ret = "void" if fn.ret == "void" else canonical_type(fn.ret)
        body = xform(fn.body)
        post.append("%s %s(%s)\n{\n%s\n}" % (ret, fn.name, ", ".join(params), " ".join(body)))

    # main
    main = functions["main"]
    rename = {}
    extra_globals = []
    says_ok = True
    for p in main.params:
        ty = p.type
        is_uniform = "uniform" in p.quals
        is_out = "out" in p.quals
        is_sampler = ty.startswith("sampler")
        sem = p.semantic or ""
        dims = "".join("[%s]" % d for d in p.dims)
        if is_sampler:
            unit = ""
            if sem.startswith("TEXUNIT"):
                unit = " /* TEXUNIT%s */" % sem[7:]
            extra_globals.append("uniform %s %s%s;%s" % (canonical_type(ty), p.name, dims, unit))
        elif is_uniform:
            if ty == "float4x4":
                extra_globals.append("uniform %s %s[4];" % (canonical_type("float4"), p.name))
            else:
                extra_globals.append("uniform %s %s%s;" % (canonical_type(ty), p.name, dims))
        elif stage == "v":
            if is_out:
                if sem == "POSITION":
                    rename[p.name] = "gl_Position"
                else:
                    vn = "osk_v_" + sem
                    extra_globals.append("out %s %s;" % (canonical_type(ty), vn))
                    rename[p.name] = vn
            else:
                # vertex attribute
                extra_globals.append("in %s %s%s;" % (canonical_type(ty), p.name, dims))
        else:  # fragment
            if is_out:
                if sem == "DEPTH":
                    rename[p.name] = "gl_FragDepth"
                else:
                    vn = "osk_v_" + sem
                    extra_globals.append("out %s %s;" % (canonical_type(ty), vn))
                    rename[p.name] = vn
            else:
                if sem == "WPOS":
                    rename[p.name] = "gl_FragCoord"
                elif sem:
                    vn = "osk_v_" + sem
                    extra_globals.append("in %s %s;" % (canonical_type(ty), vn))
                    rename[p.name] = vn
                else:
                    # a plain input on a fragment program: attribute? treat as varying name
                    extra_globals.append("in %s %s%s;" % (canonical_type(ty), p.name, dims))
    returns_value = main.ret != "void"
    if returns_value:
        extra_globals.append("out %s osk_color;" % canonical_type(main.ret))
    ctx = {"rename": rename, "rewrite_return": returns_value}
    body = xform(main.body, ctx)
    if stage == "v":
        body += ["gl_Position", ".", "y", "=", "-", "gl_Position", ".", "y", ";",
                 "gl_Position", ".", "z", "=", "2.0", "*", "gl_Position", ".", "z", "-", "gl_Position", ".", "w", ";"]
    post.append("void main()\n{\n%s\n}" % " ".join(body))

    header = ["#version 300 es"]
    if stage == "f" and lax:
        header += ["precision mediump float;", "precision highp int;"]
    else:
        header += ["precision highp float;", "precision highp int;"]
    for bname, nm, arr in blocks:
        # lax fragment defaults to mediump, but the frame/material blocks carry world-space
        # values (camera position etc.): keep their members highp in both variants
        member_ty = "highp vec4" if lax else "vec4"
        header.append("layout(std140) uniform %s { %s %s[%s]; };" % (bname, member_ty, nm, arr))
    header += extra_globals
    # keep pre (global const declarations / blocks were filtered)
    glsl = "\n".join(header + pre + post) + "\n"
    return glsl


def c_escape(s):
    return (s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\r", ""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cg", required=True)
    ap.add_argument("--out-c", required=True)
    ap.add_argument("--cc", default="cc")
    ap.add_argument("--many-lights", action="store_true")
    args = ap.parse_args()

    cgdir = os.path.abspath(args.cg)
    sys.path.insert(0, os.path.join(cgdir, "..", "gfx", "gxmcheck"))
    spec = importlib.util.spec_from_file_location("program_table", os.path.join(cgdir, "..", "gfx", "gxmcheck", "program_table.py"))
    pt = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pt)

    defines = ["-DOSK_MANY_LIGHTS=1"] if args.many_lights else []
    vs = sorted(glob.glob(os.path.join(cgdir, "*_v.cg")))
    fs = sorted(glob.glob(os.path.join(cgdir, "*_f.cg")))
    programs = {}
    sources = {}
    sources_lax = {}
    errors = []
    for path in vs:
        name = os.path.splitext(os.path.basename(path))[0]
        try:
            sources[name] = translate(path, [args.cc], defines, "v")
            sources_lax[name] = translate(path, [args.cc], defines, "v", lax=True)
            programs[name] = pt.from_cg(path, [args.cc], defines)
        except Exception as e:
            errors.append((name, str(e)))
    over_fs = []
    for path in fs:
        name = os.path.splitext(os.path.basename(path))[0]
        try:
            sources[name] = translate(path, [args.cc], defines, "f")
            sources_lax[name] = translate(path, [args.cc], defines, "f", lax=True)
            programs[name] = pt.from_cg(path, [args.cc], defines)
        except Exception as e:
            errors.append((name, str(e)))
        # alpha-blended twins: same rule as engine/shaders/CMakeLists.txt
        try:
            txt = open(path, encoding="utf-8").read()
            base_inc = re.search(r'#include\s+"inc_(?:lit|litnm|effect|effect2|effect2_pal|membrane)_frag'
                                 r'[.]cg"|OSK_OUT', txt)
            if base_inc and not re.search(r"_(add|sum|mlp)_f$", name):
                oname = re.sub(r"_f$", "_over_f", name)
                glsl = translate(path, [args.cc], defines + ["-DOSK_OVER=1"], "f")
                glsl_lax = translate(path, [args.cc], defines + ["-DOSK_OVER=1"], "f", lax=True)
                pr = pt.from_cg(path, [args.cc], defines + ["-DOSK_OVER=1"])
                pr.name = oname
                sources[oname] = glsl
                sources_lax[oname] = glsl_lax
                programs[oname] = pr
                over_fs.append(oname)
        except Exception as e:
            errors.append((name + "_over_f", str(e)))
    if errors:
        for n, e in errors[:30]:
            print("ERROR %s: %s" % (n, e), file=sys.stderr)
        sys.exit(1)

    # program table
    table_lines = []
    for name in sorted(programs):
        p = programs[name]
        table_lines.append("program %s %s bytes=%d default=%d discard=%d" %
                           (p.name, p.stage, p.bytes, p.default, p.discard))
        table_lines += ["attr %s reg=%d comps=%d" % a for a in p.attrs]
        table_lines += ["uniform %s buffer=%d offset=%d type=%s comps=%d array=%d rows=%x" % u for u in p.uniforms]
        table_lines += ["sampler %s unit=%d cube=%d" % s for s in p.samplers]
        table_lines += ["%s %s" % ("out" if p.stage == "v" else "in", v) for v in p.varyings]

    outdir = os.path.dirname(os.path.abspath(args.out_c))
    if outdir:
        os.makedirs(outdir, exist_ok=True)
    with open(args.out_c, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* generated by engine/shaders/portmaster/gen_gles.py; do not edit */\n")
        f.write("const char *const osk_pm_program_table[] = {\n")
        for line in table_lines:
            if line and line[0] != "#":
                f.write('"%s",\n' % c_escape(line))
        f.write("0};\n")
        f.write("typedef struct OskPmGlsl { const char *name; const char *src; } OskPmGlsl;\n")
        f.write("const OskPmGlsl osk_pm_glsl_sources[] = {\n")
        for name in sorted(sources):
            f.write('{"%s",\n"%s"},\n' % (c_escape(name), c_escape(sources[name])))
        f.write("{0, 0}};\n")
        f.write("const OskPmGlsl osk_pm_glsl_sources_lax[] = {\n")
        for name in sorted(sources_lax):
            f.write('{"%s",\n"%s"},\n' % (c_escape(name), c_escape(sources_lax[name])))
        f.write("{0, 0}};\n")
    print("gen_gles: %d programs (%d over_f twins), %d GLSL sources (+%d lax)" % (len(programs), len(over_fs), len(sources), len(sources_lax)))


if __name__ == "__main__":
    main()
