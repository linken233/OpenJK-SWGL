# Phase 2 review 1: tracer reads the overrides

Reviewer: opus, 2026-12-01. Game not launched. Not committed.

## Verdict: CHANGES REQUIRED (2 required changes)

## What was checked, and the result

| Check | Result |
|---|---|
| Default path without an override bit | OK. Each effect is behind its bit: kind (`kind == 0` returns the id), albedo, bump, roughness, metalness, specular, emission/tint (`has_material_override_emission`), highlight. Removal of `n.xy *= 1.0` and the split of the emission expression are exact. `copy_light`: `(a * b) * 1.0f` is exact. |
| Kind override | OK. Only bits 28-31 change, only when the baked kind is REGULAR, CHROME, GLASS or WATER; row kinds 0 and 5-7 change nothing. The readback keeps the index (`& MATERIAL_INDEX_MASK` on the C side). Any-hit shaders do not include `path_tracer_rgen.h`. |
| Roughness/metalness position | OK. After the physical-map block, before `is_mirror` and Toksvig; `pt_roughness_override`/`pt_metallic_override` still win. `is_mirror` sees the overridden kind (from `get_hit_triangle`). |
| Albedo and emission on the bounce paths | OK. Albedo on the bounce `minfo` in `indirect_lighting.rgen:382` and `radiance_cache_update.rgen:88`; emission/tint in `get_bounce_emissive` (`path_tracer_rgen.h:955-957`). |
| std430 struct vs C | OK. `uvec4 rows[MAX_PBR_MATERIALS]` = `uint32_t[4096][4]` (64 KB). Field bits (`RTX_MAT_F_*` 0x01-0x40 << 3 = `MATERIAL_OVERRIDE_*` 1<<3 .. 1<<9), kind values 1-4, half pairs (y, z, w) and RGB565 (red low) agree between `PackRow` and `material_override.h`. |
| Binding 16 | OK. Declared once in `material_override.h` (set `VERTEX_BUFFER_DESC_SET_IDX` = 4), included only by `path_tracer_rgen.h`. Bound with `VK_SHADER_STAGE_ALL` in `vk_create_vertex_buffer_descriptor` (`vk_rtx_bsp.cpp:122`); every ray-tracing pipeline uses `vk.rt_pipeline_layout`, set 4 = `desc_set_vertex_buffer[0].layout` (`vk_rtx_pipelines.cpp:235`). |
| Highlight leak | OK. `PackRow` writes only `fields & 0x7f` (bits 3-9); nothing sets bit 10 in this phase, so `material_override_highlight` returns 0 for every row. |
| `copy_light` cost | OK. One O(1) row read per light, no lookup by name. `RTX_MaterialEdit_UpdateRows` at the top of `vkpt_light_buffer_upload_to_staging` returns early when nothing changed. |
| Blob splice (independent) | OK. Recompiled the six rgen sources with `glslangValidator 1.4.357 --target-env vulkan1.2 -DGLSL -S rgen -V`: each blob in the working copy is byte-identical to the fresh compile (direct_lighting 216276, indirect_lighting 263612, primary_rays 245960, reflect_refract 203700, radiance_cache_update 178400, restir_gi_spatial 84864). No other blob differs from HEAD. Symbol list: 43 = 43, same order. Only the six size lines and hex lines differ in the diff. No glslang warning. These six are exactly the shaders that include `path_tracer_rgen.h` directly or through `restir.h`. |
| CRLF | OK. `shader_data_rtx.c` CR = LF = 184071; every changed source file and the new `material_override.h` are CRLF; `git diff --stat` shows no rewrite of a source file. |
| Build | OK. `rdsp-vulkan_x86_64` Debug and Release up to date and linked (DLLs newer than every changed source). |
| Comments | OK (ASD-STE100, 1-2 lines). |

## Required changes

1. **`path_tracer_rgen.h:1901-1905` (with `material_override.h:89-100`): the tint of the surface look is in a different colour space from the tint of the bounce and of the cast light.**
   In `get_material` the tint multiplies the screen-unit (sRGB) value before `screen_to_hdr_color`, which applies `srgb_to_linear` first. A tint channel `t` then gives about `t^2.2` in linear: tint (1, 0.5, 0.5) shows (1, 0.22, 0.22) on the surface, but `get_bounce_emissive` (linear, `path_tracer_rgen.h:956-957`) and `copy_light` (linear light colour, `vk_rtx_buffer.cpp:88-90`) use (1, 0.5, 0.5). The look, its GI and its cast light disagree in hue, which is the risk the plan names ("look and cast light disagree").
   Change: keep the emission factor inside `screen_to_hdr_color` (same as `minfo.emission_scale`, accepted deviation 2), and multiply the tint on the HDR result, only when the tint bit is set, e.g.
   `emissive = screen_to_hdr_color( emission_screen ); if ( ( ov.x & MATERIAL_OVERRIDE_TINT ) != 0u ) emissive *= material_override_tint( ov.x );`
   with the emission factor alone applied to `emission_screen`. `screen_to_hdr_color` keeps the hue of its linear input (luminance path), so a tint on its output is a linear tint, the same as in the bounce and in the light polys. Then recompile and splice the changed blobs again (same procedure).

2. **`rtx_material_edit.cpp:365-367`: a NULL material reads row 0.**
   `const uint32_t index = material ? material->index : 0;` then tests `g_rows[0]`. Row 0 is shader 0 (`<default>`), which `UpdateRows` packs like any shader (the loop starts at 0), so an override with a tint on that name (`pt_mat_set "<default>" tint ...`) tints every light entity (light polys with `material == NULL`). The header and the impl report say a NULL material gives 1 1 1. Change: return 1 1 1 when `material` is NULL, before the row read.

## Optional nits

- `path_tracer_rgen.h:1737-1739`: `apply_material_override_albedo` reads the row, then `get_material_override` reads it again. Read `ov` once and give it to the albedo helper (one load less per primary/reflection hit; the compiler may already merge them).
- Bump: `normalMapLen` (Toksvig input) is from the unscaled normal map; with a bump override the Toksvig roughness does not follow the new strength. Acceptable for v1; say it in the phase 4 panel text if needed.
- The emission factor acts on screen units in primary/reflection rays (non-linear, like `pt_glow_scale`) and linearly in bounces. This follows the existing `emission_scale` and is documented as deviation 2; tell the user the factor is "perceived" brightness on the surface.
- Highlight colour goes through `screen_to_hdr_color` (24-step bisection) per pixel; only on the selected material, so the cost is acceptable.
