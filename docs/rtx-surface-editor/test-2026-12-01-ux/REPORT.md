# RTX surface editor: in-game UX test, 2026-12-01
Tester: test agent (opus). Branch feature/rtx-surface-editor at 1638dc677 (API v11). No source change.
(Written by the orchestrator from the test agent's report; the harness blocked the agent's own write.)

## Set-up
- Release rdsp-vulkan_x86_64, swglgamex86_64, SWGL_SP.x86_64 from 1638dc677 in the scratchpad harness bin (same harness as test-2026-12-01).
- `cfg/run.ps1`: `+set r_rtx 1 +set cl_renderer rdsp-vulkan +set r_depthPrepass 0 +devmap mp/duel1 +exec uN.cfg`, 1280x720. No crash in 7 launches.
- Validation run u6v (`logs/u6v_stdout_validation.txt`).
- Keys and mouse were not driven (computer-use access timed out, user away). All points tested through the console commands the keys call. Point 9 has no console command: not tested.

## Results
| # | Point | Result | Evidence |
|---|---|---|---|
| 1 | Pulse stops after an edit, back after ~2 s | PASS | floor colour per shot; u1_02_edit_quiet.jpg, u1_03_pulse_back.jpg |
| 1 | `ledit_mat_highlight` toggle | PASS (command) | u1_04_hl_off.jpg; Ctrl+H not pressed |
| 2 | Menu fields follow the selection | PASS | u2_02_menu_nosel.jpg, u2_03_menu_sel.jpg |
| 2 | Buttons refuse with no selection | NOT TESTED | needs a click; code only (`LE_MatNeedSelection`) |
| 3 | `ledit_mat_scope` only switches; `ledit_mat_move` moves, one undo | PASS | logs/u1.log |
| 4 | Unsaved materials in "*" and `lightedit 0` warning | PASS | u1_02, u1_10_undo_all.jpg |
| 5 | Bottom line starts with SURFACES -> MAP/GLOBAL | PASS | u1_02, u1_07_global_hidden.jpg |
| 6 | Global value under a map override + message | PASS | u1_06_map_over_global.jpg, u1_07 |
| 8 | Next-edit target; tool 5 copies the property | PASS | u2_01_next_outside.jpg, u1_08 |
| 10 | Wording, no KRMSBAET, help hidden under the menu | PASS | see bug 1 for the Lights page |
| 7 | All 8 built-in presets, undo, refusals, global layer | PASS | u3_presets_sheet.jpg |
| 7 | Custom `materials/presets.mat` (bad values refused, not written on save) | PASS | u4_01_rusty_iron.jpg |
| 7 | Menu preset list | PASS (display only) | u2_02 |
| 9 | A/B compare (hold Ctrl+B) | NOT TESTED | no console command, keys not driven |
| R | Light mode place/edit/save | PASS | u6_01_light_placed.jpg, logs/duel1_after_u6.lgt |
| R | No crash, no new validation messages | PASS | same messages and counts as t6v |

## Bugs and findings
1. The surface panel shows through the menu on the Lights page. Repro: `lightedit 1; ledit_surface 1; ledit_mat_select aim; set ui_ledit_page lights; ledit_menu`. shots/u5_m_2.jpg.
2. Help title cut at the right at 1280x720 with tool 5 ("Ctrl+T: lights" lost). u1_08, u2_01.
3. Change counts include materials that did not change: `LE_MatWrite` returns qtrue when nothing changes (tool 5 copy, presets "N of M"). Repro: u2.cfg section "p8 fire with aim outside".
4. `ledit_mat_preset emissive` on a surface that does not emit says "0 of 1" with no reason.
5. `pt_mat_reload` drops unsaved material edits without a warning (maybe by design).
6. "- hidden by map" shown with the global write layer although there is no global value for that field. Design note.

Not tested: key paths (Ctrl+B/H/G/T/M, wheel, Enter), menu clicks, point 9, Debug build.
