# Phase 2 implementation report: tracer reads the overrides

Implementer: opus, 2026-12-01. Not committed. Game not launched.

## Files changed

New:
- `code/rd-vulkan/shaders/glsl/rtx/material_override.h` - buffer `MATERIAL_OVERRIDE_BUFFER { uvec4 rows[MAX_PBR_MATERIALS]; }`
  at `(VERTEX_BUFFER_DESC_SET_IDX, BINDING_OFFSET_MATERIAL_OVERRIDE, std430)`, readonly; row bit defines (same values
  as `RTX_MAT_ROW_*`); helpers `get_material_override`, `apply_material_override_kind`, `apply_material_override_albedo`,
  `material_override_tint`, `has_material_override_emission`, `material_override_emission`, `material_override_highlight`.
  Included only by `path_tracer_rgen.h` (right after `vertex_buffer.h`).

Modified:
- `shaders/glsl/rtx/path_tracer_rgen.h`
  - `get_hit_triangle`: `t.material_id = apply_material_override_kind( t.material_id )`.
  - `get_bounce_emissive`: emission factor x tint on the texture emission (after `emissive_factor`, before the shell).
  - `get_material`: albedo on `minfo.base_factor` right after `get_material_info`; bump replaces `n.xy *= 1.0`;
    roughness/metalness right after the physical-map block, before `is_mirror` and Toksvig; specular multiplies
    `specular_factor` after line 1870; emission x tint inside `screen_to_hdr_color(...)` next to `minfo.emission_scale`
    (the same place where the existing emissive factor acts).
- `raytracer/indirect_lighting.rgen`, `raytracer/radiance_cache_update.rgen`: `apply_material_override_albedo` on the
  bounce `minfo` (read by `get_bounce_base_color`).
- `raytracer/primary_rays.rgen`: `primary_emissive += material_override_highlight( triangle.material_id )` after
  `get_material` (see deviation 1).
- `shaders/spirv/shader_data_rtx.c`: 6 blobs spliced (below).
- `rtx/rtx_material_edit.cpp`: real `RTX_MaterialEdit_EmissionTint` (O(1): `g_rows[material->index]`, bound
  `< MAX_PBR_MATERIALS`, 1 1 1 when NULL / no tint bit; same RGB565 decode as `material_override_tint`).
- `rtx/vk_rtx_buffer.cpp`: `copy_light` multiplies the light colour by the tint; `RTX_MaterialEdit_UpdateRows()` at the
  top of `vkpt_light_buffer_upload_to_staging` so that the light polys and the shaders use the same rows in a frame.
- Comment nits of phase-1-review-1.md: fragment at `vk_rtx_buffer.cpp:580` rewritten ("Call after
  vk_rtx_upload_materials. Then the materials of this frame are active."); the 3+ line comments in
  `rtx_material_edit.h` (file header, row layout, store, rows) and the 4-line file header of `rtx_material_edit.cpp`
  reduced to two lines each.

## Row decode (C and GLSL agree)

| Field | C (`PackRow`) | GLSL |
|---|---|---|
| kind | `x & 7` (`RTX_MATK_*`: 1 regular, 2 mirror, 3 glass, 4 water) | `MATERIAL_OVERRIDE_KIND_*` 1-4 -> `MATERIAL_KIND_REGULAR/CHROME/GLASS/WATER`; 0 and 5-7 = no change |
| bits | `RTX_MAT_ROW_ROUGHNESS` 1<<3 ... `TINT` 1<<9, `HIGHLIGHT` 1<<10 | `MATERIAL_OVERRIDE_*` same values |
| y | `floatToHalf(rough) | floatToHalf(metal) << 16` | `unpackHalf2x16(y).x / .y` |
| z | specular, bump | `unpackHalf2x16(z).x / .y` |
| w | albedo, emission | `unpackHalf2x16(w).x / .y` |
| tint | RGB565 at bits 16-31, red low | `c & 31 / 31`, `(c>>5) & 63 / 63`, `(c>>11) & 31 / 31` |

## Blob regeneration

Tool: `C:\VulkanSDK\1.4.357.0\Bin\glslangValidator.exe --target-env vulkan1.2 -DGLSL -S <stage> -V`, through a script
in the scratchpad (`regen_rtx.py`). Old tree = `git archive HEAD code/rd-vulkan/shaders/glsl` exported to the scratchpad
(no worktree); new tree = working copy. Every one of the 43 blobs was compiled from both trees with the same glslang;
only blobs whose old and new compile differ were replaced, written as `0xNN`, 16 per line, CRLF.

Baseline check: for the six changed shaders the blob in HEAD is byte-identical to the HEAD tree compiled with this
glslang (so the splice holds only the shader change). 28 other blobs differ from their HEAD compile by 100 bytes (older
toolchain); they were not touched.

| Blob | HEAD | new |
|---|---|---|
| `direct_lighting_rgen` | 214244 | 216276 |
| `indirect_lighting_rgen` | 258796 | 263612 |
| `primary_rays_rgen` | 239344 | 245960 |
| `reflect_refract_rgen` | 197960 | 203700 |
| `radiance_cache_update_rgen` | 173584 | 178400 |
| `restir_gi_spatial_rgen` | 84608 | 84864 |

No other blob changed (the 5 rahit, rchit, rint, rmiss and all compute blobs are identical to HEAD). This is exactly the
expected list of the plan. Each spliced blob was re-parsed from the file and compared to its fresh compile: equal.

Symbol count: 43 before, 43 after; `diff` of the `const unsigned char` symbol list against HEAD: identical, same order.
`shader_data_rtx.c` CR count == LF count (184071).

## Deviations from the plan

1. Highlight is added in `primary_rays.rgen` (not in the plan's file list): `get_material` is shared with
   `reflect_refract`, and the plan says "primary rays only". One line after `get_material`.
2. Emission factor and tint in `get_material` multiply the screen-unit value inside `screen_to_hdr_color`, next to
   `minfo.emission_scale`, not the HDR result. `screen_to_hdr_color` is an inverse tone map (not linear); this keeps the
   new factor equal in effect to the existing emissive factor. The bounce path is linear (as `emissive_factor` there).
   Neither path scales the shell emission (`get_emissive_shell`).
3. `RTX_MaterialEdit_UpdateRows()` is also called at the top of `vkpt_light_buffer_upload_to_staging` (cheap early
   return when nothing changed) so the tint of the light polys is not one frame behind the shader rows.
4. Highlight pulse: `global_ubo.time` is in milliseconds (`refdef->time`), so the phase is
   `mod(time, 1000) * 2 pi / 1000` (1 Hz, no float precision loss on long sessions). Colour: screen-unit
   `(0.1, 0.35, 0.6) * pulse` through `screen_to_hdr_color`. The C side never sets the highlight bit yet (phase 4).

## Build results

Target `rdsp-vulkan_x86_64` (only renderer files changed):
- Debug: success, 0 errors, no warning in the touched files; `vk_rtx_shader.obj` (includes `shader_data_rtx.c`) rebuilt.
- Release: success, 0 errors, no warning in the touched files; `vk_rtx_shader.obj` rebuilt.
All six changed shaders compile with no glslang error or warning.

## Reviewer: check closely

- **Default path unchanged without an override bit.** Every effect is behind its bit:
  `apply_material_override_kind` returns the id when `kind == 0`; albedo / bump / roughness / metalness / specular are
  `if (bit)` blocks; emission and tint go through `has_material_override_emission`; highlight returns 0 without its bit.
  The only always-run code change is the removal of `n.xy *= 1.0` (exact no-op) and the split of the emission
  expression into a local (same operations, same order). C side: `copy_light` multiplies by `1.0f` without a tint
  (`(a * b) * 1.0f` is exact).
- Kind: only bits 28-31 change, only when the baked kind is REGULAR, CHROME, GLASS or WATER. The readback index
  (`material & MATERIAL_INDEX_MASK`) is unchanged; any-hit shaders are not affected (they do not include
  `path_tracer_rgen.h`).
- Row index: `material_id & MATERIAL_INDEX_MASK` (< 4096 = `MAX_PBR_MATERIALS`): no out-of-bounds read. Frame
  materials use their own index; phase 1 copies the parent row there.
- Roughness/metalness before `is_mirror` and Toksvig; `pt_roughness_override`/`pt_metallic_override` still win.
- Albedo also on the bounce `minfo` (indirect, radiance cache); emission and tint also in `get_bounce_emissive`.
  Not applied: `path_tracer_rgen.h` glass caustic tint (`get_material_info` at ~line 529) and the blended-layer
  `get_material_info` calls (~1496, ~1522); the plan does not list them.
- `copy_light` gets the tint only through `RTX_MaterialEdit_EmissionTint` (O(1)); a NULL material (light entity) gets
  1 1 1. `vk_rtx_light_scale` (also used for the light ranking at `vk_rtx_bsp.cpp:1739`) is unchanged.
- Bump factor 0 gives a flat normal map; max 4 saturates `n.z` to 0 (clamp in the existing code).

## Fixes after review 1

Implementer: opus, 2026-12-01. Not committed. Game not launched.

Required changes:
1. Tint in linear HDR (`path_tracer_rgen.h`, `get_material`): the emission factor alone multiplies `emission_screen`
   (inside `screen_to_hdr_color`, as `minfo.emission_scale`); the tint multiplies the HDR result, only behind
   `MATERIAL_OVERRIDE_TINT`. The surface, its bounce (`get_bounce_emissive`) and its light polys (`copy_light`) now
   use the same linear tint. Deviation 2 now applies to the emission factor only.
2. `RTX_MaterialEdit_EmissionTint` (`rtx_material_edit.cpp`): returns 1 1 1 for a NULL material before the row read;
   row 0 (`<default>`) no longer tints the light entities.

Nits:
- Done: `apply_material_override_albedo( minfo, uvec4 ov )` takes the row; `get_material` reads `ov` once. The bounce
  callers (`indirect_lighting.rgen`, `radiance_cache_update.rgen`) give `get_material_override( material_id )`.
- Not done (no code change needed in v1): Toksvig with a bump override, emission factor "perceived" on the surface,
  highlight bisection cost. Phase 4 panel text can name the first two.

Blobs: same procedure (`regen_rtx.py`, HEAD tree re-exported with `git archive`). The same six blobs differ from HEAD;
new sizes: direct_lighting 216276 (unchanged), indirect_lighting 263548, primary_rays 245160, reflect_refract 202900,
radiance_cache_update 178336, restir_gi_spatial 84864 (unchanged). 43 symbols = HEAD, same order.
`shader_data_rtx.c` CR = LF = 183963; every changed source is CRLF.

Build: `rdsp-vulkan_x86_64` Debug and Release, success, no warning or error.
