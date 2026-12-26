#!/usr/bin/env python3
"""Analyze the size of converted OpenSK data and suggest compression opportunities.

Usage:
    python3 scripts/analyze_space.py [--dir DIR] [--top N]

    --dir DIR   converted data directory (default: ~/OpenSK-Vita-install or ~/OpenSK-Vita-data)
    --top N     show top N largest files (default: 20)
"""
import os, sys, argparse, collections

def human_size(n):
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024:
            return f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.1f} TB"

def main():
    ap = argparse.ArgumentParser(description="Analyze OpenSK converted data sizes")
    ap.add_argument("--dir", default=None, help="converted data directory")
    ap.add_argument("--top", type=int, default=20, help="show top N largest files")
    args = ap.parse_args()

    # Find data dir
    data_dir = args.dir
    if not data_dir:
        for cand in (os.path.expanduser("~/OpenSK-Vita-install"),
                     os.path.expanduser("~/OpenSK-Vita-data"),
                     os.path.expanduser("~/OpenSK-Vita-data/output")):
            if os.path.isdir(cand):
                data_dir = cand
                break
    if not data_dir or not os.path.isdir(data_dir):
        print("No converted data directory found. Use --dir DIR")
        sys.exit(1)

    print(f"Analyzing: {data_dir}\n")

    # Collect all files
    files = []
    for dirpath, _, fnames in os.walk(data_dir):
        for f in fnames:
            p = os.path.join(dirpath, f)
            try:
                sz = os.path.getsize(p)
            except OSError:
                continue
            rel = os.path.relpath(p, data_dir)
            files.append((rel, sz))

    total = sum(sz for _, sz in files)
    print(f"Total: {len(files)} files, {human_size(total)}\n")

    # By extension
    by_ext = collections.defaultdict(int)
    for rel, sz in files:
        ext = os.path.splitext(rel)[1].lower() or "(no ext)"
        by_ext[ext] += sz
    print("=== By extension ===")
    for ext, sz in sorted(by_ext.items(), key=lambda x: -x[1]):
        pct = 100 * sz / total if total else 0
        print(f"  {ext:12s} {human_size(sz):>12s}  ({pct:5.1f}%)")
    print()

    # By top-level directory
    by_dir = collections.defaultdict(int)
    for rel, sz in files:
        parts = rel.split(os.sep)
        top = parts[0] if len(parts) > 1 else "(root)"
        by_dir[top] += sz
    print("=== By top-level directory ===")
    for d, sz in sorted(by_dir.items(), key=lambda x: -x[1]):
        pct = 100 * sz / total if total else 0
        print(f"  {d:20s} {human_size(sz):>12s}  ({pct:5.1f}%)")
    print()

    # Top N largest files
    print(f"=== Top {args.top} largest files ===")
    for rel, sz in sorted(files, key=lambda x: -x[1])[:args.top]:
        print(f"  {human_size(sz):>12s}  {rel}")
    print()

    # Compression analysis
    print("=== Compression analysis ===")
    # Identify .osk files (likely already compressed)
    osk_files = [(r, s) for r, s in files if r.endswith(".osk")]
    osk_total = sum(s for _, s in osk_files)
    print(f"  .osk files: {len(osk_files)} files, {human_size(osk_total)} ({100*osk_total/total:.1f}% of total)")
    print(f"  .osk are likely already compressed (zstd/lz4). Re-compression unlikely to help.")

    # Identify uncompressed files
    uncompressed_exts = {".txt", ".json", ".xml", ".csv", ".cfg", ".ini", ".log", ".py", ".sh"}
    unc_files = [(r, s) for r, s in files if os.path.splitext(r)[1].lower() in uncompressed_exts]
    unc_total = sum(s for _, s in unc_files)
    if unc_total > 0:
        print(f"  Uncompressed text files: {len(unc_files)} files, {human_size(unc_total)}")
        print(f"    → Could be compressed with gzip/zstd for storage.")

    # Identify duplicate-ish files (same name in different dirs)
    name_counts = collections.Counter(os.path.basename(r) for r, _ in files)
    dupes = {n: c for n, c in name_counts.items() if c > 1}
    if dupes:
        print(f"  Duplicate filenames: {len(dupes)} names appear in multiple directories")
        for n, c in sorted(dupes.items(), key=lambda x: -x[1])[:10]:
            print(f"    {n}: {c} copies")

    # Suggest compression targets
    print()
    print("=== Compression suggestions ===")
    print("  1. .osk files are already compressed (zstd). Further compression unlikely.")
    print("  2. Text/config files (.txt, .cfg, .json) could be gzip'd (~5-10x reduction).")
    print("  3. Audio files (.osk containing audio) are the largest — consider lower bitrate.")
    print("  4. Texture data in .osk could use ASTC instead of BC (smaller on mobile).")
    print("  5. Mesh data could use Draco compression (lossy, smaller).")
    print("  6. Voice files (voices_*.osk, ~2.3GB) are the biggest single category.")
    print("     → --no-extra-voices saves ~2.3 GB (loses non-quest voices).")
    print("  7. PVS (pvs.osk) is optional and takes 1-2 hours to convert.")
    print("     → --skip pvs saves conversion time; game runs without it (slower in cities).")

if __name__ == "__main__":
    main()
