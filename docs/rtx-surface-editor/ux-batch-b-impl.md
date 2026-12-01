# UX batch B implementation report (top-10 points 7 presets and 9 A/B compare)

Implementer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 3f92cb764. Not committed. Game not launched.

**API version 10 -> 11**: three members appended at the end of `rtxLightEditAPI_t` (`CountMaterialPresets`,
`GetMaterialPreset`, `SetMaterialBypass`), `g_apiSync` appended in the same order, new constant
`RTX_MAT_PRESET_NAME_LEN` (32). Rebuild the renderer, the game DLL and the exe together.

## Builds

Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: all OK, no warning in a touched file.
CR count = LF count in every touched file. No GLSL change, no blob regeneration. `docs/perf-2026-11-23/` not touched.

## Files

- `code/rd-common/rtx_light_edit_api.h` - version 11, the three members, `RTX_MAT_PRESET_NAME_LEN`.
- `code/rd-vulkan/rtx/rtx_material_file.cpp/.h` - `ReadKeys` split out of `ApplyBlock` (same key parse for layer files
  and presets), preset load, built-in list, `RTX_MaterialFile_CountPresets/GetPreset`.
- `code/rd-vulkan/rtx/rtx_material_edit.cpp/.h` - bypass set (`RTX_MaterialEdit_SetBypass`), `RTX_MaterialEdit_Sanitize`
  (public wrapper of the static clamp).
- `code/rd-vulkan/rtx/rtx_light_edit.cpp` - `LE_`/`LS_` wrappers, table entries.
- `code/cgame/cg_lightedit_material.cpp` - presets, tool 6 source cycle, `ledit_mat_preset`, A/B compare, panel lines.
- `code/cgame/cg_lightedit_pipette.cpp` - `LE_MatFilterIndex/Count/SetIndex`.
- `code/cgame/cg_lightedit_keys.cpp` - Ctrl+B down / B release.
- `code/cgame/cg_lightedit.cpp` - command registration, help title, nit 2 (`lightedit 0` message).
- `code/cgame/cg_lightedit_local.h`, `code/cgame/cg_lightedit_label.cpp` (writebinds comments).
- `code/ui/ui_lightedit.cpp/.h`, `code/ui/ui_main.cpp`, `code/ui/menudef.h` - preset list (feeder 0x24), Apply button,
  nit 1 (shader column).

## Point 7: presets

File `materials/presets.mat` (pk3 or homepath), same syntax as a `.mat` file; the name key is `preset` (`shader` is
also accepted):

```
version 1
{
	preset rusty_iron
	kind regular
	roughness 0.7
	metalness 0.6
	albedo 0.8
}
```

- Parse: the hardened `ParseText` (1 MB file cap, 8192 blocks, 64 keys, 16 values, matched parse session) and the same
  key reader as the layer files (`strtod` full-token check, `isfinite`, |v| <= 1e30). Values are then clamped with the
  store's `Sanitize` (bad kind or non-finite: preset refused). Name: 1-31 of `A-Z a-z 0-9 _ - .` (a command argument).
  At most 64 presets; a duplicate name: last block wins (message). Unknown keys: message, ignored.
- When the file is missing or has no usable block, the built-in list applies (file present = file list only):

| # | name | kind | roughness | metalness | specular | emission |
|---|---|---|---|---|---|---|
| 1 | polished_metal | regular | 0.08 | 1 | - | - |
| 2 | brushed_metal | regular | 0.35 | 1 | - | - |
| 3 | mirror | mirror | 0 | - | - | - |
| 4 | clear_glass | glass | - | - | - | - |
| 5 | water | water | - | - | - | - |
| 6 | matte | regular | 1 | 0 | 0.5 | - |
| 7 | glossy_plastic | regular | 0.15 | 0 | 1 | - |
| 8 | emissive | - | - | - | - | x4 |

- Read at map load and on every material reload (`pt_mat_reload`, `ledit_reload`, `lightedit 0 discard`).
- Apply = the paste code (`LE_MatPasteFields`): only the preset's fields are written into the write layer, other fields
  stay; kind skipped on sky/other, bump needs a normal map, emission/tint only on a shader that emits, emission of a
  light-casting shader goes to its emissive factor. One undo group `preset <name>`, pin/hidden messages as for paste.
- Command `ledit_mat_preset` lists the presets (number, name, fields); `ledit_mat_preset <name|number>` applies one to
  the selection (refused with no selection).
- Tool 6 wheel: the five paste filters of the clipboard, then the presets (wraps). Alt fire pastes the chosen source on
  the targets (aimed, or the selection when the aimed one is selected). Fire copies the aimed material and sets the
  source back to the clipboard. Help name "6 Pipette [surface: preset mirror]", panel line "paste: preset mirror".
- Menu, Materials page: preset list under the paste row (name, set fields); a click chooses it (`ui_ledit_mat_preset`),
  "Apply preset" sends `ledit_mat_preset "<name>"` (refused with no selection, like Set). The long grey note is replaced
  by one short line ("Fields: game selection. Default removes a field."). The preset items are a second raw string
  (`s_menuTextMaterials2`) to keep each literal under the MSVC limit.

## Point 9: A/B compare

- Key: **hold Ctrl+B** (surface mode only). Free: the editor uses Ctrl+Z/Y/S/D/M/T/G/H, plain Del/Enter, numbers and
  the KP_ binds of `ledit_writebinds`; no Ctrl+B anywhere in cgame, ui or client key code. In light mode Ctrl+B follows
  the binds (returns qfalse), plain B is never consumed.
- Renderer flag, no data change: `SetMaterialBypass(names)` stores a set of keys; `RTX_MaterialEdit_UpdateRows` leaves
  their rows zero (no override, no pulse, light tint back to white). Layers, saved copies, undo and unsaved counts are
  untouched; only `RTX_LightEdit_Generation` moves (as with the highlight) so the tracer restarts its accumulation.
  The emissive factor of a light-casting shader is a light edit, not an override row: it is not bypassed.
- Targets: the selection, else the aimed material; updated each frame while held. The release of B (either case, also
  after Ctrl was released) ends it; leaving surface mode, `lightedit 0`, a reload and a map load end it too. Panel top
  line in yellow: "A/B: N materials WITHOUT overrides (release Ctrl+B)". Help title: "hold Ctrl+B A/B".
- Limit: the client sends no key event while the console or a menu is open; a B release there is lost and the compare
  stays on until the next Ctrl+B press and release (the yellow line shows it).

## Nits from ux-batch-a-review.md

1. Shader column of the Materials list: names over 30 characters are cut at the start ("~...end"), as `LE_MatShort`.
2. `lightedit 0`: the zero term is left out ("3 unsaved materials kept ...", "2 unsaved changes kept ...").

## How to test

1. Map with RTX, `lightedit 1`, Ctrl+T. `ledit_mat_preset`: 8 lines (no presets.mat).
2. Tool 1 on a floor, `ledit_mat_preset polished_metal`: "preset polished_metal on 1 of 1 material (map layer)", panel
   shows kind/roughness/metalness [map]; one Ctrl+Z removes all three. `ledit_mat_scope global` then the preset: entry in
   the global layer.
3. Tool 6, wheel: help name goes all -> surface -> kind -> emission -> albedo -> preset polished_metal ... emissive -> all.
   On "preset mirror", alt fire on a wall: mirror. Fire on another surface: source back to "clipboard, filter ...".
4. Menu (Ctrl+M), Materials: preset list under Paste; click "water", Apply preset: the selection becomes water. With no
   selection: "No material selected" heading, nothing sent.
5. Hold Ctrl+B on the selected floor: original look, yellow A/B line, no pulse; release: override back. `ledit_mat_list`,
   the unsaved counts and `ledit_history` do not change. Release Ctrl first, then B: compare still ends.
6. Write `materials/presets.mat` with the block above, `pt_mat_reload`: `ledit_mat_preset` lists only `rusty_iron`.
   A key `roughness nan`: message, key ignored (other keys apply); a name `"bad name"`: message, block ignored.
7. Light mode (Ctrl+T back): Ctrl+B does nothing in the editor.
