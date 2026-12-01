# UX test fixes (test-2026-12-01-ux, "Bugs and findings" + point 9)

Implementer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 4ff43e7b4 (API v11, no API change). Not committed.

## Builds

Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: OK, no warning in a touched file.
CR count = LF count in every touched file. No GLSL change. `docs/perf-2026-11-23/` not touched.

Files: `code/cgame/cg_lightedit.cpp`, `cg_lightedit_material.cpp`, `cg_lightedit_keys.cpp`, `cg_lightedit_label.cpp`,
`cg_lightedit_local.h`, `code/rd-vulkan/rtx/rtx_material_file.cpp`.

## In-game check

Release set in the scratchpad harness (`cfg/run.ps1`, 1280x720, `r_rtx 1`, `r_depthPrepass 0`, `+devmap mp/duel1`).
Runs f1 (titles, counts, refusal, hidden, reloads), f2 (counts, A/B on/off, map load), f4 (A/B and menu open).
No crash. Evidence in `test-2026-12-01-ux/fixes/`.

## 1. Surface panel through the menu on the Lights page

- Cause: `LE_DrawPanel` hid the panel only on the Materials page (`LE_MatMenuOpen`).
- Fix: in surface mode the panel is not drawn while the light-edit menu is open (`LE_MenuOpen`), any page. The light
  panel keeps its old rule (hidden on the Materials page only).
- Evidence: `fix1_lights_page_no_panel.jpg` (surface mode, 1 material selected, menu on Lights: no panel text).

## 2. Help title cut at 1280x720

- Cause: the title and its key hint were one line; with tool 5 / 6 the tool name made it wider than the screen.
- Fix: `LE_DrawTitle` measures the line (`LE_TextW`). When it is wider than 640 - 12 virtual pixels, the key hint goes
  to a second line. Both modes use it, so every tool and property name fits.
- Checked: surface tools 1, 5 (tint saturation, the longest property), 6 (preset glossy_plastic), 8 (global layer); light
  tools 1-9 (tool 5 on temperature). Tools 5 and 6 of surface mode wrap; all others stay on one line and fit.
- Evidence: `fix2_help_titles_1280x720.jpg`.
- Not changed: the surface tool 5 "Wheel:" line with an aimed material outside a selection is also wider than 1280
  (not a title; out of scope).

## 3. Change counts include unchanged materials

- Cause: `LE_MatWrite` (and `LE_MatWriteEmissive`) gave qtrue for "no change", so callers counted it as done.
- Fix: the writes give `LEMW_FAIL`, `LEMW_SAME` or `LEMW_CHANGED`; `LE_MatStep`, `LE_MatApply`, `LE_MatPasteFields`
  pass it on (paste: the larger of the emissive-factor and the layer result). Counts take only `LEMW_CHANGED`; the
  messages add ", N unchanged". Preset, paste, tool 5 copy, `ledit_mat_set`, Enter value, reset and move count changed
  materials only. The wheel keeps "does not apply" for `LEMW_FAIL` only (a value at its limit is not "does not apply").
  The undo entry was already pushed only on a real change; an empty group is not pushed.
- Evidence (logs): `preset mirror changed 1 of 1` then `changed 0 of 1 ..., 1 unchanged`; `pasted all ...: changed 1 of
  1`, then `changed 0 of 1 ..., 1 unchanged`; `roughness ... copied to 0 materials (map layer), 1 unchanged`;
  reset `1 ... removed` then `0 ... removed`; `ledit_history`: 3 undo entries (set, paste, reset), none for the repeats.

## 4. Preset emissive on a surface that does not emit

- Cause: `LE_MatPasteFields` skipped emission and tint on a non-emitting shader without a message.
- Fix: when no field applies and emission or tint was asked, it calls `LE_MatNoEmission`: the same wording as the
  other refusals. Not printed when other fields of the preset or paste apply.
- Evidence (log): `textures/wedge/wall_inset has no emission; emission and tint do nothing` then
  `preset emissive changed 0 of 1 material (map layer)`.

## 5. pt_mat_reload / ledit_reload with unsaved material edits

- Light behaviour: `ledit_reload` reloads at once, with no warning and no confirmation. So the
  material path asks for no confirmation either; it tells what it dropped.
- Fix: `pt_mat_reload` counts the unsaved materials before the load and prints (yellow) `material file: N unsaved
  materials dropped (pt_mat_save writes them before a reload)`. `ledit_reload` (it reloads the materials too) prints
  `light edit: N unsaved materials dropped (ledit_save writes them before a reload)`. No message when nothing is unsaved.
- Evidence (log): `material file: 3 unsaved materials dropped ...`; `light edit: reloaded` +
  `light edit: 1 unsaved material dropped ...`; a reload with nothing unsaved prints no such line.

## 6. "- hidden by map" without a global value

- Cause: `LE_MatPropText` tested only "map has the field and the write layer is global".
- Fix: the tag (and the grey colour) need a global value of that field too.
- Evidence: `fix6_hidden_by_map_only_with_global.jpg` (global write layer: roughness map 0.4 over global 0.2 is grey
  "- hidden by map"; metalness and kind are map only: no tag).

## 7. Console path for the A/B compare

- Fix: commands `+ledit_mat_compare` / `-ledit_mat_compare` (`LE_CmdMatCompareDown/Up`). Ctrl+B down calls the down
  function (no key repeat), the release of B the up function. Down refuses outside surface mode (message) and while the
  menu is open. Help: panel line "A/B: N materials WITHOUT overrides (release Ctrl+B or -ledit_mat_compare)",
  `ledit_writebinds` comment with `bind <key> "+ledit_mat_compare"`.
- Clearing rules of batch B stay (mode leave, `lightedit 0`, reload, map load, vid_restart, catcher change on the key).
  New: the compare also ends when the light-edit menu is open (a console command has no key that a catcher change
  releases).
- Evidence: `fix7_ab_command_off_on_off.jpg` (mirror, then the original floor with the yellow A/B line, then mirror);
  `fix7_ab_ends_on_menu_open.jpg` (mirror, compare on, menu open: mirror again on the visible floor);
  `fix7_ab_ends_on_map_load.jpg` (compare on, then `devmap mp/duel1`: no A/B line after the load).
  Light mode: `+ledit_mat_compare` prints the refusal.

## Round 2 (review ux-test-fixes-review.md, required changes 1 and 2)

Builds: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: OK, no warning, no error. CR count =
line count in every touched file. Files: `cg_lightedit.cpp`, `cg_lightedit_material.cpp`, `cg_lightedit_keys.cpp`,
`cg_lightedit_local.h`.

### R1. Every help line fits at 1280x720

- Fix: `LE_DrawHelpLine` draws each help item (Fire, Alt, Wheel, Keys; both modes, every tool). When the item is wider
  than 640 - 12 virtual pixels, it wraps at spaces to continuation lines (indented 12). Bounded buffers (512 source,
  256 line); at most 3 lines per item, the third is cut at the end with "...". A word wider than a line (a long shader
  name) is cut in the middle ("ab...yz", `LE_FitText`, binary search on `LE_TextW`). `LE_DrawTitle` uses the same
  function for the title and the hint. Each call gives the y of its last line, so `s_panelTop` follows.
- Check (harness, Release, 1280x720, `r_rtx 1`, `r_depthPrepass 0`, `mp/duel1`, cfg `test-2026-12-01-ux/cfg/h1.cfg`):
  aimed `textures/bespin/u_metalgreen` outside a selection of 2 (one is `models/map_objects/imperial/antenna_new_glow`),
  clipboard `antenna_new_glow`. Tool 5 on tint saturation: Wheel wraps to 2 lines, all other lines fit
  (`fixes/r2_help_tool5_wrap.jpg`). Tool 6 (Fire with the 44-char clipboard name, Alt with the target text) fits on one
  line each (`fixes/r2_help_tool6.jpg`). Tool 8 on the global layer fits (`fixes/r2_help_tool8.jpg`). Light tools 3 and 5
  are unchanged. The aimed name in the target text is already cut to 28 chars ("~" start) by `LE_MatTargetText`.

### R2. +/-ledit_mat_compare with kbutton_t semantics

- Fix: `s_matCmpKeys[2]` holds the key ids, as `IN_KeyDown` / `IN_KeyUp`. `LE_MatCompareDown( key )`: a key already
  holding it is a repeat; else it takes a free slot (none free: ignored). `LE_MatCompareUp( key )`: clears that slot and
  ends the compare only when both slots are free; an unknown key id does nothing; key 0 (a `-` without a key id) clears
  all. `+ledit_mat_compare` without a key id holds it as key -1 until `-ledit_mat_compare`. Ctrl+B down and the B
  release use one id (`A_LOW_B`) for both letter cases. Every clearing path (mode leave, `lightedit 0`, menu open,
  `LE_MatHighlightDirty`: reload, map load, vid_restart; `LE_MatInit`) clears the key ids.
- Check (console, same run, `fixes/r2_compare_keys.jpg`, panel top cropped): `+200`, `+201`: on; `-200`: on; `-999`: on;
  `-201`: off; `+` (no id): on; `-200`: on; `-` (no id): off.

Not committed.
