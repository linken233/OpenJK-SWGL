# RTX surface editor: in-game test, 2026-12-01
Tester: test agent (opus). Branch feature/rtx-surface-editor at a483a83a8. No source change, nothing committed.
(Written by the orchestrator from the test agent's report; the harness blocked the agent's own write.)

## Set-up
- Release rdsp-vulkan_x86_64.dll, swglgamex86_64.dll, SWGL_SP.x86_64.exe (API v8), copied into a scratchpad bin dir with the runtime DLLs of SWGL_DEV and junctions SWGL, base -> SWGL_DEV/GameData. Isolated fs_homepath with a copy of the user's SWGLSPconfig.cfg.
- Launch (cfg/run.ps1): `+set r_rtx 1 +set cl_renderer rdsp-vulkan +set r_depthPrepass 1 +devmap mp/duel1 +exec tN.cfg`, 1280x720, DISABLE_VULKAN_OBS_CAPTURE=1. All edits are console commands in the cfg.
- r_depthPrepass 1 is needed: without it RTX crashes on the first frame, also with the pre-branch binaries (bug 1).
- Validation runs: VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation (logs/t0v.log, logs/t0old_v.log, logs/t6v.log).
- Before each effect screenshot the selection was cleared, so the pulse does not hide the effect.

## Results
| Case | Result | Evidence |
|---|---|---|
| a. Baseline, no override | PASS | shots/t3_00_base.jpg, t4_00_base.jpg; validation messages identical to the pre-branch build |
| b. Pick reports the shader name | PASS | `aim: shader 526 textures/bespin/u_metalgreen` |
| b. Highlight pulse | PASS | shots/t3_01_pulse.jpg |
| c. Roughness 0.1 + metalness 1 | PASS | shots/t3_02_rough_metal.jpg |
| c. Albedo 3 | PASS | shots/t3_03_albedo3.jpg |
| c. Emission + tint, emissive shader | PASS | shots/t4_01_emission.jpg |
| c. Emission, light-casting shader | PASS (message wrong, bug 3) | goes to the .lgt emissive factor |
| c. Emission, shader with no emission | PASS by design, panel wrong (bug 2) | shots/t3_04_emission_tint.jpg |
| c. Kind mirror | PASS | shots/t3_05_mirror.jpg |
| c. Kind glass / water | PASS | shots/t3_06_glass.jpg, t3_07_water.jpg |
| c. Extreme values | PASS | t6v: no new validation message, no NaN/black pixels |
| d. Undo / redo | PASS | shots/t3_08_undo_all.jpg = base look |
| d. Pipette with filters | PASS | shots/t4_02_paste.jpg |
| e. Save, .bak, global layer | PASS | logs/duel1_after_t4.mat |
| e. Reload by map load | PASS | shots/t5_00_reloaded.jpg |
| e. Reset all -> default | PASS | shots/t5_01_reset_all.jpg |
| e. ledit_reload | PASS | unsaved entries discarded |
| f. Materials menu | PASS | shots/t4_04_menu.jpg |
| Crash | none with r_depthPrepass 1 | 8 editor runs |

Not tested: real keys (Ctrl+T, wheel, tool 6 fire/alt), menu clicks, Enter numeric entry, vid_restart or g_FastRendererSwitch with overrides, Debug build.

## Bugs and findings
1. **RTX crash on the first frame with r_depthPrepass 0 (pre-existing, also in the SWGL_DEV binaries of 2026-11-30).** Validation: `vkCmdBeginRenderPass(): renderPass is VK_NULL_HANDLE`. tr_backend.cpp:2131 (RTX branch of RB_DrawSurfs) calls `vk_begin_main_render_pass(qfalse)`, which uses `vk.render_pass.main_resume`; vk_frame.cpp:319 creates it only when vk.gbufferActive. Also with `r_rtx 1; vid_restart`. Stack: logs/crash_stack_rtx_no_prepass.txt.
2. Emission on a shader with no emission: panel says "emission: keep (1)" and accepts any value with no effect. PLAN 4.2 says "no emission". `rtxMaterialDesc_t` has no field for it; panel text in LE_MatPropText.
3. `ledit_mat_set emission 3` on a light-casting shader prints "emission set in the map layer", but the value goes to the .lgt emissive factor. LE_CmdMatSet.
4. After undo back to zero entries, the layer stays "changed"; a save writes an empty file.
5. mp/duel1 writes maps/duel1.mat (baseName drops the folder, same as the .lgt). Design note.
6. `pt_mat_list` summary wording ("1 of 0 map and 1 global material overrides"). Cosmetic.
7. Menu: the editor panel text shows through the menu; fields show defaults until a row is clicked. Cosmetic.
8. `ledit_mat_select textures/bespin/wall_middle` -> "no shader of this map has the name", although it is in the BSP shader lump. Not checked.

Test pitfalls: `ledit_mat_scope map` moves selected global entries back to the map layer (design), so deselect before changing the scope. A command after `screenshot` in the same frame is in the picture: add a `wait`.
