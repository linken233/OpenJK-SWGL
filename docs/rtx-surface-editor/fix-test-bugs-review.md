# Review: fixes of the in-game test findings

Fix under review: `fix-test-bugs.md` (bugs 2, 3, 4, 6, 7, 8 of `test-2026-12-01/REPORT.md`, and the r_fbo note of
`fix-no-prepass-crash-review.md` item 7). Branch feature/rtx-surface-editor at 877a2e2c7, uncommitted diff.

## Verdict: VALIDATED

1. API v9: `RTX_LIGHTEDIT_API_VERSION` 9; `hasEmission` is the last field of `rtxMaterialDesc_t`, after the v8 fields.
   `g_apiSync` takes the macro (rtx_light_edit.cpp:1930). cgame (cg_lightedit.cpp:119) and ui (ui_lightedit.cpp:320)
   refuse any other version. Only rd-vulkan exports the table. The three binaries are rebuilt together.
2. `hasEmission`: `Describe` sets 1 by default (no shader, no material = not known), 1 for a light-casting shader
   (emissive list), else `vk_rtx_material_emits()`. That function follows `compose_material_stages` at L = 0
   (path_tracer_rgen.h:1391) step by step: lightmap stage (first/no blend, `3/3`, df ZERO, SRC_COLOR, ONE_MINUS_SRC_ALPHA
   with light alpha 1 give black), `BUNDLE_SKIP` and rgbGen 5/6/9/10 black (enum checked in tr_local.h),
   bundle combine (modulate any-black, add/mix all-black), blend factors 1 and 3 for src and dst. A glow texture
   (`mat->emissive`) emits. Light-casting, emissive and plain shaders give 1, 1, 0 as required.
3. Paste: emission and tint are taken only when the target emits or casts light; the light-casting branch for
   emission is unchanged. Wheel, Enter entry, `ledit_mat_set` (also tint) and `pt_mat_set` refuse a value; "keep" stays
   allowed on all paths, so an old override can be removed. The "does not apply" message is not printed after a refusal.
4. Bug 3 message: `toLight` is computed per target before the apply; light-casting targets and layer targets are
   counted apart. With only refused targets, only the refusal prints.
5. Changed flag: `Sanitize` zeroes all fields not in `fields`, so `memcmp` of entries is exact. Load: `ResetAll`
   clears `saved`; `ApplyBlock` edits; `LoadLayer` ends with `ClearChanged` (copy taken). A missing or too large file
   leaves both empty. Save: `ClearChanged` after the write. Reload = map load path. Reset of a layer, undo and redo go
   through `Set`/`ResetLayer` -> `Changed()` -> compare with the copy. A real change always differs from the copy, so
   no change is lost; the only error is in the safe direction (a value stepped away and back by float arithmetic can
   stay "changed").
6. Empty file: `SaveLayer` writes nothing when the layer has no entry, no kept block and no file; when a file exists,
   an empty layer still overwrites it (with .bak), which is correct after a reset.
7. Menu: `ui_ledit_open` is 1 only while the editor menu is open (set at open; cleared by `ledit_close` and
   `onClose`, which `Menus_CloseAll` also runs). The cgame panel is hidden only when the menu is open and the page is
   `materials`; with the Lights page, or the menu closed, light mode draws as before. The field load runs once per page
   change and does not select anything in the cgame.
8. `vk_fbo_wanted()`: no `r_fbo->integer` read is left in rd-vulkan outside it and the warning. The 9 replaced tests (the fix report says
   eight: vk_init x3, vk_frame x3, vk_instance x3 incl. surface format/HDR format) all decide FBO vs swapchain pass.
   `r_fbo`, `r_rtx`, `r_fsr` are `CVAR_LATCH`; `R_Register` runs before `vk_create_window`, so the result is constant
   from window creation to shutdown and changes only at vid_restart. With `r_rtx 0`: `vk_fbo_wanted()` =
   `r_fbo || vk_fsr_raster_forced()`, the old expression, so the raster path is unchanged. The `vk_set_render_scale`
   supersample test keeps its `!vk_fsr_raster_forced()` term. Frame generation reads `vk.fboActive`, consistent.
9. Style: all changed files CRLF; new comments short, present tense, STE-compatible.
10. Build: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: no error, no warning.
    Game not launched.

## Nits (not blocking)

1. `vk_rtx_material_emits` treats tex_mode 7 (DST_COLOR_SRC_ALPHA collapse) as modulate. The shader computes
   `(c + c.a) * acc`, so a black second bundle with alpha > 0 (lit rgbGen, or a lightmap bundle with alpha 1) still
   gives `acc`. Such a stage can emit while the function says 0 (the edit is then refused). Rare shader layout.
2. A forced rgbGen of a model instance (`RF_RGB_TINT` -> CGEN_ENTITY, disintegration) is not seen: a model shader with
   `rgbGen lightingDiffuse` gives 0 although tinted instances emit in the tracer. The code comment says so;
   `fix-test-bugs.md` wording ("Unknown = emits ... a forced rgbGen ... is not known") reads as if that case gave 1.
3. A UI re-init while the menu is open (vid_restart from the console) does not run `onClose`; `ui_ledit_open` stays 1
   and the panel stays hidden while `ui_ledit_page` is `materials`, until the menu opens and closes again.
4. With `r_rtx 1` on a GPU that cannot trace, `r_fbo 0` is ignored too (documented in the fix).
