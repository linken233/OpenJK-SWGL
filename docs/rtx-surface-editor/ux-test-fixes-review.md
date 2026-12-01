# Review: UX test fixes (ux-test-fixes.md)

Reviewer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 4ff43e7b4, fixes not committed.

## Verdict: CHANGES REQUIRED

## Checked, OK

- Builds: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: OK, no warning, no error.
- CRLF: CR count = line count in the 6 code files and JOURNAL.md. No GLSL change. `docs/perf-2026-11-23/` not touched.
- Finding 1 (panel through the Lights page): `LE_DrawPanel` returns in surface mode while `LE_MenuOpen()`. Fixed
  (fix1_lights_page_no_panel.jpg).
- Finding 2 (help title cut): `LE_DrawTitle` puts the key hint on a second line when `6 + LE_TextW(line) > 634`.
  `line[256]` with `Com_sprintf`: safe. `title` comes from `va()`; nothing between the call and its use calls `va()`.
  `y` comes back on the last line, so `s_panelTop` follows the wrap. Fixed for the title (fix2_help_titles_1280x720.jpg).
- Finding 3 (counts): every caller of `LE_MatWrite`, `LE_MatWriteEmissive`, `LE_MatStep`, `LE_MatApply`,
  `LE_MatPasteFields`, `LE_MatPasteOne` takes the tri-state result. Counts take only `LEMW_CHANGED` (reset, preset,
  paste, tool 5 copy, Enter value, `ledit_mat_set`, move); the wheel keeps "does not apply" for `LEMW_FAIL` only.
  `LE_MatWrite` pushes the undo entry only when the stored entry changed; `LE_UndoEnd` does not push an empty group.
  `LE_MatSameText` (static 48 bytes, one use per message): safe.
- Finding 4 (preset emission on a non-emitting surface): `LE_MatNoEmission` gives the reason when no field applies.
- Finding 5 (reload): `pt_mat_reload` and `ledit_reload` count the unsaved materials before the load and print what
  they dropped; no message when nothing is unsaved; no double message (`ledit_reload` calls `RTX_MaterialFile_Load`,
  not `RTX_MaterialFile_Reload_f`). No confirmation, the same as the light reload: accepted.
- Finding 6 ("hidden by map"): the tag needs `inGlobal` too. Fixed (fix6_hidden_by_map_only_with_global.jpg).
- A/B compare clearing: mode leave (`LE_MatSetMode`), `LE_MatHighlightDirty` (reload, map load, vid_restart),
  `LE_MatInit`, and now the light-edit menu (`LE_MatCompareUpdate` every surface frame). Down refuses outside surface
  mode and while the menu is open. Help text and `ledit_writebinds` comment updated. (fix7_*.jpg.)
- Comments: ASD-STE100 style, one or two lines.

## Required changes

1. Help lines wider than the screen at 1280x720. Every help line must fit at 1280x720; only the title was fixed.
   - Surface tool 5 "Wheel:" line with an aimed material outside a selection is cut (visible in
     fix2_help_titles_1280x720.jpg: "Enter v").
   - The Fire / Alt / Wheel lines of tools 5, 6 and 8 contain the target text of `LE_MatTargetText` (up to 95 chars,
     with a shader name up to 63 chars). In the same shot tool 5 "Alt:" already ends at the right edge with a short
     shader name; a longer shader name cuts the Alt and Fire lines of tools 5, 6 and 8 too.
   - Fix: measure each help line (both modes) with `LE_TextW` and wrap it to a continuation line (or shorten it) when
     `6 + width > 634`, the same rule as `LE_DrawTitle`; `s_panelTop` must follow the added lines. Check with the
     longest property name ("tint saturation") and a long shader name.
2. `+ledit_mat_compare` / `-ledit_mat_compare` do not have the key-up semantics of the other +commands.
   The engine sends `+ledit_mat_compare <key> <time>` and `-ledit_mat_compare <key> <time>` (cl_keys.cpp); the
   handlers ignore the arguments and keep one bool. Results:
   - Two keys bound to the command (or a bound key and Ctrl+B): the first release ends the compare while the other
     key still holds it.
   - Any release of B (`CG_LightEdit_KeyEvent` calls `LE_CmdMatCompareUp` for each B up, also a B press the editor
     did not consume) ends a compare that a bound key holds.
   - Fix: keep the holding keys as `kbutton_t` does (`IN_KeyDown` / `IN_KeyUp` in cl_input.cpp): two key ids; up with
     a key id clears that key and ends the compare only when no key holds it; up without an argument (typed at the
     console) clears all. Ctrl+B down/up passes its key id (the B key). Every clearing path (mode leave, menu open,
     `LE_MatHighlightDirty`, `LE_MatInit`) also clears the key ids, so the compare cannot stick.

## Notes (not required)

- `LE_MatPasteFields`: when the emissive-factor write fails (`LEMW_FAIL`) and the layer write gives `LEMW_SAME`,
  `LE_MatWriteMax` gives `LEMW_SAME`: the target counts as "unchanged" although its write was refused (the refusal
  message is printed).
- `LE_CmdMatMove`: when the first write changes the entry and the second fails, the material is not counted as moved
  but its undo entry exists.
- Preset / paste on N non-emitting targets prints the no-emission line N times (same as the wheel).
