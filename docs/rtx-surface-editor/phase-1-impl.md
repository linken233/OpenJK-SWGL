# Phase 1 implementation report: override store and GPU buffer

Implementer: opus, 2026-12-01. Not committed. Game not launched.

## Files changed

New:
- `code/rd-vulkan/rtx/rtx_material_edit.h` - `rtxMaterialOverride_t`, layers, kinds, `RTX_MAT_F_*` field bits,
  GPU row layout (`RTX_MAT_ROW_*`, `RTX_MATERIAL_OVERRIDE_SIZE`), store / rows / pick / command API.
- `code/rd-vulkan/rtx/rtx_material_edit.cpp` - store, row build + staging upload, pick, `pt_mat_*` commands.

Modified (all pure additions, `git diff --stat`: 10 files, 84 insertions, 0 deletions):
- `rtx/vk_rtx.h` - `rtx_material_t::parent`; declarations `vk_rtx_peek_material`, `vk_rtx_materials_changed`.
- `rtx/vk_rtx_material.cpp` - `rtx_materials_changed` counter (bumped on activation in
  `vk_rtx_shader_to_material` and in `vk_rtx_clear_material_list`); `vk_rtx_peek_material` (no clear side
  effect, unlike `vk_rtx_get_material`); `frame->parent = mat->index` in `vk_rtx_build_frame_materials`.
- `vk_local.h` - `vk.buf_material_override`, `vk.buf_material_override_staging[VK_MAX_SWAPCHAIN_SIZE]`.
- `rtx/vk_rtx_buffer.cpp` - create (device + zero-filled staging per swapchain image, then
  `MarkStagingDirty`) in `vk_rtx_create_buffers`; destroy in `vk_rtx_destroy_buffers`;
  `RTX_MaterialEdit_UploadToStaging()` in `vkpt_light_buffer_upload_to_staging` after `vk_rtx_upload_materials`.
- `rtx/vk_rtx_shade.cpp` - 64 KB `qvkCmdCopyBuffer` staging -> device in `vkpt_light_buffer_upload_staging`
  (same transfer command buffer as the `LightBuffer` copy, every frame); `RTX_MaterialEdit_SetPick( readback.material )`
  in `vk_rtx_process_render_feedback`.
- `rtx/vk_rtx_bsp.cpp` - `vk_bind_storage_buffer( ..., BINDING_OFFSET_MATERIAL_OVERRIDE, ... )` in
  `vk_create_vertex_buffer_descriptor`; `RTX_MaterialEdit_ResetAll()` after `RTX_LightEdit_Reset` in `R_PreparePT`.
- `shaders/glsl/rtx/vertex_buffer.h` - `#define BINDING_OFFSET_MATERIAL_OVERRIDE 16` only.
- `tr_init.cpp` - commands `pt_mat_list`, `pt_mat_set`, `pt_mat_reset`, `pt_mat_aim`.
- `rtx/rtx_light_emissive.h/.cpp` - `RTX_LightEmissive_NumListed` / `RTX_LightEmissive_ListedName` (see deviations).

No change in `shader_data_rtx.c`, no GLSL change except the `#define`.

## Design notes

- Store: per layer a `std::vector<matEntry_t>` (stable order for listing / phase 4 `GetMaterialOverride`) plus
  `std::unordered_map<lower-case name, index>`. Removal is swap-with-last + index fix. Name: non-empty,
  `< MAX_QPATH`, else refused (not truncated). Cap `MAX_PBR_MATERIALS` per layer -> "material table full".
- `RTX_MaterialEdit_Set` sanitizes: masks `fields` to `RTX_MAT_F_ALL`, refuses non-finite set values
  (`std::isfinite`), refuses a kind outside 0..4, clamps to the 4.1 ranges, zeroes unset values (so `memcmp`
  detects "no change" and returns without a generation bump). `fields == 0` removes the entry.
  Each real change: layer `changed` flag, `g_generation++`, `RTX_LightEdit_BumpGeneration()`.
  Errors go to a local buffer (`RTX_MaterialEdit_LastError`) and to `RTX_LightEdit_SetError` (phase 4 LastError).
- Effective value per field: map if set, else global. `RTX_MAT_F_KIND` with `RTX_MATK_KEEP` in the map layer
  overrides a global kind back to the tracer kind.
- Row packing (as PLAN 4.5): `x` bits 0-2 kind, bits 3-9 = `fields & 0x7f` (rough, metal, spec, bump,
  albedo, emission, tint, same order as `RTX_MAT_F_*`), bit 10 highlight (defined, never set in this phase),
  bits 16-31 tint RGB565 (red low); `y/z/w` = `floatToHalf` pairs (lo | hi << 16 = `packHalf2x16` order).
  A row whose `x` is 0 is written all zero (kind keep only, or emission only on a listed shader).
- 4.2 emission rule: in `UpdateRows`, a shader whose lower-case name is in the emissive list never gets the
  emission bit (value stays in the store). `pt_mat_set ... emission` on such a shader is refused with a message.
- Row rebuild triggers: store generation, `vk_rtx_materials_changed()`, `RTX_LightEmissive_Generation()`,
  emissive list size. Rebuild: memset, mark every staging slot dirty, return early when both layers are empty
  (so no override = all-zero rows, no per-shader work). Shader rows: `i < MIN( tr.numShaders, MAX_PBR_MATERIALS )`,
  active and not a frame material, one hash lookup per layer per shader (no linear scan). Frame materials:
  second pass over `[0, MAX_PBR_MATERIALS)`, copy of the parent row.
- Upload: `UploadToStaging` (render thread, each frame) = `UpdateRows` + memcpy into
  `buf_material_override_staging[vk.current_frame_index]` only when that slot is dirty. The GPU copy runs every
  frame. Staging buffers are zero-filled at creation and marked dirty (covers `vid_restart` with non-zero rows).
- Pick: `SetPick` maps `readback.material & MATERIAL_INDEX_MASK`; index `>= tr.numShaders` -> `parent` of the
  frame material (0 = rejected); accepted only `0 < index < MIN( tr.numShaders, MAX_PBR_MATERIALS )` with
  `tr.shaders[index]` non-null; `~0u` -> -1. Reset to -1 in `ResetAll`.
- Commands (`pt_mat_list [filter]`, `pt_mat_set <name|aim> <key> <value|keep> [map|global]`,
  `pt_mat_reset <name|aim|all> [map|global]`, `pt_mat_aim`): each calls `R_SyncRenderThread()` then
  `RTX_LightEdit_IsReady()` ("RTX is not active" otherwise). Keys: kind (keep regular mirror glass water),
  roughness, metalness, specular, bump, albedo, emission, `tint r g b`; value `keep` clears the field. Default
  layer map. `pt_mat_list` calls `UpdateRows` (safe on the main thread after the sync) and prints each entry with
  the hex row of every shader index of that name, so `pt_mat_set` -> `pt_mat_list` shows the CPU rows change.
- `RTX_MaterialEdit_EmissionTint` returns 1 1 1 (no caller yet; real lookup in phase 2).

## Deviations from the plan

1. Buffer members are in `vk_local.h` (where `buf_light` and the other `vk.buf_*` live), not `vk_rtx.h`.
2. The rebuild/upload call is in `vk_rtx_buffer.cpp` (`vkpt_light_buffer_upload_to_staging`, after
   `vk_rtx_upload_materials`), not inside `vk_rtx_material.cpp`; the plan allows "or a sibling".
3. Two small accessors added to `rtx_light_emissive.h/.cpp` (`NumListed`, `ListedName`), not in the plan's file
   list. Reason: the 4.2 rule needs the emissive list names; the existing `RTX_LightEmissive_Count/Get` require
   `IsReady` and `BuildGroups` does not bump the emissive generation, so the list size is also a rebuild key.
4. `vk_rtx_clear_material_list` does not zero the rows itself; it bumps the materials-changed counter and the next
   `UpdateRows` writes all-zero rows (no active material) and marks every slot dirty. This keeps the rows touched
   only on the render thread (or main thread after sync).
5. `vk_rtx_peek_material` added (read-only access without the clear side effect of `vk_rtx_get_material`).
6. `rtxMaterialOverride_t` is defined in `rtx_material_edit.h`; phase 4 may move it to `rtx_light_edit_api.h`.
7. `pt_mat_set <name> <key> keep` (clear one field) is an addition to the plan's command syntax.

## Build results

`cmake -S . -B build` (new files), then target `rdsp-vulkan_x86_64` (only target touched; no cgame/ui/exe file
changed):
- Debug: success, 0 errors; touched files recompiled; no warning in any touched or new file (only pre-existing
  warnings at `tr_init.cpp` 506/570/572/607/1290, not in the diff).
- Release: success, 0 errors, no warning in touched files.

## Reviewer: look closely at

- Threading: `UpdateRows` runs on the render thread in the frame upload; commands mutate the store only after
  `R_SyncRenderThread()`. `R_PreparePT` calls `ResetAll` (same thread rules as `RTX_LightEdit_Reset`).
- `vk.current_frame_index` indexing of the staging array: same pattern as `buf_light_staging` (created for
  `swapchain_image_count`); guard `slot < VK_MAX_SWAPCHAIN_SIZE` and `buffer != VK_NULL_HANDLE`.
- The binding 16 is in the layout but no shader declares it yet (valid Vulkan, plan 4.5).
- Row bounds: every `g_rows` write is `< MAX_PBR_MATERIALS` (`numShaders` clamp, frame loop bound, `parent` check).
- C/GLSL agreement of the row layout is for phase 2 (`material_override.h` must follow `RTX_MAT_ROW_*`).
- The `vertex_buffer.h` `#define` shifts line numbers; blobs are not regenerated in this phase (phase 2 does).
