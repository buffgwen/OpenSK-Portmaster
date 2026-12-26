#!/usr/bin/env python3
"""Analyze Skyrim mods for OpenSK compatibility and conversion.

Usage:
    python3 scripts/analyze_mods.py --mod DIR [--out DIR] [--report]

    --mod DIR    path to a mod folder (containing .esp/.esm, textures/, meshes/, scripts/, etc.)
    --out DIR    output directory for converted mod data (default: <mod>/converted)
    --report     print a detailed compatibility report

Analyzes:
    - Plugin files (.esp, .esm, .esl)
    - Textures (DDS, BC-compressed)
    - Meshes (NIF)
    - Scripts (PEX, PSC)
    - Sounds (WAV, XWM, FUZ)
    - SKSE plugin DLLs
    - Space usage and compression opportunities
"""
import os, sys, argparse, collections, struct

def human_size(n):
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024:
            return f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.1f} TB"

def scan_mod(mod_dir):
    """Scan a mod directory and categorize files."""
    categories = collections.defaultdict(list)
    for dirpath, _, fnames in os.walk(mod_dir):
        for f in fnames:
            p = os.path.join(dirpath, f)
            try:
                sz = os.path.getsize(p)
            except OSError:
                continue
            rel = os.path.relpath(p, mod_dir)
            ext = os.path.splitext(f)[1].lower()
            categories[ext].append((rel, sz))
    return categories

def analyze_plugins(categories):
    """Analyze ESP/ESM/ESL plugin files."""
    plugins = []
    for ext in (".esp", ".esm", ".esl"):
        for rel, sz in categories.get(ext, []):
            plugins.append((rel, sz, ext))
    return plugins

def analyze_textures(categories):
    """Analyze texture files."""
    textures = []
    for ext in (".dds", ".png", ".jpg", ".tga", ".bmp"):
        for rel, sz in categories.get(ext, []):
            textures.append((rel, sz, ext))
    return textures

def analyze_meshes(categories):
    """Analyze mesh files."""
    meshes = []
    for ext in (".nif", ".kf", ".kfa"):
        for rel, sz in categories.get(ext, []):
            meshes.append((rel, sz, ext))
    return meshes

def analyze_scripts(categories):
    """Analyze script files."""
    scripts = []
    for ext in (".pex", ".psc", ".pas"):
        for rel, sz in categories.get(ext, []):
            scripts.append((rel, sz, ext))
    return scripts

def analyze_sounds(categories):
    """Analyze sound files."""
    sounds = []
    for ext in (".wav", ".xwm", ".fuz", ".mp3", ".ogg"):
        for rel, sz in categories.get(ext, []):
            sounds.append((rel, sz, ext))
    return sounds

def analyze_skse(categories):
    """Analyze SKSE-related files."""
    skse_files = []
    seen = set()
    for ext in (".dll", ".so"):
        for rel, sz in categories.get(ext, []):
            key = (rel, sz)
            if key in seen:
                continue
            if "skse" in rel.lower() or "dll" in rel.lower() or "skse" in os.path.basename(rel).lower():
                skse_files.append((rel, sz, ext))
                seen.add(key)
    # Also check for SKSE plugin configs
    for ext in (".ini", ".json", ".toml"):
        for rel, sz in categories.get(ext, []):
            if "skse" in rel.lower():
                skse_files.append((rel, sz, ext))
    return skse_files

def report(mod_dir, categories):
    """Print a detailed compatibility report."""
    plugins = analyze_plugins(categories)
    textures = analyze_textures(categories)
    meshes = analyze_meshes(categories)
    scripts = analyze_scripts(categories)
    sounds = analyze_sounds(categories)
    skse = analyze_skse(categories)

    total = sum(sz for _, sz in [(r, s) for cat in categories.values() for r, s in cat])

    print(f"=== Mod Analysis: {os.path.basename(mod_dir)} ===")
    print(f"Total size: {human_size(total)}")
    print(f"Files: {sum(len(v) for v in categories.values())}")
    print()

    print("=== File types ===")
    for ext in sorted(categories, key=lambda e: -sum(s for _, s in categories[e])):
        sz = sum(s for _, s in categories[ext])
        print(f"  {ext:8s} {len(categories[ext]):5d} files  {human_size(sz):>12s}")
    print()

    if plugins:
        print(f"=== Plugins ({len(plugins)}) ===")
        for rel, sz, ext in plugins:
            print(f"  {ext:5s} {human_size(sz):>10s}  {rel}")
        print()

    if textures:
        print(f"=== Textures ({len(textures)}) ===")
        dds = [t for t in textures if t[2] == ".dds"]
        print(f"  DDS (BC-compressed): {len(dds)} files")
        other = [t for t in textures if t[2] != ".dds"]
        if other:
            print(f"  Other formats: {len(other)} files (may need conversion)")
        print(f"  Total texture size: {human_size(sum(s for _, s, _ in textures))}")
        print()

    if meshes:
        print(f"=== Meshes ({len(meshes)}) ===")
        print(f"  Total mesh size: {human_size(sum(s for _, s, _ in meshes))}")
        print()

    if scripts:
        print(f"=== Scripts ({len(scripts)}) ===")
        pex = [s for s in scripts if s[2] == ".pex"]
        psc = [s for s in scripts if s[2] == ".psc"]
        print(f"  Compiled (.pex): {len(pex)}")
        print(f"  Source (.psc): {len(psc)}")
        print()

    if sounds:
        print(f"=== Sounds ({len(sounds)}) ===")
        for ext in set(s[2] for s in sounds):
            ss = [s for s in sounds if s[2] == ext]
            print(f"  {ext}: {len(ss)} files, {human_size(sum(s for _, s, _ in ss))}")
        print()

    if skse:
        print(f"=== SKSE-related files ({len(skse)}) ===")
        for rel, sz, ext in skse:
            print(f"  {ext:5s} {human_size(sz):>10s}  {rel}")
        print()

    # Compatibility assessment
    print("=== Compatibility Assessment ===")
    issues = []
    if any(t[2] != ".dds" for t in textures):
        issues.append("Non-DDS textures found — need conversion to DDS/BC")
    if any(s[2] == ".pex" for s in scripts):
        issues.append("Compiled Papyrus scripts (.pex) — need decompilation or recompilation for OpenSK")
    if any(s[2] == ".dll" for s in skse):
        issues.append("SKSE DLL plugins found — cannot run on Linux/aarch64 (need porting)")
    if plugins:
        issues.append(f"{len(plugins)} plugin file(s) — need ESP/ESM record merging into OpenSK data")
    if sounds:
        issues.append(f"{len(sounds)} sound files — need conversion to OpenSK audio format")

    if issues:
        print("  Issues found:")
        for i in issues:
            print(f"    - {i}")
    else:
        print("  No obvious compatibility issues (basic check).")

    print()
    print("=== Worthiness Assessment ===")
    worth = "HIGH" if (textures or meshes or sounds) and not skse else "MEDIUM" if (textures or meshes) else "LOW"
    if skse and not (textures or meshes or sounds or plugins):
        worth = "NONE (SKSE-only optimization mod)"
    print(f"  Worthiness: {worth}")
    if worth == "HIGH":
        print("  → Mod has assets that can be overridden. Good candidate for Phase 1.")
    elif worth == "MEDIUM":
        print("  → Mod has some assets. Could be useful for Phase 1.")
    elif worth == "LOW":
        print("  → Mod has minimal assets. May not be worth converting.")
    else:
        print("  → SKSE-only optimization mod. Cannot run on OpenSK (no TESV.exe).")
        print("  → Consider replicating the optimization concept in OpenSK's engine.")
    print()

    print("=== SKSE Integration Feasibility ===")
    print("  SKSE is a Windows DLL that hooks into TESV.exe. OpenSK is a from-scratch")
    print("  engine that does not run TESV.exe. Therefore:")
    print("    1. SKSE DLL plugins CANNOT run directly (Windows x86, not Linux aarch64).")
    print("    2. SKSE's Papyrus extensions could be replicated in OpenSK's Papyrus VM.")
    print("    3. SKSE's native plugin API would need a Linux/aarch64 port.")
    print("    4. Save/load extensions would need OpenSK-specific implementation.")
    print("  Recommendation: Focus on ESP/ESM record merging and asset override first.")
    print("  SKSE integration is a long-term goal requiring significant engine work.")

    print()
    print("=== Mod Support Roadmap ===")
    print("  Phase 1: Asset override (textures, meshes, sounds) — LOOSE FILES")
    print("    - Load mod files from a 'mods/' directory, overriding base game data.")
    print("    - DDS textures: already supported (native S3TC/RGTC).")
    print("    - NIF meshes: need NIF→OpenSK mesh conversion.")
    print("    - Sounds: need conversion to OpenSK audio format.")
    print("  Phase 2: Plugin merging (ESP/ESM records)")
    print("    - Parse ESP/ESM records and merge into OpenSK's record database.")
    print("    - Requires extending the records converter.")
    print("  Phase 3: Script support (Papyrus)")
    print("    - Compile/decompile Papyrus scripts for OpenSK's VM.")
    print("    - Requires Papyrus compiler/decompiler integration.")
    print("  Phase 4: SKSE integration (long-term)")
    print("    - Replicate SKSE API in OpenSK.")
    print("    - Port SKSE plugins to Linux/aarch64.")
    print("    - Implement save/load extensions.")

def convert_mod(mod_dir, out_dir, compress=False):
    """Convert a mod to OpenSK format (asset override mode)."""
    import shutil, subprocess

    os.makedirs(out_dir, exist_ok=True)

    # 1. Copy loose assets (textures, meshes, sounds) as-is
    for subdir in ("textures", "meshes", "sounds", "music", "voices"):
        src = os.path.join(mod_dir, subdir)
        if os.path.isdir(src):
            dst = os.path.join(out_dir, subdir)
            os.makedirs(dst, exist_ok=True)
            for dirpath, _, fnames in os.walk(src):
                for f in fnames:
                    src_f = os.path.join(dirpath, f)
                    rel = os.path.relpath(src_f, src)
                    dst_f = os.path.join(dst, rel)
                    os.makedirs(os.path.dirname(dst_f), exist_ok=True)
                    shutil.copy2(src_f, dst_f)
            print(f"  Copied {subdir}/")

    # 2. Copy plugin files
    for ext in (".esp", ".esm", ".esl"):
        for dirpath, _, fnames in os.walk(mod_dir):
            for f in fnames:
                if f.lower().endswith(ext):
                    src_f = os.path.join(dirpath, f)
                    dst_f = os.path.join(out_dir, "plugins", f)
                    os.makedirs(os.path.dirname(dst_f), exist_ok=True)
                    shutil.copy2(src_f, dst_f)
                    print(f"  Copied plugin: {f}")

    # 3. Write mod manifest
    manifest_path = os.path.join(out_dir, "mod_manifest.txt")
    with open(manifest_path, "w") as m:
        m.write(f"# OpenSK mod converted data\n")
        m.write(f"mod_dir {mod_dir}\n")
        m.write(f"converted {__import__('time').strftime('%Y-%m-%d %H:%M:%S')}\n")
        for ext in (".esp", ".esm", ".esl"):
            for dirpath, _, fnames in os.walk(mod_dir):
                for f in fnames:
                    if f.lower().endswith(ext):
                        m.write(f"plugin {f}\n")
        # List asset files
        for subdir in ("textures", "meshes", "sounds", "music", "voices"):
            d = os.path.join(out_dir, subdir)
            if os.path.isdir(d):
                for dirpath, _, fnames in os.walk(d):
                    for f in fnames:
                        rel = os.path.relpath(os.path.join(dirpath, f), out_dir)
                        m.write(f"asset {rel}\n")
    print(f"  Wrote mod_manifest.txt")

    # 4. Compress if requested
    if compress:
        import subprocess
        for dirpath, _, fnames in os.walk(out_dir):
            for f in fnames:
                if f.endswith((".osk", ".dds", ".nif", ".wav", ".xwm", ".fuz")):
                    p = os.path.join(dirpath, f)
                    # Use zstd if available
                    try:
                        subprocess.run(["zstd", "-f", "-q", p], check=True, capture_output=True)
                        os.remove(p)
                        print(f"  Compressed: {f}")
                    except (FileNotFoundError, subprocess.CalledProcessError):
                        pass

    print(f"  Conversion complete: {out_dir}")


def main():
    ap = argparse.ArgumentParser(description="Analyze Skyrim mods for OpenSK compatibility")
    ap.add_argument("--mod", required=True, help="path to mod folder")
    ap.add_argument("--out", default=None, help="output directory for converted mod data")
    ap.add_argument("--report", action="store_true", help="print detailed report")
    ap.add_argument("--convert", action="store_true", help="convert mod to OpenSK format")
    ap.add_argument("--compress", action="store_true", help="compress output with zstd")
    args = ap.parse_args()

    mod_dir = args.mod
    if not os.path.isdir(mod_dir):
        print(f"Mod directory not found: {mod_dir}")
        sys.exit(1)

    categories = scan_mod(mod_dir)
    report(mod_dir, categories)

    if args.convert:
        out_dir = args.out or os.path.join(mod_dir, "converted")
        print()
        print("=== Converting mod ===")
        convert_mod(mod_dir, out_dir, compress=args.compress)

    if args.out:
        out_dir = args.out
        os.makedirs(out_dir, exist_ok=True)
        print(f"\nConversion output would go to: {out_dir}")
        print("(Mod conversion not yet implemented — this is analysis only)")

if __name__ == "__main__":
    main()
