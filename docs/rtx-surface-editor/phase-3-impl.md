# Phase 3 implementation report: .mat files

Implementer: sonnet, 2026-12-01. Not committed. Game not launched.

## Files changed

New:
- `code/rd-vulkan/rtx/rtx_material_file.h/.cpp` - tokenizer (copied, not shared: `rtx_light_file.cpp` has no diff), apply, write, `RTX_MaterialFile_Load/Save`, commands.

Modified:
- `rtx/rtx_material_edit.h/.cpp` - `RTX_MaterialEdit_ClearChanged( layer )` (load and save clear the layer flag).
- `rtx/vk_rtx_bsp.cpp` - include + `RTX_MaterialFile_Load( worldData.baseName )` after `RTX_LightFile_Load` in `R_PreparePT`.
- `tr_init.cpp` - include; commands `pt_mat_save [map|global|all]`, `pt_mat_reload`.

## File format

`maps/<map>.mat` (map layer) and `materials/global.mat` (global layer), read with `ri.FS_ReadFile` (pk3 allowed), written with `ri.FS_FOpenFileWrite` (homepath).

```
version 1

{
	shader "textures/kejim/floor01"
	kind mirror
	roughness 0.05
	metalness 1
	tint 1 0.5 0.25
	futurekey 3
}
```
Keys: shader, kind (keep regular mirror glass water), roughness, metalness, specular, bump, albedo, emission, tint (3 values). Only set fields are written. Values are clamped by `RTX_MaterialEdit_Set` (ranges of 4.1).

## Hardening

- `COM_ParseExt` inside one matched `COM_BeginParseSession`/`COM_EndParseSession` (no early return between them).
- Caps: file 1 MB (else not read, message), 8192 blocks, 64 keys per block, 16 values per key, 4096 entries per layer (Set refuses: block kept), shader name `< MAX_QPATH`.
- Numbers: `strtod` with full-token check, `isfinite`, `|v| <= 1e30`, then Set clamps. A bad key gives a message and is kept as an unknown key.
- Unknown kind: message, key kept. Block with no/long/empty shader, no usable key, or refused by Set: kept verbatim, not applied. Duplicate shader: last wins, message. Newer version: message once. Stray text, `{` inside a block, missing closing brace: message.
- Unknown keys of an applied block are stored per layer (by lower-case name) and written back, also when the entry is removed (written as a block with `shader` and the extra keys). Unknown blocks are written after the entries.
- Write: nothing unless the layer changed. `.bak` (`<file>.bak`) written first from the old file; a failed backup aborts the save. `ri.FS_Write` return value checked. Each failure gives a message and `RTX_LightEdit_SetError`.
- The global layer is loaded whole and written whole; it is only written when changed, so another map's entries are never dropped.
- `pt_mat_reload` = `RTX_MaterialFile_Load` (resets store, kept data, reads both files, clears the changed flags).

## Deviations

1. Tokenizer copied (as the plan prefers); `Num`/`Quote` copied too (static in `rtx_light_file.cpp`).
2. `pt_mat_save` with an explicit layer also writes only if that layer changed ("no changes to save" otherwise).
3. `RTX_MaterialFile_Load` calls `RTX_MaterialEdit_ResetAll` itself (the existing call in `R_PreparePT` stays).
4. Phase 4 integration (`ledit_save` / `ledit_reload`) not done.

## Build results

`cmake -S . -B build`, target `rdsp-vulkan_x86_64`: Debug success, Release success; no warning in touched files. All touched files CRLF (CR count = LF count).

## Reviewer focus

- Parse session matched on every path; no early return in `ParseText`.
- Round trip: parse -> store -> write keeps keys and unknown keys; the `kind keep` entry round trips.
- `ApplyBlock`: `&kv == shader` skip; duplicate known keys in a block go to extras.
- `Load` clears `g_kept`; `ClearChanged` after load so an untouched layer is never written.
- Map layer path built only with a known map name, length checked.
