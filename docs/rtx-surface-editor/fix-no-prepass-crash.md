# Fix: RTX crash on the first frame with r_depthPrepass 0

Bug 1 of `test-2026-12-01/REPORT.md`. Not committed.

## Root cause
- `b7bef5cb6` (2026-09-10, depth/velocity buffer) gave `vk_begin_main_render_pass()` a `clearValues` argument. `qfalse` selects `vk.render_pass.main_resume` (LOAD, no clear). That commit creates `main_resume` only when `vk.gbufferActive` (r_depthPrepass 1, or FSR raster). At that time the G-buffer block was the only `qfalse` caller, so this was correct.
- `9596d9c17` (2026-09-19, "Wire up path tracer activation") added the RTX branch of `RB_DrawSurfs` (tr_backend.cpp:2131). It ends the main pass, traces into `vk.color_image`, and reopens the main pass with `vk_begin_main_render_pass( qfalse )`. This branch is outside the G-buffer guard. With r_depthPrepass 0, `main_resume` is `VK_NULL_HANDLE` -> `vkCmdBeginRenderPass(): renderPass is VK_NULL_HANDLE` -> access violation in the driver. This commit introduced the crash. The FSR commit `0b04fc18f` and the SSAO debug view `f7af0391c` are not involved.
- Intended condition: the RTX branch must LOAD the colour image (it holds the traced frame), so `main_resume` is the correct pass. The creation condition was too narrow, not the caller.

## Other users of main_resume (all `vk_begin_main_render_pass( qfalse )` callers)
| Caller | Guard | Status before the fix |
|---|---|---|
| tr_backend.cpp:2159, G-buffer block | `vk.gbufferActive` | OK |
| vk_fsr_raster.cpp:445/641/650/719, vk_dynamic_glow.cpp:77 | FSR raster, which requires `gbufferActive` (vk_fsr_raster.cpp:140) | OK |
| tr_backend.cpp:2131, RTX branch | `vk.rtxActive` | **crash** (bug 1) |
| vk_frame.cpp:1468 `vk_resume_render_pass`, after a cubemap capture/prefilter | `vk.cubemapActive` (r_normalMapping 1 + r_cubeMapping 1, raster only) | **same crash**, added by `819146a01` (2026-09-27). Confirmed: the pre-fix DLL crashes with the same two validation errors on mp/duel1 with r_depthPrepass 0. |

## Fix (code/rd-vulkan/vk_frame.cpp, vk_local.h comment)
- New `vk_main_pass_resumable()`: `gbufferActive || rtxActive || cubemapActive`.
- `vk_create_render_passes()` creates `main_resume` when this is true, and uses the same condition (with bloom/dglow/refraction, as before) to STORE the depth and MSAA colour attachments, so the LOAD reads defined data.
- Raster with r_depthPrepass 0 and no cubemaps: no change (condition is the old `gbufferActive`). Raster with prepass: no change.
- Known limit, not changed: with r_fbo 0 the render-pass function returns before `main_resume`; RTX already needs the FBO colour image there.

## Build
Debug and Release `rdsp-vulkan_x86_64`: OK, no warning.

## Tests (Release set, scratchpad harness, mp/duel1, 1280x720, VK_LAYER_KHRONOS_validation)
| Run | Settings | Result |
|---|---|---|
| fx1 | r_rtx 1, r_depthPrepass 0 | PASS: no crash, traced frame + HUD in both screenshots |
| fx2 | start r_rtx 0, then `r_rtx 1; vid_restart` (prepass 0) | PASS: traced frames after the restart |
| fx3 | r_rtx 1, `vid_restart` (prepass 0) | PASS |
| fx4 | r_rtx 0, r_depthPrepass 0 | PASS |
| fx5 | r_rtx 0, r_depthPrepass 1 (G-buffer + velocity) | PASS |
| fx6 | r_rtx 1, r_depthPrepass 1 | PASS |
| fx7 | r_rtx 0, prepass 0, r_normalMapping 1, r_cubeMapping 1 (12 cubemaps) | PASS; pre-fix DLL (fx7old) crashes |

Validation: `VkRenderPassBeginInfo-renderPass-parameter` and `GeneralParameterError-RequiredHandle` are gone. RTX runs show only the messages of the prepass-1 baseline (`logs/t0old_v.log`, `t6v.log`): 2x DescriptorBufferInfo-buffer-02998, 2x -buffer-parameter, 4x pAccelerationStructures-03580 per renderer start, and vkDestroyDevice-05137 at shutdown. Raster runs show only vkDestroyDevice-05137. No new message.
