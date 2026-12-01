# Phase 5 implementation report: pipette, Materials menu page, help

Implementer: sonnet, 2026-12-01. Not committed. Game not launched.

## Files changed

- `code/cgame/cg_lightedit_pipette.cpp` - material clipboard (name + effective override) and the five paste filters
  (`all`, `surface` = roughness/metalness/specular/bump, `kind`, `emission` = emission + tint, `albedo`).
  `LE_PipetteInit` (map load) also resets it.
- `code/cgame/cg_lightedit_material.cpp` - tool 6 in surface mode (`LE_MatToolPipette`), `LE_MatCopyFrom`,
  `LE_MatPasteOne`, `LE_MatPaste`, help text, panel line, `ledit_mat_copy`, `ledit_mat_paste`, finite checks.
- `code/cgame/cg_lightedit_local.h` - `LE_Finite`, clipboard/filter declarations, the two commands.
- `code/cgame/cg_lightedit.cpp` - registers the two commands; help titles ("keys 1 5 6 8", Ctrl+T hint in the light help).
- `code/cgame/cg_lightedit_keys.cpp` - nit (a) parse check, nit (b) entry closed on mode change.
- `code/cgame/cg_lightedit_emissive.cpp` - nit (a) in `ledit_emissive` and `LE_EmiSetScale`.
- `code/rd-vulkan/rtx/rtx_light_emissive.cpp` - `RTX_LightEmissive_Set` refuses a non-finite scale.
- `code/ui/menudef.h` - `FEEDER_LIGHTEDIT_MAT 0x23` (unique: 0x22 was the last).
- `code/ui/ui_main.cpp` - feeder dispatch in the same three places as `FEEDER_LIGHTEDIT_EMI` (item text, count, selection).
- `code/ui/ui_lightedit.h/.cpp` - page "Materials", feeder, cvars, `mat_*` scripts, finite check in `LE_ParseNumber`.

## Pipette (tool 6, surface mode)

- Fire: copies the **effective** override (both layers merged) of the aimed material. A shader that casts light
  contributes its emissive factor as `emission`. A material with no override gives "has no override to copy".
- Alt fire: pastes on the aimed material, or on the selection when the aimed one is selected (same targets as tool 5).
  One undo group ("paste material"). Writes go to the write layer (scope). Only the fields that the clipboard has AND the
  filter selects are written; other fields of the target are untouched (a paste never clears a field).
- Skips: bump on a material without normal map, kind on sky/other kinds. Kind mirror keeps the phase-4 rule
  (roughness 0 added when no roughness exists). Emission on a shader that casts light goes to its emissive factor
  (`SetEmissiveScale`, `LEDU_EMISSIVE`), as in tool 5.
- Wheel: cycles the filter. Help shows the clipboard name and the filter; the panel shows "clipboard: <name>, paste <filter>".
- Commands (extra, needed by the menu, same code path): `ledit_mat_copy <name|aim>`, `ledit_mat_paste [filter]`
  (on the selection).

## Menu page "Materials"

The menu is the C++ raw string `s_menuTextMaterials` in `ui_lightedit.cpp` (tagged by `LE_TagPage` as page `materials`;
the page selector got the entry "Materials"). **Nothing to add to a pk3.** It is not in `SWGL_Menu.pk3`.
Only if the user has a file `ui/lightedit.menu` in a pk3 or on disk: that file replaces the built-in text and then has no
Materials page. To get it, delete that file, or copy the text of `s_menuTextMaterials` (items tagged
`visible 1 cvarTest "ui_ledit_page" showCvar { "materials" }`) and the page entry
`"Materials" "materials"` of `f_page` into it. No such file exists in the repo.

Content: search field, list (feeder 35: layer, letters KRMSBAET of the set fields, shader), buttons Add to sel. /
Deselect / Reset / Reset all (layer) / Surface mode / Edits to map / Edits to global, value fields with Set and Keep
for kind, roughness, metalness, specular, bump, albedo, emission, tint, a paste filter with Copy and Paste.
A row click selects the material in the cgame (`ledit_mat_select`) and loads the fields from its effective override
(else the tracer start values). Every button sends only `ledit_*` commands (`ledit_mat_select/set/reset/scope/copy/paste`,
`ledit_surface`). Reset and Reset all act on the write layer (the one of the last "Edits to ..."). "Edits to map/global" =
`ledit_mat_scope`: it also moves the entries of the selected materials from the other layer (phase 4 behaviour).
Rows rebuild on `Generation()`, the override counts and the search text.

## Nits of phase-4-review-1

- (a) Non-finite values: `LE_Finite` (`std::isfinite`) in the numeric entry parse, `LE_MatEntryApply`, `LE_MatApply`,
  `LE_MatWriteEmissive`, `ledit_mat_set`, `ledit_emissive`, `LE_EmiSetScale`; `LE_ParseNumber` and the tint script of the
  ui; and the renderer setter `RTX_LightEmissive_Set` as last guard.
- (b) Ctrl+T closes the open entry; `LE_KeysUpdate` also closes a light entry when surface mode is on and a material
  entry when it is off (covers `ledit_surface`).

## Build

`rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: see the result at the end of this file.

## Reviewer focus points

- Paste = exactly one undo group (`LE_UndoBegin("paste material")` ... `LE_UndoEnd`), no push when nothing changes.
- Menu scripts send commands only; names are quoted and refused when they hold `" ; \ CR LF`.
- Feeder id 0x23 unique; dispatched in the three places of `ui_main.cpp`.
- `LE_MatPasteOne`: the kind bit is set only by `LE_MatSetKind`; emission of a light-casting shader is not an override.
- A raw string stays under the MSVC limit (13 KB).

## Build result

Debug and Release: `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64` all OK; no warning in a touched line
(warnings only in old code of `ui_shared.cpp` / `ui_main.cpp`). CR count = LF count in every touched file.
All three binaries must be rebuilt together (renderer file touched for the finite guard).
