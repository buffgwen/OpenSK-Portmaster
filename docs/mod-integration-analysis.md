# Mod Integration Analysis — /home/christian/Descargas/integrar/

Date: 2026-12-26

## Summary

9 mods analyzed. Most are SKSE (Windows DLL) plugins that hook into TESV.exe.
OpenSK is a from-scratch engine that does not run TESV.exe, so SKSE plugins
CANNOT run directly. However, some concepts and optimizations from these mods
could inform OpenSK development.

## Mod-by-mod analysis

### 1. Fast Decompress (1.5.0) — SKSE plugin
- **What it does**: Speeds up BSA archive decompression in TESV.exe.
- **OpenSK relevance**: NONE. OpenSK doesn't use BSA files; it uses .osk paks.
- **Verdict**: Not applicable.

### 2. Faster Archives (1.1.4) — SKSE plugin
- **What it does**: Speeds up archive loading in TESV.exe.
- **OpenSK relevance**: NONE. OpenSK has its own pak loading system.
- **Verdict**: Not applicable.

### 3. Faster Cell Lookup (1.7.3) — SKSE plugin
- **What it does**: Optimizes cell lookup in TESV.exe (hash table instead of linear search).
- **OpenSK relevance**: LOW. OpenSK already has efficient cell lookup (hash-based).
- **Verdict**: Not applicable — OpenSK already has this optimization.

### 4. Faster Lighting (1.0.6) — SKSE plugin
- **What it does**: Optimizes lighting calculations in TESV.exe.
- **OpenSK relevance**: LOW. OpenSK has its own lighting system.
- **Verdict**: Not applicable — OpenSK already has its own lighting.

### 5. Faster Loadscreens (1.1.3) — SKSE plugin
- **What it does**: Speeds up loading screens in TESV.exe.
- **OpenSK relevance**: MEDIUM. OpenSK has loading screens (ui/loadingmenu).
- **Verdict**: Conceptually useful. OpenSK could optimize loading screen rendering
  (reduce overdraw, cache loading screen textures). But the SKSE plugin itself
  cannot run on OpenSK.

### 6. Faster Shadows (1.1.7) — SKSE plugin
- **What it does**: Optimizes shadow rendering in TESV.exe.
- **OpenSK relevance**: MEDIUM. OpenSK has shadow rendering (shadow quality
  settings, tile-based shadow maps).
- **Verdict**: Conceptually useful. OpenSK already has configurable shadow quality.
  The mod's techniques (reduced shadow map resolution, simplified shadow shaders)
  could inform OpenSK's shadow system. But the SKSE plugin itself cannot run.

### 7. Lightened Skyrim LE (1.03) — Asset reduction mod
- **What it does**: Removes unused assets (meshes, textures, sounds) to reduce
  file size and memory usage.
- **OpenSK relevance**: HIGH. OpenSK's converted data is ~7GB. Removing unused
  assets could reduce this significantly.
- **Verdict**: CONCEPTUALLY APPLICABLE. The converter could skip unused assets
  during conversion. This would require:
  1. Identifying unused assets (meshes/textures/sounds not referenced by any
     cell, NPC, quest, etc.).
  2. Skipping them during conversion.
  3. Reducing the output size.
- **Estimated savings**: 10-30% of converted data size.

### 8. Multithreaded Physics NG (1.2.2) — SKSE plugin
- **What it does**: Adds multithreading to Skyrim's physics (Havok).
- **OpenSK relevance**: LOW. OpenSK already has job workers (T-CPU60) and
  multithreaded physics is already in the engine.
- **Verdict**: Not applicable — OpenSK already has this.

### 9. Skyrim CPU Optimizations (1.1.0) — SKSE plugin
- **What it does**: Optimizes CPU usage in TESV.exe.
- **OpenSK relevance**: LOW. OpenSK has its own CPU optimizations (job workers,
  LOD, occlusion culling, etc.).
- **Verdict**: Not applicable — OpenSK already has this.

## Mods worth integrating into OpenSK

### High value
1. **Lightened Skyrim LE** — Reduce converted data size by skipping unused assets.
   - Could be integrated into the converter (skip unused meshes/textures/sounds).
   - Estimated savings: 10-30% of ~7GB = 0.7-2.1 GB.

### Medium value (conceptual)
2. **Faster Shadows** — Inform OpenSK's shadow system optimization.
   - OpenSK already has configurable shadow quality (0-3).
   - Could add "shadow distance" control (render shadows only within X meters).
3. **Faster Loadscreens** — Inform OpenSK's loading screen optimization.
   - OpenSK already has loading screens (ui/loadingmenu).
   - Could cache loading screen textures to avoid re-loading.

### Not applicable
4. **Fast Decompress** — OpenSK doesn't use BSA files.
5. **Faster Archives** — OpenSK has its own pak format.
6. **Faster Cell Lookup** — OpenSK already has efficient cell lookup.
7. **Faster Lighting** — OpenSK has its own lighting system.
8. **Multithreaded Physics NG** — OpenSK already has job workers.
9. **Skyrim CPU Optimizations** — OpenSK has its own optimizations.

## SKSE Integration — NOT PLANNED

SKSE is a Windows DLL that hooks into TESV.exe. OpenSK is a from-scratch
engine that does not run TESV.exe. SKSE integration is NOT planned.

Instead, useful features from SKSE mods will be cherry-picked and integrated
directly into the OpenSK engine (not as plugins).

### What OpenSK already supports
- Papyrus VM with native function binding
- NIF mesh loading, DDS texture loading, audio conversion
- Record database (ESP/ESM parsing)
- Save/load system

### Cherry-pick approach
1. Identify useful optimizations from SKSE mods.
2. Implement them directly in OpenSK's engine.
3. No SKSE compatibility layer or mod loader.

### Mods worth cherry-picking
- **Lightened Skyrim LE**: Skip unused assets during conversion (10-30% size reduction).
- **Faster Shadows**: Inform shadow system optimization (already has quality settings).
- **Faster Loadscreens**: Inform loading screen optimization.

### Mods NOT worth integrating
- Fast Decompress, Faster Archives, Faster Cell Lookup, Faster Lighting,
  Multithreaded Physics NG, Skyrim CPU Optimizations: OpenSK already has
  equivalent or better optimizations in its from-scratch engine.

## Tools

- `scripts/analyze_mods.py` — Analyze mods for OpenSK compatibility
- `scripts/analyze_space.py` — Analyze converted data sizes
- `scripts/convert_mods.py` — Convert mods to OpenSK format with load order sorting
- `tools/oskc/` — Converter tools (records, meshes, textures, etc.)
- `scripts/convert_all.py` — Full conversion pipeline
