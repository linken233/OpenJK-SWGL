# RTX surface editor: plan review (2026-11-30)

Reviewer: plan reviewer (opus). Method: read PLAN.md and CONTEXT.md, then opened every cited file and
checked the claims against the code on `feature/rtx-surface-editor`. No code changed. All corrections
are applied in PLAN.md (single source of truth).

Verdict: **ready** after the corrections below. No blocker remains.

## Claims verified as correct

- API `rtxLightEdit_v1` version 7, table layout, `g_apiSync` with `R_SyncRenderThread` wrappers.
- Descriptor set `desc_set_vertex_buffer[]` built in `vk_create_vertex_buffer_descriptor`; bindings 1-15
  used, 16 free; `vkdescriptor_t` binding arrays are dynamic.
- Descriptors and all RTX pipelines are created per map in `vk_rtx_create_primary_rays_resources`, after
  the descriptors: a new binding needs no pipeline recreation work (the plan's risk is void).
- `LightBuffer` copied every frame from per-frame staging in a transfer submission that waits on the
  previous trace: correct place for the new copy.
- Material index = shader index; readback path; `get_material` line numbers; `MAX_MIRROR_ROUGHNESS` 0.02.
- Ctrl+T: free in `LE_ShortcutKey` (Z/Y/S/D/M only); client offers keys to cgame only outside console/menus.
- No `.mat`, `pt_mat_*`, `ledit_mat_*`, `ledit_surface` name collisions.

## Issues

| # | Severity | Issue | Change in PLAN.md |
|---|---|---|---|
| 1 | High | Albedo and emission overrides were applied only in `get_material` (primary + reflect/refract). Bounce hits use `get_bounce_base_color` / `get_bounce_emissive` (`indirect_lighting.rgen:395-399`, `radiance_cache_update.rgen:94-95`), so an edited surface would look edited but light its surroundings with the old values. | 4.5: albedo via `minfo.base_factor` also on the bounce `minfo`; emission/tint also on `get_bounce_emissive`. Phase 2 files and done criteria extended. |
| 2 | High | Roughness/metalness override placed "just before `pt_*_override`" comes after `is_mirror` and Toksvig (1855-1860): a mirror override would get Toksvig-adjusted texture roughness first and `is_mirror` would use the wrong value. | 4.5 and phase 2 done: override right after the physical-map block, before `is_mirror`. |
| 3 | High | Kind replacement in `get_hit_triangle` was unconditional: a SKY / INVISIBLE / TRANSPARENT / model-kind primitive could be turned into glass/mirror, breaking `is_sky` and the sky light. | 4.3: replace only when the baked kind is REGULAR, CHROME, GLASS or WATER; bits 0-27 untouched. |
| 4 | High | Emission tint on light polys was planned in `ApplyScale`; `ApplyScale` only fills `g_rtxEmissiveScale[]`. The light colour is scaled per frame in `copy_light` (`vk_rtx_buffer.cpp:56`). | 4.2: tint applied in `copy_light` via an O(1) lookup; moved from phase 3 to phase 2 (with the shader tint, so look and light change in one commit). |
| 5 | Medium | Pick of an animMap brush instance: the readback gives a frame material index (top of the table, `>= tr.numShaders`); the current code drops it. | 4.1/4.6: `parent` field on frame materials; pick maps frame → shader; bounds rule. Phase 1 files. |
| 6 | Medium | Double emission factor: a global `.mat` `emission` on a shader that casts light in this map would stack on the `.lgt` emissive factor. | 4.2: emission bit never set in the row for emissive-list shaders; commands redirect/refuse. |
| 7 | Medium | Rows rebuild trigger "when a material becomes active" had no mechanism; emissive-list changes also affect rows. | 4.5: explicit triggers (store generation, materials-changed counter, emissive generation), per-slot dirty flags; GPU copy every frame, CPU memcpy only when dirty. |
| 8 | Medium | `scope` stored inside each override conflicted with the two-layer store (which layer holds an entry with scope=global?). | 4.1: no `scope` member; layer named by each call; `ledit_mat_scope` moves an entry between layers as one undo group. |
| 9 | Medium | Undo keyed by shader index while the store is keyed by name (several indices per name). | 4.7: undo stores name + layer. |
| 10 | Medium | File parsing hardening missing: NaN/inf (`atof` accepts them, `Com_Clamp` passes NaN), name length, entry cap, unknown kinds, duplicate blocks, parse-session pairing. | 4.8 parsing rules; phase 3 done criteria. |
| 11 | Medium | Lifecycle/failure modes not listed (map change, save load, vid_restart, renderer switch, late model registration, remap, clear_material_list, reload, capacity, version skew). | New 4.9 table. |
| 12 | Medium | Feeder id: the next free id is `0x23`, `0x22` is `FEEDER_CHAR_MOVESET`. | 4.7 and phase 5. |
| 13 | Low | Row index bounds: `MAX_SHADERS` = 16384 but the GPU table has 4096 rows; `vk_rtx_upload_materials` already loops to `MAX_SHADERS` (pre-existing, not fixed). | 4.1: rows bounded by `MAX_PBR_MATERIALS`; do not copy that loop bound. |
| 14 | Low | Changed-blob list incomplete: `direct_lighting.rgen` includes `path_tracer_rgen.h` through `restir.h`. | Phase 2 done: expected blob list including `direct_lighting` and the `indirect_lighting` variants. |
| 15 | Low | API extension: positional `g_apiSync` initializer needs members appended in the same order; `IsReady` check on each new entry (renderer switch). | Phase 4 files + done. |
| 16 | Low | Name lookup per shader on each rebuild risks a linear scan (known hot-spot class). | Phase 1: hash by lowercase name. |
| 17 | Low | Done criteria not code-verifiable ("with Vulkan validation in mind"). | Phases 1-5: concrete grep/diff checks. |
| 18 | Low | Highlight lifetime not defined. | 4.5: never saved; cleared on editor/mode exit and map load; primary rays only. |
| 19 | Info | Pick limit: first blended layer hides the surface behind a decal/glass. | 4.6 known limit, listed in section 6 for the user. |
| 20 | Info | Phase 6 and open questions superseded by orchestrator decisions. | Status line, section 1, phase 6 heading, section 6 rewritten; new section 7 phase/model table. |

Count: High 4, Medium 8, Low 6, Info 2.

## Scope

No scope creep found beyond the user's goal. `pt_mat_*` renderer commands stay (small, useful for the
user without the cgame). Two-sided and per-face are out, as decided.
