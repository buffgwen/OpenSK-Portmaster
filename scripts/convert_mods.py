#!/usr/bin/env python3
"""Convert Skyrim mods to OpenSK format and sort by load order.

Usage:
    python3 scripts/convert_mods.py --mods DIR1 [DIR2 ...] --out DIR [--sort loot|deps|alpha] [--masterlist FILE]

    --mods DIR     one or more mod directories (each containing .esp/.esm + assets)
    --out DIR      output directory for converted mod data
    --sort METHOD  load order sorting: loot (LOOT masterlist), deps (ESP/ESM deps), alpha (alphabetical)
    --masterlist F path to LOOT masterlist.yaml (optional, for loot sorting)
    --compress     compress output with zstd

Converts:
    - Loose assets (textures, meshes, sounds) → copied as-is
    - Plugin files (.esp/.esm/.esl) → copied + dependency analysis
    - Generates mod_manifest.txt with load order
    - Sorts mods by dependencies or LOOT rules

SKSE Integration:
    SKSE is a Windows DLL that hooks TESV.exe. OpenSK does not run TESV.exe.
    SKSE plugins CANNOT run directly. However, SKSE's Papyrus extensions could
    be replicated in OpenSK's Papyrus VM. See docs/skse-mod-analysis.md.
"""
import os, sys, argparse, collections, struct, shutil, time

def human_size(n):
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024:
            return f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.1f} TB"

def read_esp_masters(path):
    """Read master dependencies from an ESP/ESM file."""
    masters = []
    try:
        with open(path, "rb") as f:
            # Read TES4 record header
            magic = f.read(4)
            if magic != b"TES4":
                return masters
            # Skip to data size (offset 4-8)
            data_size = struct.unpack("<I", f.read(4))[0]
            # Skip flags (4 bytes) + formid (4 bytes) + version control (4 bytes)
            f.read(12)
            # Read subrecords
            pos = 0
            while pos < data_size:
                sub_type = f.read(4)
                if not sub_type:
                    break
                sub_size = struct.unpack("<I", f.read(4))[0]
                sub_data = f.read(sub_size)
                pos += 8 + sub_size
                if sub_type == b"MAST":
                    # Master file name (null-terminated string)
                    name = sub_data.split(b"\x00")[0].decode("utf-8", errors="replace")
                    if name:
                        masters.append(name)
    except (OSError, struct.error):
        pass
    return masters

def sort_by_deps(mods):
    """Sort mods by ESP/ESM master dependencies (topological sort)."""
    # Build dependency graph
    # mod_name -> list of master dependencies
    deps = {}
    for mod in mods:
        mod_name = os.path.basename(mod)
        esp_files = []
        for dirpath, _, fnames in os.walk(mod):
            for f in fnames:
                if f.lower().endswith((".esp", ".esm", ".esl")):
                    esp_files.append(os.path.join(dirpath, f))
        all_masters = set()
        for esp in esp_files:
            for m in read_esp_masters(esp):
                all_masters.add(m.lower())
        deps[mod_name] = all_masters

    # Topological sort
    # A mod that is a master of another must come first
    mod_names = [os.path.basename(m) for m in mods]
    mod_name_to_path = {os.path.basename(m): m for m in mods}

    # Build adjacency: mod A depends on mod B if B is a master of A
    # (i.e., A's ESP lists B as a master)
    in_degree = {name: 0 for name in mod_names}
    adj = {name: [] for name in mod_names}

    for name, masters in deps.items():
        for master in masters:
            # Find which mod provides this master
            for other_name in mod_names:
                if other_name.lower() == master or other_name.lower().replace(".esp", ".esm") == master:
                    if other_name != name:
                        adj[other_name].append(name)
                        in_degree[name] += 1
                    break

    # Kahn's algorithm
    from collections import deque
    queue = deque([n for n in mod_names if in_degree[n] == 0])
    result = []
    while queue:
        node = queue.popleft()
        result.append(node)
        for neighbor in adj[node]:
            in_degree[neighbor] -= 1
            if in_degree[neighbor] == 0:
                queue.append(neighbor)

    # Add any remaining (cyclic deps) in alphabetical order
    for name in mod_names:
        if name not in result:
            result.append(name)

    return [mod_name_to_path[n] for n in result]

def sort_by_loot(mods, masterlist_path=None):
    """Sort mods using LOOT masterlist (simple dependency-based sort)."""
    # For now, fall back to dependency sort
    # Full LOOT integration requires libloot (Rust) which is not available on Linux
    print("  Note: LOOT library not available on Linux. Using dependency-based sort.")
    print("  For full LOOT sorting, use LOOT GUI on Windows or build libloot from source.")
    return sort_by_deps(mods)

def convert_mod(mod_dir, out_dir, compress=False):
    """Convert a mod to OpenSK format (asset override mode)."""
    import shutil, subprocess

    os.makedirs(out_dir, exist_ok=True)

    # 1. Copy loose assets (textures, meshes, sounds) as-is
    for subdir in ("textures", "meshes", "sounds", "music", "voices", "scripts"):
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

    # 2. Copy plugin files
    for ext in (".esp", ".esm", ".esl"):
        for dirpath, _, fnames in os.walk(mod_dir):
            for f in fnames:
                if f.lower().endswith(ext):
                    src_f = os.path.join(dirpath, f)
                    dst_f = os.path.join(out_dir, "plugins", f)
                    os.makedirs(os.path.dirname(dst_f), exist_ok=True)
                    shutil.copy2(src_f, dst_f)

    # 3. Write mod manifest
    manifest_path = os.path.join(out_dir, "mod_manifest.txt")
    with open(manifest_path, "w") as m:
        m.write(f"# OpenSK mod converted data\n")
        m.write(f"mod_dir {mod_dir}\n")
        m.write(f"converted {time.strftime('%Y-%m-%d %H:%M:%S')}\n")
        for ext in (".esp", ".esm", ".esl"):
            for dirpath, _, fnames in os.walk(mod_dir):
                for f in fnames:
                    if f.lower().endswith(ext):
                        masters = read_esp_masters(os.path.join(dirpath, f))
                        m.write(f"plugin {f}")
                        if masters:
                            m.write(f" masters={','.join(masters)}")
                        m.write("\n")
        # List asset files
        for subdir in ("textures", "meshes", "sounds", "music", "voices", "scripts"):
            d = os.path.join(out_dir, subdir)
            if os.path.isdir(d):
                for dirpath, _, fnames in os.walk(d):
                    for f in fnames:
                        rel = os.path.relpath(os.path.join(dirpath, f), out_dir)
                        m.write(f"asset {rel}\n")

    # 4. Compress if requested
    if compress:
        for dirpath, _, fnames in os.walk(out_dir):
            for f in fnames:
                p = os.path.join(dirpath, f)
                if f.endswith((".osk", ".dds", ".nif", ".wav", ".xwm", ".fuz", ".esp", ".esm")):
                    try:
                        subprocess.run(["zstd", "-f", "-q", p], check=True, capture_output=True)
                        os.remove(p)
                    except (FileNotFoundError, subprocess.CalledProcessError):
                        pass

    print(f"  Converted: {mod_dir} -> {out_dir}")

def main():
    ap = argparse.ArgumentParser(description="Convert Skyrim mods to OpenSK format and sort by load order")
    ap.add_argument("--mods", nargs="+", required=True, help="mod directories")
    ap.add_argument("--out", required=True, help="output directory for converted mod data")
    ap.add_argument("--sort", choices=["loot", "deps", "alpha"], default="deps",
                    help="load order sorting method (default: deps)")
    ap.add_argument("--masterlist", default=None, help="path to LOOT masterlist.yaml")
    ap.add_argument("--compress", action="store_true", help="compress output with zstd")
    ap.add_argument("--report", action="store_true", help="print detailed report")
    args = ap.parse_args()

    mods = args.mods
    for m in mods:
        if not os.path.isdir(m):
            print(f"Mod directory not found: {m}")
            sys.exit(1)

    # Sort mods
    print(f"Sorting {len(mods)} mod(s) by {args.sort}...")
    if args.sort == "alpha":
        sorted_mods = sorted(mods)
    elif args.sort == "loot":
        sorted_mods = sort_by_loot(mods, args.masterlist)
    else:
        sorted_mods = sort_by_deps(mods)

    print("Load order:")
    for i, m in enumerate(sorted_mods, 1):
        print(f"  {i}. {os.path.basename(m)}")

    # Convert each mod
    os.makedirs(args.out, exist_ok=True)
    for i, mod in enumerate(sorted_mods, 1):
        mod_name = os.path.basename(mod)
        out_dir = os.path.join(args.out, f"{i:03d}_{mod_name}")
        print(f"\n[{i}/{len(sorted_mods)}] Converting {mod_name}...")
        convert_mod(mod, out_dir, compress=args.compress)

    # Write load order manifest
    manifest_path = os.path.join(args.out, "load_order.txt")
    with open(manifest_path, "w") as f:
        f.write("# OpenSK mod load order\n")
        f.write(f"# Sorted by: {args.sort}\n")
        f.write(f"# Generated: {time.strftime('%Y-%m-%d %H:%M:%S')}\n")
        for i, mod in enumerate(sorted_mods, 1):
            f.write(f"{i:03d} {os.path.basename(mod)}\n")
    print(f"\nLoad order written to: {manifest_path}")

    # Report
    if args.report:
        total = 0
        for dirpath, _, fnames in os.walk(args.out):
            for f in fnames:
                total += os.path.getsize(os.path.join(dirpath, f))
        print(f"\nTotal converted size: {human_size(total)}")

if __name__ == "__main__":
    main()
