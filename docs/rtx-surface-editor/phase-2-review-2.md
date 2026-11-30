# Phase 2 review 2: tracer reads the overrides

Reviewer: opus, 2026-12-01. Game not launched.

## Verdict: VALIDATED (0 required changes)

## Required changes of review 1

| Change | Result |
|---|---|
| 1. Tint in linear HDR | Fixed. `get_material`: the emission factor alone multiplies `emission_screen` (inside `screen_to_hdr_color`, as `minfo.emission_scale`); the tint multiplies the HDR result, behind `MATERIAL_OVERRIDE_TINT`, before the shell term. `get_bounce_emissive` multiplies the linear texture emission by factor x tint; `copy_light` multiplies the linear light colour by the same tint (same RGB565 decode in C and GLSL). Surface, bounce and cast light now use the same linear tint. |
| 2. `EmissionTint` with a NULL material | Fixed. Returns 1 1 1 before the row read; row 0 (`<default>`) no longer tints light entities. Index = `material->index` (shader index for shader materials, own index for frame materials, which get the parent row in `UpdateRows`), bound `< MAX_PBR_MATERIALS`. |

## Other checks

| Check | Result |
|---|---|
| Default path without an override bit | OK. Kind: `kind == 0` returns the id. Albedo, bump, roughness, metalness, specular, emission, tint, highlight: each behind its bit. `emission_screen` local: same operations, same order as before. `n.xy *= 1.0` removal is exact. `copy_light`: `(c * m) * 1.0f` is exact. |
| Albedo nit | `apply_material_override_albedo( minfo, ov )`: `get_material` reads the row once; bounce callers pass `get_material_override( material_id )`. |
| Blobs (independent) | All 43 sources compiled with `glslangValidator 1.4.357 --target-env vulkan1.2 -DGLSL -S <stage> -V`. The six changed blobs are byte-identical to the fresh compile: direct_lighting 216276, indirect_lighting 263548, primary_rays 245160, reflect_refract 202900, radiance_cache_update 178336, restir_gi_spatial 84864. These are the only blobs that differ from HEAD. The other 37 are byte-identical to HEAD (28 of them differ from a fresh compile because of the older toolchain, as before). No glslang warning or error. |
| Symbol list | 43 = 43, same order as HEAD. |
| CRLF | `shader_data_rtx.c` CR = LF = 183963, no bare LF. Every changed source and `material_override.h` is CRLF; `vk_rtx_buffer.cpp` ends without a newline, as in HEAD. |
| Build | `rdsp-vulkan_x86_64` Debug and Release: success, no error or warning. |
| Comments | ASD-STE100, 1-2 lines. |

## Nits

None new. The open nits of review 1 (Toksvig with a bump override, emission factor in screen units on the surface, highlight cost) stay for the phase 4 panel text.
