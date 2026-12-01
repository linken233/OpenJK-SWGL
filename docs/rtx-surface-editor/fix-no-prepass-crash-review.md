# Review: RTX/cubemap crash without a depth prepass

Fix under review: `fix-no-prepass-crash.md` (vk_frame.cpp, vk_local.h). Bug 1 of `test-2026-12-01/REPORT.md`.

## Verdict: VALIDATED

1. Root cause is correct. `b7bef5cb6` (2026-09-10) adds `main_resume` under `if ( vk.gbufferActive )` and the `gbufferActive` STORE condition. `9596d9c17` (2026-09-19) adds the RTX branch with `vk_begin_main_render_pass( qfalse )` outside that guard. `819146a01` (2026-09-27) adds `vk_resume_render_pass()`, which also calls `vk_begin_main_render_pass( qfalse )`. All three checked in `git show`.
2. All `main_resume` users found by grep: tr_backend.cpp:2131 (RTX), tr_backend.cpp:2159 (G-buffer), vk_fsr_raster.cpp:445/641/650/719 and vk_dynamic_glow.cpp:77 (FSR raster, needs `gbufferActive`, vk_fsr_raster.cpp:140; off with RTX), vk_frame.cpp:1484 via `vk_resume_render_pass` (vk_frame.cpp:1475, vk_cubemap.cpp:686; `cubemapActive`). `vk_main_pass_resumable()` covers each guard. The flags are set before `vk_create_render_passes()` (vk_instance.cpp:1350, vk_init.cpp:622/628, call at vk_init.cpp:725).
3. Plain raster is unchanged. Without RTX and cubemaps the condition is the old `gbufferActive`. With FBO, `refractionActive` is set (vk_init.cpp:612), so depth and MSAA colour already used STORE; the new term changes the store ops in practice for no configuration. No new bandwidth cost.
4. MSAA/resolve: RTX forces `msaaActive = qfalse` (vk_init.cpp:577), so the RTX resume does not resolve an old MSAA image over the traced frame. Cubemaps with MSAA use the same LOAD/STORE shape as the prepass path. FSR, screenshots and depth readback use passes that the diff does not touch; store ops only go from DONT_CARE to STORE, which is always safe for a later read.
5. Compatibility: `main_resume` keeps the `main` attachment formats, sample counts, subpass and dependencies; only load/store ops differ. Existing pipelines and `vk.framebuffers.main[]` stay compatible. No pipeline is created against `main_resume`.
6. vid_restart symmetry: `vk_destroy_render_passes()` destroys `main_resume` with a NULL check (vk_frame.cpp:1170); the swapchain restart (vk_swapchain.cpp:47/58) recreates it with the same, unchanged flags; full restart starts from `Com_Memset( &vk, 0 )`.
7. Remaining limit, not a blocker: with `r_fbo 0` and `r_rtx 1` the function returns before `main_resume` and the RTX branch can still open a NULL pass. RTX does not force `r_fbo` on. Non-default configuration and documented in the fix. Follow-up: force `r_fbo 1` with RTX, or turn RTX off without FBO.
8. Style: working copies are CRLF (all lines). New comments are short and STE-compatible.
9. Build: Debug and Release `rdsp-vulkan_x86_64`, no warning, no error. Game not launched (the fix report's harness runs fx1-fx7 are the in-game evidence).
