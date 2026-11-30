# Phase 1 review 1: override store and GPU buffer

Reviewer: opus, 2026-12-01. Game not launched.

## Verdict: VALIDATED

Required changes: 0.

## Method

- Read CONTEXT.md, PLAN.md (4.1-4.9, phase 1 + done criteria), PLAN_REVIEW.md, phase-1-impl.md.
- Read the full `git diff` and the two new files; opened the code around every change (material
  activation, frame materials, descriptor helpers, staging upload, transfer submission).
- Built `rdsp-vulkan_x86_64` in Debug and Release myself (forced recompile of `rtx_material_edit.cpp` and
  `vk_rtx_buffer.cpp`): 0 errors, 0 warnings in the touched or new files.
- CRLF: every changed and new file has CR count == LF count.

## Done criteria (PLAN phase 1)

| Criterion | Result |
|---|---|
| Both configs build | yes |
| One create / one destroy for `buf_material_override` and for the staging array; one bind | yes (`vk_rtx_buffer.cpp` create/destroy, `vk_rtx_bsp.cpp` bind) |
| GPU copy in the transfer command buffer next to the `LightBuffer` copy | yes (`vkpt_light_buffer_upload_staging`) |
| Every row write bounded by `MAX_PBR_MATERIALS` | yes (shader loop `MIN( tr.numShaders, MAX_PBR_MATERIALS )`, frame loop `< MAX_PBR_MATERIALS`, `parent < MAX_PBR_MATERIALS`) |
| Staging memcpy behind the dirty flag | yes (`UploadToStaging`, per slot) |
| `pt_mat_set` changes the CPU rows, printed by `pt_mat_list` | yes (`List_f` calls `UpdateRows` after the sync and prints the hex rows) |
| No change in `shader_data_rtx.c` / shaders except the `#define` | yes (only `vertex_buffer.h`, +3 lines) |

## Checks

- **Layout**: C rows `uint32_t[MAX_PBR_MATERIALS][4]` = 64 KB, two `static_assert`s (16 B stride, equal to
  `RTX_MATERIAL_OVERRIDE_SIZE`). Matches the planned `uvec4 rows[MAX_PBR_MATERIALS]` std430 (16 B stride). Packing:
  kind bits 0-2, field mask bits 3-9 (same order as `RTX_MAT_F_*`), highlight bit 10, tint RGB565 bits 16-31,
  `y/z/w` = `floatToHalf` lo | hi << 16 = `packHalf2x16` order. No overlap. GLSL side is phase 2.
- **Descriptor**: `vkdescriptor_t` bindings and pool sizes are built from the dynamic binding list
  (`vk_rtx_create_descriptor_layout/pool`), so binding 16 gets its layout entry, its pool size and its write.
  Only `desc_set_vertex_buffer[]` holds it; the pipelines are created per map after the descriptors. A layout
  binding that no shader declares is valid.
- **Lifetime**: buffers are created in `vk_rtx_create_buffers` (RTX init) before any per-map descriptor, and
  destroyed in `vk_rtx_destroy_buffers` (device + every staging slot). Each buffer has its own `VkDeviceMemory`,
  so mapping the override staging while the light staging is mapped is valid. vid_restart: staging zero-filled
  and marked dirty at creation; `vk_rtx_clear_material_list` (RTX init, per map, `tr_init.cpp:1604`) bumps the
  counter, so the next upload rebuilds the rows. A DLL reload starts with `g_rowsValid = qfalse`. Map change:
  `R_PreparePT` -> `ResetAll` (store, pick, generation).
- **Sync**: the staging slot is `vk.current_frame_index`, same as `buf_light_staging`; the copy is in the
  transfer submission that waits on the previous trace and signals the current one, as the `LightBuffer` copy.
  `UploadToStaging` runs inside `vkpt_light_buffer_upload_to_staging` before `vk_begin_trace_rays` records the copy.
- **Default behaviour**: no store entry -> all-zero rows; no shader reads binding 16 yet; the rest of the diff
  is additive (`parent` is 0 for normal materials, set after `*frame = *mat` for frame materials). The
  materials-changed counter only moves on activation and list clear (`vk_rtx_shader_to_material` returns early
  for an active material; `vk_rtx_update_shader_material` has no caller), so no per-frame rebuild.
- **Parsing**: layer arg only stripped at `argc >= 5`; tint needs 3 values; unknown key/kind refused;
  non-finite values refused in `Sanitize`; values clamped to 4.1 ranges; names `>= MAX_QPATH` refused;
  4096-entry cap per layer. `aim` uses the pick, validated non-null at `SetPick` and reset on map load.
- **4.2 emission rule**: listed shaders never get the emission bit in `PackRow`; `pt_mat_set ... emission`
  on a listed shader is refused and points to `pt_ledit_emissive_scale` (exists).
- **Threading**: commands call `R_SyncRenderThread()` before any store access; `UpdateRows` runs on the render
  thread or on the main thread after the sync.

## Deviations (phase-1-impl.md)

1. Buffer members in `vk_local.h`: accepted (all `vk.buf_*` live there).
2. Upload call in `vk_rtx_buffer.cpp`: accepted (plan allows a sibling; it is right after `vk_rtx_upload_materials`).
3. `RTX_LightEmissive_NumListed/ListedName`: accepted; needed for 4.2, read-only, no `IsReady` side path.
4. Rows zeroed at the next `UpdateRows`, not in `vk_rtx_clear_material_list`: accepted; no RTX frame runs
   between the clear and the next upload, and the rows stay single-threaded.
5. `vk_rtx_peek_material`: accepted; `vk_rtx_get_material` would clear inactive slots.
6. `rtxMaterialOverride_t` in `rtx_material_edit.h`: accepted for this phase.
7. `pt_mat_set ... keep`: accepted; small and useful, no conflict.

## Optional nits

1. `rtx_material_edit.cpp:388` - `SetPick` maps through `parent` only when `index >= tr.numShaders`. Checking
   `vk_rtx_peek_material( index )->parent != 0` first would also be right if shaders registered later reach the
   frame-material range (pre-existing table collision class; the 64-slot margin makes it rare).
2. `vk_rtx_buffer.cpp:580` - comment "After the materials of this frame are active." is a fragment; STE form:
   "Call after vk_rtx_upload_materials. Then the materials of this frame are active."
3. `rtx_material_edit.cpp:773` and `:753` - `atof` turns a non-number ("abc") into 0 without a message.
4. `rtx_material_edit.h:11-15, 64-66, 80-82` - three-line comments; acceptable as file/block headers.
5. `UpdateRows` builds one `std::string` key per shader per rebuild; fine because a rebuild is rare.
