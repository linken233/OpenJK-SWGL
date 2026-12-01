# Fixes of the in-game test findings (test-2026-12-01)

Agent: opus, 2026-12-01. Branch feature/rtx-surface-editor at 877a2e2c7. Not committed.
Builds: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`, no error, no new warning.
In-game evidence: `test-2026-12-01/fixes/` (Release set, `+devmap mp/duel1`, `r_rtx 1`, `r_depthPrepass 0`).
**API version 8 -> 9**: `rtxMaterialDesc_t` has a new last field. Rebuild the three binaries together.

## Bug 2: emission on a shader with no emission
- Cause: `rtxMaterialDesc_t` had no field for it; the panel showed "keep (1)" and every path accepted the value.
- Fix: `rtxMaterialDesc_t::hasEmission` (version 9). `vk_rtx_material_emits()` (vk_rtx_material.cpp) runs
  `compose_material_stages` at light 0 with "zero / maybe not zero" values on the CPU copy of the stages
  (lightmap stage, BUNDLE_SKIP, rgbGen vertex/exactVertex/lightingDiffuse(_Entity) = black; blend factors ZERO,
  DST_COLOR/SRC_COLOR, ONE_MINUS_SRC_ALPHA after a lightmap). A glow/surfacelight texture always emits. Unknown =
  emits (no material, a forced rgbGen of a model instance is not known). `Describe` fills it; a light-casting shader
  is always 1.
- cgame: panel "emission: no emission" and "tint hue/saturation: no emission" (with "x.. does nothing" when an old
  override exists); wheel, Enter entry, `ledit_mat_set emission|tint`, and `pt_mat_set` refuse with
  "<name> has no emission; emission and tint do nothing"; paste skips emission and tint on such a target. "keep"
  stays allowed, so an old override can be removed.
- Evidence: `fixes/fb1_01_no_emission.jpg`, `fixes/logs/fb1.log` (u_metalgreen refused by both commands; control
  u_light04 still "emission set in the map layer").

## Bug 3: message for a light-casting shader
- Cause: `LE_CmdMatSet` printed one "set in the <layer> layer" summary for every target.
- Fix: targets whose emission goes to the emissive factor are counted apart:
  "N material(s) cast(s) light: emission goes to the emissive factor of the light file (.lgt)".
- Evidence: `fixes/logs/fb1.log` (s_squarelight, set 3 and keep).

## Bug 4: undo back to zero entries leaves the layer changed
- Cause: `Changed()` set `changed = qtrue` on every edit; nothing compared with the file.
- Fix: each layer keeps a copy of its entries at the last load or save (`ClearChanged` takes it, `ResetAll` clears
  it); `Changed()` sets `changed` only when the entries differ from that copy. `SaveLayer` also writes no file for an
  empty layer with no kept blocks when no file exists.
- Evidence: `fixes/logs/fb1.log`: "map layer changed" after 2 edits, nothing after 2 undos,
  `pt_mat_save` -> "no changes to save"; `ledit_save` wrote only `duel1.lgt`, no `.mat` file in the home.

## Bug 6: pt_mat_list summary
- Fix: "N listed; overrides: M map, G global[, map layer changed]". Evidence: fb1.log.

## Bug 7: menu
- Cause: the cgame panel is drawn under the menu (backcolor alpha .72); the fields were loaded only by a row click.
- Fix: the ui sets `ui_ledit_open` 1 when it opens the menu, 0 in `onClose` and in `ledit_close`; the cgame skips
  `LE_DrawPanel` while it is 1 and `ui_ledit_page` is `materials`. `LE_FollowGame` loads the fields (and
  `ui_ledit_mat_name`) from the chosen row of `l_mat` (else row 0, then chosen) once when the page shows. It does not
  select the material in the cgame.
- Evidence: `fixes/fb1_02_menu.jpg` (no panel; roughness field 0.3 from the row, default would be 0.5).
  Note: the left help block still reaches into the menu by a few characters; not changed.

## Bug 8: ledit_mat_select textures/bespin/wall_middle
- Cause: not a lookup bug. `bspfaces.py` on maps/mp/duel1.bsp: shader 28 wall_middle has 0 draw surfaces and 2
  brush sides. The renderer registers a shader only for a drawn surface, so no `shader_t` exists; the old message
  ("no shader of this map has the name") was misleading.
- Fix: message "selected; no drawn surface of this map uses it (overrides apply where a map draws it)", panel
  "no drawn surface", API comment. The selection is kept, as before (an override of it is valid for other maps).
- Evidence: fb1.log.

## r_fbo note: RTX with r_fbo 0
- Cause: with `r_fbo 0` the main pass is the swapchain pass and `main_resume` is not made; the RTX branch opens NULL.
- Fix: `vk_fbo_wanted()` (vk_init.cpp) = `r_fbo` or FSR raster or `r_rtx`; it replaces the eight
  `r_fbo->integer [|| vk_fsr_raster_forced()]` tests (vk_init, vk_frame, vk_instance), the same way FSR forces FBO
  and RTX forces MSAA off. Warning "...ignoring r_fbo 0: RTX requires \r_fbo 1". The cvar is not changed.
  Limit: on a GPU that cannot trace, `r_rtx 1` + `r_fbo 0` now uses the FBO path too (the default path).
- Evidence: `fixes/fb2_00_rtx_fbo0.jpg`, `fixes/logs/fb2.log` (warning, screenshot, clean `vk_shutdown`);
  control with the previous renderer: `fixes/logs/fb2old_tail.log` ends after the first frame (crash).

## Not changed
- Bug 5 (maps/<base>.mat drops the map folder), same as .lgt.
