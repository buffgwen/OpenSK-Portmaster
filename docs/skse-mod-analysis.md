# SKSE and Mod Support Analysis for OpenSK

Date: 2026-12-26

## 1. What is SKSE?

SKSE (Skyrim Script Extender) is a mod for The Elder Scrolls V: Skyrim (2011)
that extends the game's scripting engine (Papyrus) and provides a native plugin
API for DLL-based mods. It requires the original TESV.exe executable.

## 2. Can SKSE be integrated into OpenSK?

**Short answer: No, not directly.**

OpenSK is a from-scratch engine reimplementation that does NOT run TESV.exe.
SKSE works by:
1. Injecting a DLL into the TESV.exe process.
2. Hooking the game's scripting VM (Papyrus).
3. Providing a native plugin API (SKSE API) for C++ plugins.
4. Extending save/load functionality.

Since OpenSK doesn't run TESV.exe, SKSE plugins (Windows x86 DLLs) cannot
run directly on OpenSK (which runs on Linux/aarch64).

## 3. What SKSE functionality could be replicated?

### 3.1 Papyrus Script Extensions
SKSE adds new Papyrus functions and events. OpenSK's Papyrus VM could be
extended to support these:
- `SKSE.GetVersion()` → OpenSK version info
- `SKSE.SendModEvent()` → OpenSK event system
- `SKSE.GetModByName()` → OpenSK mod registry
- `OnKeyDown`/`OnKeyUp` events → OpenSK input system

**Effort**: Medium. Requires extending the Papyrus VM with new native functions.

### 3.2 Native Plugin API
SKSE provides a C++ API for plugins to hook into game systems. OpenSK would
need to:
- Define a compatible API (or a new OpenSK-specific API).
- Load plugins as shared libraries (.so on Linux, not .dll on Windows).
- Port SKSE plugins to Linux/aarch64 (significant effort per plugin).

**Effort**: High. Requires API design and per-plugin porting.

### 3.3 Save/Load Extensions
SKSE allows plugins to store data in save files. OpenSK has its own save
system. Integration would require:
- Extending OpenSK's save format to store plugin data.
- Providing an API for plugins to read/write save data.

**Effort**: Medium. Requires save format changes.

## 4. Mod Support Roadmap

### Phase 1: Asset Override (textures, meshes, sounds) — LOOSE FILES
- Load mod files from a `mods/` directory, overriding base game data.
- DDS textures: already supported (native S3TC/RGTC).
- NIF meshes: need NIF→OpenSK mesh conversion (converter exists).
- Sounds: need conversion to OpenSK audio format.
- **Effort**: Low-Medium. Uses existing converter tools.

### Phase 2: Plugin Merging (ESP/ESM records)
- Parse ESP/ESM plugin files and merge records into OpenSK's database.
- Requires extending the records converter (osk-records).
- Record types: NPC, item, quest, location, etc.
- **Effort**: Medium-High. Requires understanding ESP/ESM format.

### Phase 3: Script Support (Papyrus)
- Compile/decompile Papyrus scripts for OpenSK's VM.
- Requires Papyrus compiler/decompiler integration.
- OpenSK already has Papyrus VM and compiler (osk-script).
- **Effort**: Medium. Requires script compilation pipeline.

### Phase 4: SKSE Integration (long-term)
- Replicate SKSE API in OpenSK.
- Port SKSE plugins to Linux/aarch64.
- Implement save/load extensions.
- **Effort**: High. Requires significant engine work.

## 5. What OpenSK already supports

- Papyrus VM (script execution) with OpenPapyrus-compatible natives:
  - `PapyrusVM.GetPapyrusVMVersion()` — returns 1
  - `PapyrusVM.MyStackID()` — returns current stack ID
  - `PapyrusVM.ShallowClone()` — clones the current stack (shallow copy)
- Papyrus VM with SKSE-compatible natives:
  - `SKSE.GetVersion()` — returns 10703 (SKSE 1.7.3)
  - `SKSE.GetVersionMinor()` — returns 7
  - `SKSE.GetVersionBeta()` — returns 0
  - `SKSE.GetVersionRelease()` — returns 0
  - `SKSE.GetPluginVersion(name)` — returns 0 (no plugins loaded)
- Papyrus VM with ModEvent natives (mod-to-mod communication):
  - `ModEvent.Create(eventName)` — returns unique handle
  - `ModEvent.Send(handle)` — sends event
  - `ModEvent.Release(handle)` — releases handle
  - `ModEvent.PushBool/PushInt/PushFloat/PushString/PushForm(handle, value)`
- Papyrus compiler (script compilation)
- NIF mesh loading (converter)
- DDS texture loading (native S3TC/RGTC)
- Audio conversion (ffmpeg-based)
- Record database (ESP/ESM parsing in osk-records)
- Save/load system
- HUD/UI system
- Combat/magic/quests/dialogue systems

## 6. What would need to be added for mod support

1. **Mod loader**: Load mod files from a `mods/` directory.
2. **Asset override**: Mod assets override base game assets.
3. **Plugin merger**: Merge ESP/ESM records into the game database.
4. **Script compiler**: Compile mod Papyrus scripts.
5. **Mod ordering**: Handle load order and conflicts.
6. **Mod configuration**: Enable/disable mods, load order management.

## 7. Recommended approach

1. Start with Phase 1 (asset override) — lowest effort, highest impact.
2. Add Phase 2 (plugin merging) — requires converter changes.
3. Add Phase 3 (script support) — requires compiler integration.
4. Phase 4 (SKSE) is a long-term goal.

## 8. Tools

- `scripts/analyze_mods.py` — Analyze a mod for OpenSK compatibility.
- `scripts/analyze_space.py` — Analyze converted data sizes.
- `tools/oskc/` — Converter tools (records, meshes, textures, etc.).
- `scripts/convert_all.py` — Full conversion pipeline.

## 9. References

- OpenSK engine: `engine/` (Papyrus VM, records, etc.)
- Converter tools: `tools/oskc/`
- Conversion pipeline: `scripts/convert_all.py`
- Space analysis: `scripts/analyze_space.py`
- Mod analysis: `scripts/analyze_mods.py`
