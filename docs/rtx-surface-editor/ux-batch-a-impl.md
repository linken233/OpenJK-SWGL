# UX batch A implementation report (top-10 points 1, 2, 3, 4, 5, 6, 8, 10)

Implementer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 9dc4507a7. Not committed. Game not launched.
Points 7 (presets) and 9 (A/B compare) are batch B: not done.

**API version 9 -> 10**: one member appended, `int (*CountUnsavedMaterials)( int layer )`. Rebuild the renderer, the game
DLL and the exe together (an old one disables the editor through the version check).

## Builds

Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: all OK, no warning in a touched file.
CR count = LF count in every touched file. `docs/perf-2026-11-23/` not touched.

## Files

- `code/rd-common/rtx_light_edit_api.h` - version 10, `CountUnsavedMaterials`.
- `code/rd-vulkan/rtx/rtx_material_edit.cpp/.h` - `RTX_MaterialEdit_CountUnsaved` (entries that differ from the saved
  copy, plus saved entries that are gone).
- `code/rd-vulkan/rtx/rtx_light_edit.cpp` - `LE_`/`LS_` wrappers, table entry at the end of `g_apiSync`.
- `code/cgame/cg_lightedit_material.cpp` - most of the work (below).
- `code/cgame/cg_lightedit.cpp` - help, bottom line, unsaved warning, new commands, `LE_MatPublish` call.
- `code/cgame/cg_lightedit_keys.cpp` - Ctrl+G, Ctrl+H (surface mode only).
- `code/cgame/cg_lightedit_local.h` - `LEMP_SCOPE` removed; new declarations.
- `code/cgame/cg_lightedit_label.cpp` - `ledit_writebinds` comment lines for Ctrl+G / Ctrl+H.
- `code/ui/ui_lightedit.cpp` - Materials page layout, follow of the game selection, move buttons, wording, stats line.

## Point 1 (F1): the pulse hides the edited surface

- Choice: recommendation (b) + (c), no shader change (the review says to do them first). The pulse amplitude in
  `material_override.h` is unchanged, so no blob regeneration.
- (b) Every write that changes an entry or an emissive factor (`LE_MatWrite`, `LE_MatWriteEmissive`) hides the pulse for
  2 s (`LEDIT_MAT_HL_QUIET`); each further notch restarts the 2 s. Covers wheel, Enter, commands, menu, paste, copy.
- (c) Ctrl+H toggles the pulse in surface mode; `ledit_mat_highlight [0|1]` (no argument toggles). The state stays for
  the session. The panel scope line shows ", pulse off".
- Test: `lightedit 1`, Ctrl+T, tool 1 fire on a floor (pulse), tool 5 wheel: the pulse stops while you turn the wheel
  and comes back 2 s later. Ctrl+H: pulse off, message "selection pulse off (Ctrl+H)"; Ctrl+H again: on.
  `ledit_mat_highlight 0` / `1`.

## Point 2 (R1): menu fields show a row, Set writes the selection

- Choice: one rule, the fields follow the PRIMARY cgame selection. The cgame publishes `ledit_mat_sel` (name of the
  primary, empty for none) and `ledit_mat_nsel` (count), the same way as `ledit_sel` for lights.
- `LE_FollowMaterial` (ui) reloads the fields when the page opens, when the selection changes, and when the effective
  override or the emissive factor of the primary changes (so the field shows the clamped value after Set). Its row
  becomes the chosen row of the list and `ui_ledit_mat_name` (row buttons Add to sel. / Reset row / Copy act on it).
- Heading (cvar `ui_ledit_mat_head`): "Values of: <name> (+N more)" or "No material selected: pick a row or aim with
  tool 1". The old "fill from row 0 without selecting it" is removed.
- "Disable Set/Default with no selection": the menu has one `cvarTest` per item (used by the page tags), so the buttons
  are not hidden; the scripts of Set, Default, Paste and Move refuse with no selection, print a console line and set the
  heading. Simplest choice; documented here.
- Test: `ledit_menu`, page Materials. With no selection the heading says "No material selected"; press Set roughness:
  nothing is sent. Click a row: the heading says "Values of: <row>", the fields show it. In the game (menu closed),
  tool 1 on another surface, reopen the menu: the fields show that surface; its row is chosen when it has overrides.

## Point 3 (C1): "write to layer" split from "move entries to layer"

- `ledit_mat_scope <map|global>` now only switches the write layer (name kept, documented in phase-4 help/report). When
  selected materials also have an entry in the other layer, it prints "N selected materials also have an entry in the
  <other> layer; ledit_mat_move <layer> moves it".
- New `ledit_mat_move <map|global>`: the old move code (entries of the selection from the other layer into this one,
  its fields win, one undo group "move material"). It does not change the write layer; the message says where edits go.
- `scope` is removed from the tool 5 property cycle and from the Enter entry (`LEMP_SCOPE` gone). New key Ctrl+G toggles
  map / global in surface mode (free in `LE_ShortcutKey`; in light mode Ctrl+G and Ctrl+H follow the binds as before).
- Menu: "Edits to map" / "Edits to global" = `ledit_mat_scope` only; new buttons "Move to map" / "Move to global" =
  `ledit_mat_move`. No count in the label (a button label from a cvar needs per-frame updates; simplest choice).
- Test: select a material with a map entry, `ledit_mat_scope global`: message only, `ledit_mat_list` unchanged.
  `ledit_mat_move global`: the entry moves, Ctrl+Z restores it. Ctrl+G toggles, `[`/`]` no longer reach "scope".

## Point 4 (F3): unsaved material edits

- Light mode does not autosave the `.lgt` at map load (it only warns at `lightedit 0`), so materials do the same: no
  autosave, warnings only.
- The "*" of the bottom line (both modes) and the "* unsaved" of the menu stats line count lights or materials.
- `lightedit 0` prints "N unsaved changes and M unsaved materials kept in memory until the next map load ...".
- Surface bottom line shows "map*" / "global*" per layer; the panel's last line shows "unsaved: map N, global M".
- Test: change a roughness, look at the bottom line ("map*", " *"); `lightedit 0`: the message counts 1 material.
  Ctrl+Z back to the saved value: the marks go away (count from the renderer's saved copy). Ctrl+S clears them.

## Point 5 (F2): mode and scope indicator

- In surface mode the bottom line is "SURFACES -> MAP | map global | <map> | undo n redo m" ("GLOBAL (every map)" in
  orange for the global layer). The light counters, slots, grid and snap are not on it.
- Help title: "SURFACE EDIT [map]  tool ... (keys 1 5 6 8, Ctrl+G layer, Ctrl+H pulse, Ctrl+T: lights)", orange when the
  layer is global. The panel ends with "edits go to: map" / "edits go to: GLOBAL (every map)" (orange).
- Test: Ctrl+T, read the bottom-left line; Ctrl+G: "GLOBAL" in orange in the line and the help title.

## Point 6 (F4/F5): global value hidden by a map value; map copy pinned

- Panel lines: "roughness: default (1)", "roughness: 0.25 [map] (default 1)", "roughness: 0.6 [map] (global 0.2,
  default 1)". When the write layer is global and the map has the field, the line is grey and ends "- hidden by map".
  Same for kind and tint hue/saturation (layer values, not only the effective value).
- Message after an action: "<fields> now set in the map layer of <name> (global <value> hidden on this map)" (several
  materials: count), or "<fields> set in the global layer, but the map layer hides it on this map (N materials)".
  Recorded in `LE_MatWrite` (`LE_MatPinNote`), printed after wheel, Enter, `ledit_mat_set`, paste and tool 5 copy. The
  map message comes only when a field is new in the map layer, so once per material, field and layer.
- Test: `ledit_mat_scope global`, set roughness 0.2 on a surface; `ledit_mat_scope map`, one wheel notch: message
  "roughness now set in the map layer of ... (global 0.2 hidden on this map)"; the panel shows both values. Ctrl+G to
  global, one notch: grey line "- hidden by map" and the "hides it on this map" message.

## Point 8 (E2 + C2): target of the next action; tool 5 fire

- Panel line under "aim" for tools 5, 6, 8: "next edit: on the 10 selected", "next edit: on <aimed>" or, in yellow,
  "next edit: on <aimed> only (aim at a selected one for all 10)". The same target text is in the help lines of tool 5
  (alt, wheel), tool 6 (alt) and tool 8 (fire).
- Tool 5 fire: copies the active property of the aimed material to every other selected material, one undo group
  ("copy <prop>"), as light mode does. A property without an override on the source removes the field of the write layer
  on the targets. Tint hue and tint saturation copy one component each (as light mode copies hue or saturation). The
  emission of a light-casting source is its factor. Kind of a sky/other source is refused.
- Test: select 3 surfaces with tool 1 (alt), tool 5 on roughness, aim at a fourth with roughness 0.2, fire: "roughness
  of ... copied to 3 materials (map layer)"; one Ctrl+Z undoes it. Aim at an unselected surface: the panel line is
  yellow.

## Point 10 (V2 + V1): wording; help not under the menu

- "keep" -> "default" in the panel, the kind names, help ("back to default"), the Enter prompt ("kind 0 default 1 ..."),
  and the menu buttons ("Default", kind list "Default"). `keep` stays the file and command keyword; `ledit_mat_set kind
  default` is also accepted.
- "N materials (primary last)" -> "N materials selected (values of the last one)"; "M map unsaved" -> panel line
  "unsaved: map N, global M"; Del help "remove all overrides".
- Menu list: columns layer, shader, set fields as short words ("kind rough metal", cut with ".." after 20 characters);
  the KRMSBAET column and its legend are gone. The list is 18 px shorter to make room for the Move buttons row.
- V1: the help block is not drawn while the light-edit menu is open (any page, both modes); the panel position is kept.
- Test: `ledit_menu`: no help text under the menu. Materials page: column headers "layer shader" / "set fields".

## Known limits / not done

- Pulse amplitude unchanged (shader change not needed for (b)+(c)).
- No count in the Move button labels; Set/Default buttons stay visible with no selection (they refuse).
- Copy to selection of a property with no override removes only the write-layer field; a value in the other layer stays.
