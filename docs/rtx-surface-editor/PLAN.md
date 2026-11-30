# RTX surface editor: plan

Status: reviewed (2026-11-30, see `PLAN_REVIEW.md`; corrections applied in place). Nothing in this plan is
implemented yet. Orchestrator decisions (CONTEXT.md) are final: map + global layers by shader name, Ctrl+T,
glass/water keep their shadows, no two-sided, no phase 6.

## 1. Goal

Extend the RTX light editor (`lightedit 1`, the `ledit_*` commands, tools 1-9, the Ctrl+M menu) so that
the user can aim at a surface, see its material as the tracer sees it, and change:

- roughness, metalness, specular factor, normal map strength (bump), albedo factor;
- emission strength and emission tint;
- material kind: regular, mirror (Q2RTX `CHROME`), glass, water;

with the interaction patterns of the lights (wheel on the active property, numeric entry, pipette,
undo/redo, Ctrl+S). The result is saved per map, or globally per shader name, reloaded at map load,
and applied without a map reload.

Out of scope: per-face overrides (phase 6, dropped by the orchestrator), shader text editing,
lightmaps or lightgrid in the tracer (forbidden), two-sided (see 3.6).

## 2. Current state (read on 2026-11-30, branch `feature/rtx-surface-editor`)

### 2.1 Light editor, end to end

- **API between cgame/ui and the renderer**: `code/rd-common/rtx_light_edit_api.h`. Name
  `rtxLightEdit_v1`, version 7 (lines 21-22). The client takes the table from
  `refexport_t::GetExtension` and uses it only when `version` matches (lines 13-17). Table:
  lines 187-292. Version 4 added the per-shader emissive factor (`CountEmissiveShaders`,
  `GetEmissiveShader`, `SetEmissiveScale`, lines 265-270); version 6 the emissive surfaces
  (`GetEmissiveSurface`, line 291).
- **Renderer side**: `code/rd-vulkan/rtx/rtx_light_edit.cpp` holds the records (`rtxLightRecord_t`,
  `rtx_light_edit.h:33-80`) and fills the table `g_apiSync` (`rtx_light_edit.cpp:1850-1886`). Each
  entry wraps the call in `R_SyncRenderThread()` (lines 1840-1848). `RTX_LightEdit_GetExtension`
  is at line 1888. Renderer console commands `pt_ledit_*` are registered in
  `code/rd-vulkan/tr_init.cpp:927-939`.
- **Per-shader emissive factor (closest precedent)**: `rtx_light_emissive.h:24-30`
  (`g_rtxEmissiveScale[MAX_SHADERS]` by shader index), `rtx_light_emissive.cpp:452-468`
  (`RTX_LightEmissive_Set`: clamp, `ApplyScale` on the light polys, `RTX_LightEdit_CountChange(1)`,
  `RTX_LightEdit_BumpGeneration()`). The factor reaches the GPU in word 5 bits 8-15 of the material
  table (`vk_rtx_material.cpp:729-740`); `vk_rtx_animate_materials` re-uploads every material when
  `RTX_LightEmissive_Generation()` changes (`vk_rtx_material.cpp:921-925`, `979-983`).
- **cgame side**: `code/cgame/cg_lightedit*.cpp`, shared state in `cg_lightedit_local.h`.
  Tools 1-9 (`cg_lightedit_local.h:9-17`), chosen with `weapon N` (`cg_lightedit.cpp:1680-1684`).
  Per frame: `CG_LightEdit_Frame` (`cg_lightedit.cpp:875-993`) reads buttons (fire, alt fire,
  walk = fine, use = goto), takes a snapshot of all records, picks, runs the tool.
  - **Picking is not a ray pick**: `LE_Snapshot` (`cg_lightedit.cpp:469-581`) projects each record
    origin and keeps those within `max(8, 0.015 * depth)` of the view axis, occlusion by
    `CG_Trace` (line 451). `LE_Pick` (584-612) sorts by depth, tool 1 cycles with the wheel. Emissive
    surfaces are records too (pass 2, `ledit_show >= 2`). There is no way today to pick an
    arbitrary surface.
  - Tool 5 (`cg_lightedit_props.cpp`, `LE_ToolProps` line 647): wheel changes the active property
    (`ledProp_t`, `cg_lightedit_local.h:151-165`), `]`/`[` (invnext/invprev) cycles it. With an
    emissive shader selected and no light, tool 5 scales the shader (`LE_EmissiveTool`, props line
    652; `cg_lightedit_emissive.cpp`, selection `s_emiSel` line 25).
  - Tool 6 pipette (`cg_lightedit_pipette.cpp:9-21`): clipboard `s_clip` + paste filter cycled by
    the wheel (all / colour / intensity / shape).
  - Undo (`cg_lightedit_undo.cpp:12-40`): groups of `ledUndoSub_t`; kinds `LEDU_SET .. LEDU_SKY`
    (`cg_lightedit_local.h:52-59`), merge of wheel gestures within 500 ms (`LE_UndoBeginMerge`).
    Emissive scale and sky already have undo kinds: the pattern to follow.
  - Keys (`cg_lightedit_keys.cpp:233-300`): Ctrl+Z/Y undo/redo, Ctrl+S save, Ctrl+D deselect,
    Ctrl+M menu, Del, Enter = numeric entry.
- **Menu**: `code/ui/ui_lightedit.cpp` (built into the exe, `code/CMakeLists.txt:330`). Pages
  Lights / Sky and sun / Emissive (`ui_lightedit.cpp:38-56`, emissive page at 160), feeders at
  562-780. Every change goes through cgame commands so that it stays undoable (lines 11-15).
- **Persistence**: `code/rd-vulkan/rtx/rtx_light_file.cpp`, text file `maps/<map>.lgt` v2 in the
  homepath. A file is a list of `{ key value... }` blocks classified by `source`
  (`ClassifyBlock`, 137-155: lgt, entity, added, emissive, emissive_surface, global; unknown blocks
  are kept and written back). Read: `ReadFileData` 214-235. Write: `RTX_LightFile_Save` 1112-1230,
  after `BackupFile` (`.lgt.bak`). `pt_lightgen` rewrites the file and keeps only the emissive,
  emissive_surface and global blocks (`RTX_LightFile_KeptBlocks`, 1427-1448). Load hooks in
  `R_PreparePT`: `vk_rtx_bsp.cpp:3319` (reset), `3334` (load), `3381` (apply).
- **Accumulation restart**: `vk_rtx_shade.cpp:1850-1856` compares `RTX_LightEdit_Generation()`.

### 2.2 How the tracer decides a surface's material

- **Material index = shader index.** `vk_rtx_shader_to_material` (`vk_rtx_material.cpp:496-680`)
  builds `rtx_materials[shader->index]` once (`active`), with stages, bundles, normal/physical map
  indices and `specular_scale` from the PBR port (`pStage->vk_pbr_flags`, lines 600-611), alpha test
  and blend mode. `remappedIndex` follows `remappedShader`/`updatedShader` (lines 503-507, 522).
  Frame materials for animMap brush instances are cloned at the top of the table
  (`vk_rtx_build_frame_materials`, 989-1057, `*frame = *mat`).
- **Upload**: `vk_rtx_upload_materials` (`vk_rtx_material.cpp:694-750`) writes
  `MATERIAL_UINTS = 6` words per material into `LightBuffer::material_table` and the stages into
  `material_stages`, only when `uploaded[current_frame_index]` is false. Word 0 low 16 bits are
  free ("albedo deprecated", line 708). `LightBuffer` is copied whole from a per-frame staging
  buffer each frame (`vk_rtx_buffer.cpp:515`, `576`, `814-820`; `vk_rtx_shade.cpp:2650`).
- **Kind and flags** (`shaders/glsl/rtx/constants.h:115-152`): kind in bits 28-31 of the
  per-primitive `material_id`, flags in bits 21-27, index in bits 0-11. The kind is baked:
  world at BLAS build (`vk_rtx_bsp.cpp:2412-2445`; only SKY is set, the glass/mirror name rules are
  commented out), models per frame (`compute_mesh_material_flags`, `vk_rtx_shade.cpp:294-304`).
  Every material is `MATERIAL_KIND_REGULAR` today (`vk_rtx_material.cpp:519`). Whether a world
  surface is in the opaque or the transparent BLAS depends on `RB_IsTransparent` (filters,
  `vk_rtx_bsp.cpp:1812-1835`), not on the kind.
- **GPU decode**: `get_material_info` (`vertex_buffer.h:585-632`), `MaterialInfo` (218-236; the
  Q2RTX fields `bump_scale`, `roughness_override`, `metalness_factor`, `specular_factor` are
  commented out at 228-231; `base_factor` is hard-coded 1.0 at line 621).
- **Shading**: `get_material` (`path_tracer_rgen.h:1708-1885`):
  - normal map: strength hook `n.xy *= 1.0` at line 1746;
  - without a physical map: `metallic = 0`, `roughness = 1` (1801-1802): every non-PBR JKA surface
    is a pure diffuse surface;
  - with a physical map: ORMS * `specular_scale` (1814-1851);
  - global debug overrides `pt_roughness_override` / `pt_metallic_override` (1862-1863): the exact
    place for a per-material override;
  - `specular_factor = mix(specular_scale.y, 1, metallic)` (1870);
  - emission `screen_to_hdr_color(correct_emissive(...) * minfo.emission_scale)` (1880).
- **Kinds in use**: `primary_rays.rgen:485-507` (chrome/screen/camera become REGULAR when
  `roughness >= MAX_MIRROR_ROUGHNESS`, so a mirror needs a low roughness), `reflect_refract.rgen:70-90`
  (water, slime, glass, chrome, screen, camera, transparent; reads the kind from the G-buffer),
  `path_tracer_rgen.h:520` (glass tint in caustic rays). All ray-gen shaders get their hit triangle
  through `get_hit_triangle` (`path_tracer_rgen.h:171-177`); the any-hit shaders call
  `load_and_transform_triangle` directly (`path_tracer_hit_shaders.h:71`).
- **Readback (the ray pick we need)**: `ReadbackBuffer` (`vertex_buffer.h:158-165`) gets the
  material of the centre pixel from `primary_rays.rgen:150-155`, `332-336`, `383-387` (first blended
  layer if any, else the hit triangle). `vk_rtx_process_render_feedback` (`vk_rtx_shade.cpp:1695-1795`)
  reads it each frame (`vk_rtx_readback`, `vk_rtx_buffer.cpp:623-632`), maps
  `material & MATERIAL_INDEX_MASK` to `tr.shaders[]` and, with `pt_verbose`, prints the stages
  ("rtx view"). The value is a few frames old (per-frame staging copy).

### 2.3 Shader blobs

`code/rd-vulkan/shaders/spirv/shader_data_rtx.c` is hand-maintained (43 `const unsigned char`
blocks today). Any GLSL change needs the procedure of memory `project_rdsp_vulkan_rtx_shader_regen`:
`glslangValidator --target-env vulkan1.2 -DGLSL -S <stage> -V`, compile the old and the new tree with
the same glslang, splice only the blobs that differ, check that the symbol list is the same as HEAD.

## 3. JkSunny's work and Q2RTX: what to adapt

### 3.1 What JkSunny has (`C:\Users\lambe\source\repos\BE-Arbiter\OpenJK`)

Branches checked: `JkSunny/pbr-rtx-inspector` (2026-08-30), `JkSunny/rtx-update` (merge of the
inspector, 2026-06-26), `JkSunny/pbr-inspector`, `eternaljk/rtx-update`. All MP (`codemp/rd-vulkan`).

- An ImGui inspector (`codemp/rd-vulkan/inspector/vk_imgui_*.cpp`). The shader window is a text
  and node editor of the shader script. "Apply" calls `R_UpdateShader( index, text, bulk )`
  (`codemp/rd-vulkan/tr_shader.cpp:3671`): it parses the text into a new `shader_t`
  (`<name>_updated`), stores it in `sh->updatedShader`, and calls `vk_rtx_update_shader_material`.
  Edits stay in memory (tab text cache); nothing is written to disk.
- Picking: a raster readback (`vk_imgui_readback.cpp`), each fragment writes shader index + depth;
  Ctrl+click opens the shader under the mouse.
- RTX settings window: sliders on existing cvars; a light poly inspector.
- No `materials.csv`, no `mat` command, no per-material roughness/metalness/kind values. `MAT_SetKind`
  is only the debug name rule for glass that we also have (commented out).

**Worth adapting**: the pick-then-edit workflow; the rule that an edit only invalidates the material
(re-upload, no map reload); showing the stages and textures of the picked shader (we already print
them with `pt_verbose`, `vk_rtx_shade.cpp:1724-1768`, reuse that text for the panel or a command).

**Not worth adapting**:
- ImGui: new dependency, MP-only, its own input capture; SP has its own overlay and menu system.
- Shader text editing (`R_UpdateShader`): SP has the `updatedShader` field (`tr_local.h:923`,
  read in `vk_rtx_material.cpp:506`) but no reparse path. Under RTX, `FinishShader` rewrites world
  shaders as vertex-lit (memory `project_rdsp_vulkan_rtx_lit_emissive_split`), static VBO data is
  cached, and the world BLAS flags are built once. It also changes the raster look, which is not the
  goal, and gives no persistence.
- The raster readback: it changes every raster pipeline; the RTX centre-pixel readback is already
  there.

MP vs SP: the inspector code depends on MP-only files and MP `refEntity_t`/model conventions; none of
it compiles in `code/` without a port. Nothing in this plan needs MP code.

### 3.2 Q2RTX material system (from memory of Q2RTX 1.6+, not checked against its source)

Q2RTX keeps per-material attributes in text `.mat` files (global files plus a per-map file) with
`bump_scale`, `roughness_override`, `metalness_factor`, `emissive_factor`, `specular_factor`,
`base_factor`, `kind`, `is_light`, `light_styles`, `synth_emissive`, ... The `mat` console command
acts on the material under the crosshair (readback), prints it, sets an attribute, and saves.

**Adapt**: the attribute names and meaning (absolute roughness override, metalness, specular factor,
base factor, bump scale, emissive factor, kind); the crosshair workflow; the layering global file +
map file (map wins).
**Do not adapt**: keying by texture path (JKA keys by shader name); `is_light`, `synth_emissive`,
`light_styles` (our emissive light polys come from glow stages and are already edited as emissive
surfaces).

## 4. Design

### 4.1 Data model

One override per **shader name** (case-insensitive), stored in the renderer:

```
typedef struct {
	int		fields;			// RTX_MAT_F_* bits: which values are set; 0 = no override
	int		kind;			// RTX_MATK_KEEP, _REGULAR, _MIRROR, _GLASS, _WATER
	float	roughness;		// 0..1, absolute
	float	metalness;		// 0..1, absolute
	float	specular;		// 0..4, factor on the dielectric F0 (specular_factor)
	float	bump;			// 0..4, normal map strength; only when the shader has a normal map
	float	albedo;			// 0..4, base colour factor (base_factor)
	float	emission;		// 0..100, factor on the emission of the surface look
	vec3_t	emissionTint;	// 0..1
} rtxMaterialOverride_t;
```

- A field that is not in `fields` keeps the tracer's own value. All-zero = no override, so a
  material without an override renders bit-for-bit as today. `kind` has its own bit in `fields`
  (`RTX_MAT_F_KIND`); `kind` is read only when that bit is set.
- Two layers: global (all maps) and map, each a separate name → `rtxMaterialOverride_t` table (no
  `scope` member in the struct: the layer that holds an entry is its scope). The effective value of a
  field is map if set, else global, else the tracer's own value. Every Set/Get/Reset call names the layer
  (`RTX_MAT_LAYER_MAP` / `_GLOBAL`); the editor's "scope" property is the layer it writes to (default
  map). `ledit_mat_scope global` on an entry moves the map-layer fields into the global layer (one undo
  group: map entry removed, global entry merged).
- Capacity: at most `MAX_PBR_MATERIALS` (4096) entries per layer; extra entries from a file are ignored
  with one warning. Names longer than `MAX_QPATH - 1` are rejected, not truncated (a truncated name is a
  different key).
- Shader index → CPU row: only indices `< MAX_PBR_MATERIALS` get a row (the GPU table size; the
  material id has 12 bits). Pre-existing, not fixed here: `vk_rtx_upload_materials` loops to
  `MAX_SHADERS` (16384) over a 4096-row table; do not copy that loop bound.
- **Keying by name**: several `shader_t` can share a name (e.g. world and model variants, different
  lightmap indices). An edit applies to every `tr.shaders[i]` with that name. A material built later
  (a model registered after the map load) takes its override in `vk_rtx_shader_to_material` by a
  name lookup.
- **Remapped shaders**: the override is looked up with the index in the primitive (before
  `remappedIndex`), which is also the index the readback gives. A remapped surface keeps the override
  of its original name. (Assumption: remaps are rare enough that this is acceptable.)
- **Frame materials**: their row is a copy of the parent's row (walk `anim_first`), refreshed with the
  parent. `triangle.material_id` is already the frame index after `animate_material`
  (`vertex_buffer.h:421`), so the GPU looks the row up with that index. Add a `parent` index to
  `rtx_material_t` (set in `vk_rtx_build_frame_materials`, 0 for a normal material) so that the C side
  can map a frame index back to its shader (needed by the rows and by the pick, 4.6).

### 4.2 Emission: no second control for the same thing

The existing per-shader emissive factor (`SetEmissiveScale`) already scales both the look and the
cast light of shaders that have light polys. Rule:
- shader in the emissive list (`RTX_LightEmissive_*`): the panel's "emission" edits that factor
  through the existing API and undo kind `LEDU_EMISSIVE`; it stays in the `.lgt` as today. The tint
  is a material field. Correction: `ApplyScale` (`rtx_light_emissive.cpp:84`) only fills
  `g_rtxEmissiveScale[]`; the light poly colour is scaled per frame in `copy_light`
  (`vk_rtx_buffer.cpp:56`, `RTX_LightEmissive_Scale`). The tint is applied there too, through an O(1)
  by-shader-index lookup `RTX_MaterialEdit_EmissionTint( material )` (1,1,1 without a tint), so the look
  and the cast light agree.
- When the CPU rows are built, a shader in the emissive list never gets the `emission` bit (the light
  factor already scales its look); a `.mat` `emission` value for such a shader is kept in the store and the
  file but not applied, and `pt_mat_set`/`ledit_mat_set emission` on it is redirected to the emissive
  factor (cgame) or refused with a message (renderer command). This prevents a double factor when a
  global entry meets a map where the shader casts light.
- any other shader (glow on a model, etc.): "emission" is the material field `emission` (look only).
  It does nothing on a shader without emission; the panel shows "no emission".

### 4.3 Kinds

Applied on the GPU in `get_hit_triangle` (`path_tracer_rgen.h:171-177`): if the material row has a
kind, the kind bits of `material_id` are replaced. Every ray-gen user (primary, reflect/refract,
indirect, radiance cache, ReSTIR GI) then sees the same kind; the any-hit shaders are not affected
(they only alpha-test). Verified: the only other caller of `load_and_transform_triangle` outside the
any-hit is `asvgf_gradient_reproject.comp:117`, which reads positions only.

- The kind is replaced **only when the baked kind is REGULAR, CHROME, GLASS or WATER**. SKY, INVISIBLE,
  TRANSPARENT, TRANSP_MODEL, CHROME_MODEL, SCREEN, CAMERA, LAVA, SLIME, EXPLOSION are never touched
  (a sky surface turned into glass would break the sky light and `is_sky` tests). Bits 0-27 (index,
  flags) are never touched.

- `MIRROR` = `MATERIAL_KIND_CHROME`. `primary_rays.rgen:490` drops the kind when
  `roughness >= MAX_MIRROR_ROUGHNESS` (0.02); so choosing mirror in the editor also sets roughness 0 when
  the entry has no roughness yet. This is done by the cgame (same undo group), not hidden in the renderer.
- `GLASS`, `WATER`: the refraction path of `reflect_refract.rgen`.
- **Limitation (accepted, to be told to the user)**: the BLAS membership does not change. A world
  surface in the opaque BLAS that becomes glass still blocks shadow rays and is hit as opaque by
  shadow/indirect rays. A transparent (blended) surface keeps its blended-layer treatment in
  `primary_rays` (`MAX_BLENDED_LAYERS`) before the kind applies. Moving a surface between BLAS needs a
  world geometry rebuild: not in this plan.
- `slime`, `lava`, `screen`, `camera`, `transparent`, `invisible` are not offered (no meaningful SP
  data, or special cases in `primary_rays`).

### 4.4 Two-sided

`MATERIAL_FLAG_DOUBLE_SIDED` is defined (`constants.h:132`) but no RTX shader reads it; back faces are
already flipped to the viewer (memory `project_rdsp_vulkan_rtx_stage_compose`). There is nothing to
switch: two-sided is not offered. Tell the user.

### 4.5 GPU data path

**Decided** (reviewer): a new storage buffer
`layout(set = VERTEX_BUFFER_DESC_SET_IDX, binding = BINDING_OFFSET_MATERIAL_OVERRIDE, std430) readonly buffer
MATERIAL_OVERRIDE_BUFFER { uvec4 rows[MAX_PBR_MATERIALS]; } material_override;` with
`#define BINDING_OFFSET_MATERIAL_OVERRIDE 16` (verified free: the set uses 1-15; binding 0 unused), declared
in a new header `shaders/glsl/rtx/material_override.h` that only `path_tracer_rgen.h` includes. The
`#define` goes in `vertex_buffer.h` next to the other binding numbers (C and GLSL both read it; a `#define`
does not change any SPIR-V). The buffer declaration stays out of `vertex_buffer.h`.
- uvec4 has a 16-byte stride in std430 and std140; the C side is `uint32_t rows[MAX_PBR_MATERIALS][4]`
  (64 KB). Add a `static_assert( sizeof(rows) == MAX_PBR_MATERIALS * 16 )`.
- Buffers: `vk.buf_material_override` (device local, `TRANSFER_DST | STORAGE`) and
  `vk.buf_material_override_staging[i]` for `i < vk.swapchain_image_count` (host visible + coherent,
  `TRANSFER_SRC`), created in `vk_rtx_create_buffers` (`vk_rtx_buffer.cpp:769`, called once at RTX init,
  `vk_rtx.cpp:291`) and destroyed in `vk_rtx_destroy_buffers` - same pattern as `buf_light`. Fill the
  staging buffers with zeros at creation.
- Binding: one `vk_bind_storage_buffer( descriptor, BINDING_OFFSET_MATERIAL_OVERRIDE, VK_SHADER_STAGE_ALL,
  vk.buf_material_override.buffer )` in `vk_create_vertex_buffer_descriptor` (`vk_rtx_bsp.cpp:103`).
  Verified: no pipeline recreation work is needed. The descriptor sets and every pipeline that uses
  `vk.desc_set_vertex_buffer[0].layout` are created per map in `vk_rtx_create_primary_rays_resources`
  (`vk_rtx_bsp.cpp:208-222`), after the descriptors. A layout binding that no shader declares is valid
  Vulkan, so phase 1 can add it before phase 2 reads it.
- Sync: record the copy in the transfer command buffer next to `vkpt_light_buffer_upload_staging`
  (`vk_rtx_shade.cpp:2759`). That submission already waits on the previous frame's `trace_finished`
  semaphore and signals `transfer_finished` for the trace; nothing else is needed. The GPU copy runs
  **every frame** (64 KB; skipping it would need per-slot bookkeeping of the single device buffer for no
  gain). Only the CPU memcpy into the staging slot is conditional (below).

Rejected fallback: appending to `LightBuffer` changes every blob that declares `LightBuffer`.

Row packing (16 bytes, all zero = no override):
- `x`: bits 0-2 kind (0 keep, 1 regular, 2 chrome, 3 glass, 4 water); bits 3-10 field mask
  (rough, metal, spec, bump, albedo, emission, tint, highlight); bits 11-31 free.
- `y`: `packHalf2x16(roughness, metalness)`
- `z`: `packHalf2x16(specular, bump)`
- `w`: `packHalf2x16(albedo, emission)`; the tint goes in `x` bits 16-31 as RGB565 (enough for a tint).
  (Implementer may choose another packing; the reviewer checks C and GLSL agree.)

Upload: the renderer keeps `uint32_t rows[MAX_PBR_MATERIALS][4]` on the CPU, all zero at start and after
`vk_rtx_clear_material_list`. The rows are rebuilt (on the render thread, in the per-frame upload path,
before the staging copy) when any of these changes: `RTX_MaterialEdit_Generation()`, the count of
active materials (a model registered after the map load; `vk_rtx_shader_to_material` bumps a
"materials changed" counter when it activates one), `RTX_LightEmissive_Generation()` (emissive list
changes the emission rule of 4.2). A rebuild marks every staging slot dirty (`dirty[swapchain_image_count]`);
the upload of frame slot `vk.current_frame_index` does the 64 KB memcpy only when its slot is dirty, then
clears it. Every store change also calls `RTX_LightEdit_BumpGeneration()` so that the accumulation
restarts (`vk_rtx_shade.cpp:1850-1856`).

Shader use. A helper in `material_override.h`, `uvec4 get_material_override( uint material_id )`, reads
`rows[material_id & MATERIAL_INDEX_MASK]` (the index before remap, as the readback). Each effect only when
its bit is set; with every bit clear the code path is the same arithmetic as today:
- bump: replaces `1.0` in `n.xy *= 1.0` (`path_tracer_rgen.h:1746`);
- albedo: multiplies `minfo.base_factor` right after `get_material_info` in `get_material`, **and** in the
  two bounce users (`indirect_lighting.rgen:395`, `radiance_cache_update.rgen:94`, both via
  `get_bounce_base_color`, which reads `minfo.base_factor`). Without this, an edited surface looks edited
  only in primary and reflection rays, not in GI.
- roughness / metalness: replace the values **right after the physical-map block (line ~1851), before
  `is_mirror` and the Toksvig adjustment (1855-1860)**, not just before the `pt_*_override` lines. So a
  mirror with roughness 0 passes `is_mirror` and skips Toksvig; the debug cvars (1862-1863) still win.
- specular: multiplies `specular_factor` (line 1870);
- emission / tint: multiply `emissive` at line 1880 **and** the result of `get_bounce_emissive`
  (`path_tracer_rgen.h:946`) so that bounces see the same emission;
- highlight bit: the selected material pulses (adds a small tinted emission using `global_ubo.time`),
  so the user sees what is selected. Primary rays only. Never saved; cleared on editor exit, on surface
  mode exit and at map load.

### 4.6 Selection by ray pick

New API call `PickMaterial( int *shader, char *name, int nameSize )`: the shader index of the last
readback (`readback.material & MATERIAL_INDEX_MASK`, stored by `vk_rtx_process_render_feedback`),
or -1 (sky, nothing, readback not ready). The readback is the screen centre = the crosshair, also with
the editor's free camera. Latency of a few frames: acceptable for aim-and-click; the cgame shows the
aimed name live so the user sees what a click takes.
- Frame materials: an index `>= tr.numShaders` is a frame material; map it to its shader with the
  `parent` field (4.1). The current `rtx view` code (`vk_rtx_shade.cpp:1716`) drops such indices; the pick
  must not.
- Bounds: accept only `0 < index < MIN( tr.numShaders, MAX_PBR_MATERIALS )` after the parent mapping.
- Known limit (tell the user): the readback gives the first blended layer in front of the surface
  (`primary_rays.rgen:332-336`), so a decal or a glass pane hides the surface behind it. Changing that
  needs a new `ReadbackBuffer` field, which changes every blob: not in this plan.
- `vk_rtx_process_render_feedback` runs on the render thread; the stored index is an `int` written
  there and read by the API under `R_SyncRenderThread()`.

### 4.7 Editor UX (integrated into the light editor)

A **surface mode** of the light editor, toggled by a new command `ledit_surface [0|1]`, key **Ctrl+T**.
Verified free: `LE_ShortcutKey` (`cg_lightedit_keys.cpp:233-290`) uses Ctrl+Z/Y/S/D/M only; the
client (`cl_lightedit_keys.cpp`) offers keys to the cgame only outside the console and menus, where the
console's Ctrl shortcuts (A/E/L/P/N) do not apply. Handle `A_CAP_T` and `A_LOW_T`, ignore repeats, as
Ctrl+M does. In `ledit_writebinds` only a comment line ("Ctrl+T works without a bind"), like Ctrl+Z.
Surface mode is refused (message) when `IsAvailable()` is false (no RTX, raster renderer active). In
surface mode the light icons are hidden and the tools act on materials:

| Tool | Light mode (today) | Surface mode |
|---|---|---|
| 1 Select | select light | fire: select the aimed material; alt fire: add/remove it to the selection |
| 5 Props | edit light property | wheel: edit the active material property; `]`/`[` cycle; walk = fine step; Enter = numeric entry |
| 6 Pipette | copy/paste light | fire: copy the aimed material's override; alt fire: paste to the aimed or selected materials; wheel: filter (all / surface = rough+metal+spec+bump / kind / emission+tint / albedo) |
| 8 Delete | remove light | fire: reset the aimed (or selected) material's override in its scope |
| others | unchanged | message "not in surface mode" |

- Properties (`ledMatProp_t`): kind, roughness, metalness, specular, bump, albedo, emission, tint hue,
  tint saturation, scope. A property is shown as "keep (tracer value)" until set; the first wheel step
  starts from the tracer's own value (roughness 1 / metal 0 without a physical map; "texture" with one).
- Panel: aimed shader name (live), selected shader name, base kind, normal/physical map present,
  each property with base → override, scope, "M" when unsaved.
- Undo: new kind `LEDU_MATERIAL` (appended after `LEDU_SKY`) with before/after `rtxMaterialOverride_t`
  + layer + **shader name** (not the index: several indices share a name, and the store is keyed by
  name); the wheel merge (`LE_UndoBeginMerge` + `LE_HashTargets`) as for lights. Emission on an
  emissive-list shader keeps `LEDU_EMISSIVE`. The undo stack is cleared at map load as today.
- Ctrl+S: `ledit_save` saves the `.lgt` (as today) and the material files when they changed.
  `ledit_reload` reloads both.
- Console commands (cgame, undoable): `ledit_mat_list [filter]` (overridden materials),
  `ledit_mat_select <name|aim|none>`, `ledit_mat_set <prop> <value>` on the selection,
  `ledit_mat_reset <name|aim|all>`, `ledit_mat_scope <map|global>`.
- Menu: a fourth page "Materials" in `ui_lightedit.cpp`: list of overridden materials (feeder),
  fields for the selected one, buttons Reset / Scope; all changes through the cgame commands. New feeder
  id **`FEEDER_LIGHTEDIT_MAT 0x23`** in `code/ui/menudef.h` (0x22 is `FEEDER_CHAR_MOVESET`). The ui reads
  through `re.GetExtension` and checks the version too (`ui_lightedit.cpp:224-225`).

### 4.8 Files on disk

- Per map: `maps/<map>.mat`; global: `materials/global.mat` (homepath, written with
  `ri.FS_FOpenFileWrite`, read with `ri.FS_ReadFile`, so a pk3 can ship them). A separate file, not
  `.lgt` blocks: the `.lgt` is rewritten by `pt_lightgen` (`RTX_LightFile_KeptBlocks` would have to
  learn a new kind), and a global layer does not belong in a per-map light file.
- Same block syntax as the `.lgt` (reuse the tokenizer of `rtx_light_file.cpp`: move `ParseFile`,
  `fileBlock_t` and the `Put*` helpers to a small shared unit, or copy the 60 lines; the implementer
  chooses, the reviewer checks no behaviour change of the `.lgt`):

```
version 1
{
	shader "textures/kejim/floor01"
	kind mirror
	roughness 0.05
	metalness 1
}
```
- Only set fields are written. Unknown keys are kept and written back. A `.bak` copy before each write,
  as `BackupFile` does. A file is written only when its layer changed since the last load/save.
- Load in `R_PreparePT` next to the `.lgt` load (`vk_rtx_bsp.cpp:3334`): reset both layers, read the
  global file, read the map file. The order against material building does not matter: the rows are
  built from the store at the next upload (4.5). Reading the global file at each map load also picks up
  edits saved from another map.
- Parsing rules (the file comes from the homepath or a pk3: untrusted input):
  - the tokenizer is `COM_ParseExt` (bounded tokens) inside a matched `COM_BeginParseSession` /
    `COM_EndParseSession` (SP sessions nest: memory `project_rdsp_vulkan_parse_session_leaks`);
  - a block without `shader`, or with a name `>= MAX_QPATH`, is kept as an unknown block and written back
    unchanged, not applied;
  - numbers: reject non-finite values (`atof` accepts "nan"/"inf"; `Com_Clamp` lets NaN through) with
    `Q_isnan`/`isfinite`, then clamp to the ranges of 4.1;
  - `kind`: whitelist `keep regular mirror glass water`; any other word = key ignored and kept;
  - duplicate `shader` blocks in one file: the last wins, one warning;
  - at most 4096 applied entries per layer (4.1);
  - `version` greater than 1: read what is known, warn once, keep unknown keys.
- Writing: shader names are written with the `Quote` helper of `rtx_light_file.cpp`; the path is
  `maps/<worldData.baseName>.mat` as for the `.lgt`.

### 4.9 Lifecycle and failure modes (each must be handled; reviewers check them)

| Event | Required behaviour |
|---|---|
| Map change, save load (= map load) | `R_PreparePT` resets both layers and reads the files again; rows all zero until the next upload rebuild; highlight off; cgame clears material selection and undo (as for lights). Unsaved edits are lost, as for lights. |
| `vid_restart` | GPU buffers follow `vk_rtx_create/destroy_buffers`; the store is CPU memory of the renderer DLL and is rebuilt by the next `R_PreparePT`. Unsaved edits are lost, as for lights. |
| `g_FastRendererSwitch` / raster renderer active | `DR_GetExtension` (`cl_dualref.cpp:738`) returns the Vulkan table even when the other renderer draws. Every new API entry starts with the `RTX_LightEdit_IsReady()` check of the existing entries and fails cleanly; surface mode is refused. |
| Model registered after the map load | its material activates in `vk_rtx_shader_to_material`; rows rebuilt (4.5). |
| Shader remap (`remappedShader`) | override of the original name (4.1); no crash when the remap target has no row. |
| `vk_rtx_clear_material_list` (destroy of the RTX resources) | rows zeroed, every staging slot dirty. |
| `pt_mat_reload` / `ledit_reload` | both layers re-read; one generation bump; undo cleared for materials. |
| File missing / empty / garbage | no error, no entry; garbage tokens are ignored by the block parser. |
| 4096 entries per layer reached | Set returns false with `LastError` "material table full". |
| Shader index `>= MAX_PBR_MATERIALS` | no row (cannot be addressed by the 12-bit id); pick returns -1. |
| Two binaries out of step | version 8 check in cgame and ui disables the editor (existing behaviour). |

## 5. Phases

Common to every phase:
- Build both configs (the user runs Debug):
  `cmake --build build --config Debug --target <targets> -- -m -v:minimal -nologo` then `--config Release`.
  Targets: `rdsp-vulkan_x86_64` (renderer), `swglgamex86_64` (game + cgame), `SWGL_SP.x86_64` (exe + ui).
  A new file under `code/rd-vulkan/rtx/` is picked up by the glob (`code/rd-vulkan/CMakeLists.txt:176`)
  only after a CMake configure (`cmake -S . -B build`). A new cgame file must be listed in
  `code/game/CMakeLists.txt` (SPGameCGameFiles, ~line 195-278).
- No game launch. Edit with the Edit tool (CRLF files). ASD-STE100 comments, one or two lines.
- Reviewer always checks: no change of behaviour without an override (all-zero rows); `git diff --stat`
  shows no CRLF→LF rewrite; only the phase's files are staged; `docs/perf-2026-11-23/` untouched.

### Phase 1: renderer override store and GPU buffer (no shader read yet) - opus

Files: new `code/rd-vulkan/rtx/rtx_material_edit.h/.cpp`; `vk_rtx_material.cpp`
(`parent` field and "materials changed" counter in `vk_rtx_shader_to_material` /
`vk_rtx_build_frame_materials`; row rebuild call in the upload path); `vk_rtx.h` (buffer members, `parent`
in `rtx_material_t` if declared there); `vk_rtx_buffer.cpp` (create/destroy buffer + staging, conditional
memcpy into staging in `vkpt_light_buffer_upload_to_staging` or a sibling); `vk_rtx_shade.cpp` (GPU copy
next to line 2759; store the pick index in `vk_rtx_process_render_feedback`, with the parent mapping);
`vk_rtx_bsp.cpp` (descriptor binding at line ~124, store reset at `R_PreparePT`);
`shaders/glsl/rtx/vertex_buffer.h` (the `#define BINDING_OFFSET_MATERIAL_OVERRIDE 16` only);
`tr_init.cpp` (commands).

Responsibilities:
- the name → `rtxMaterialOverride_t` store, two layers, `RTX_MaterialEdit_Set/Get/Reset/Generation`,
  case-insensitive name hash (not a linear `Q_stricmp` scan per shader: memory
  `project_rdsp_vulkan_model_cache_linear_scan`);
- the CPU rows and their rebuild triggers (4.5), the 4.2 emission rule, frame material rows;
- buffer, staging, per-frame copy, descriptor binding (4.5);
- `RTX_MaterialEdit_EmissionTint( const rtx_material_t * )` (returns 1,1,1 in this phase's callers: none
  yet);
- renderer commands for testing without cgame: `pt_mat_list [filter]`, `pt_mat_set <name|aim> <key> <value>
  [map|global]`, `pt_mat_reset <name|aim|all> [map|global]`, `pt_mat_aim` (prints the readback shader).
  Each command calls `R_SyncRenderThread()` first and prints a message when RTX is not active.
- Every store change bumps `RTX_LightEdit_BumpGeneration`.

Risks: render-thread race (store written on the main thread under `R_SyncRenderThread`, read by the
render thread); row index out of `MAX_PBR_MATERIALS`; forgetting the destroy of the staging buffers.
(Checked by the plan reviewer: no pipeline recreation is needed, 4.5.)

Done (code-only checks): both configs build; `git grep buf_material_override` shows exactly one create and
one destroy for the device buffer and for the staging array, and one bind in
`vk_create_vertex_buffer_descriptor`; the GPU copy is in the transfer command buffer next to
`vkpt_light_buffer_upload_staging`; every row write is bounded by `MAX_PBR_MATERIALS`; the staging memcpy is
behind the dirty flag; `pt_mat_set` changes the CPU rows (printed by `pt_mat_list`); `git diff --stat`
shows no change in `shader_data_rtx.c` or any `.glsl/.rgen/.h` under `shaders/` except the one `#define`.

### Phase 2: tracer reads the overrides; blob regeneration - opus

Files: `shaders/glsl/rtx/material_override.h` (new), `path_tracer_rgen.h` (`get_hit_triangle`,
`get_material`, `get_bounce_emissive`), `raytracer/indirect_lighting.rgen` and
`raytracer/radiance_cache_update.rgen` (albedo on the bounce `minfo`), `shaders/spirv/shader_data_rtx.c`
(spliced blobs only); `vk_rtx_buffer.cpp` `copy_light` (emission tint on the light polys, 4.2) and
`rtx_material_edit.cpp` (real `RTX_MaterialEdit_EmissionTint`).

Responsibilities: decode the row; kind replacement in `get_hit_triangle` with the baked-kind whitelist
(4.3); field application at the points in 4.5, including the bounce paths; highlight pulse; tint on the
light polys; regenerate the changed blobs with the procedure of memory
`project_rdsp_vulkan_rtx_shader_regen` (old and new tree, same glslang, splice the differing blobs only).

Risks: a field applied unconditionally changes every surface (must be guarded by its bit); a wrong
splice (symbol missing or truncated: memory `project_rdvulkan_compile_bat_truncates`); the readback
`material` must stay the unmodified index (kind replacement must not touch bits 0-27); float16 range of
the factors (max 100: fine); look and cast light disagree if the tint is applied on one side only.

Done (code-only checks): both configs build; the symbol list of `shader_data_rtx.c` is identical to HEAD
(43 symbols); the changed blobs are exactly the shaders that include `path_tracer_rgen.h` directly or
through `restir.h` (expected: `primary_rays`, `reflect_refract`, `indirect_lighting` (all its variants),
`direct_lighting`, `radiance_cache_update`, `restir_gi_spatial`; list them in the impl report with
old/new sizes; any other changed blob is a defect); reviewer reads the GLSL diff for: every effect behind
its bit, roughness/metalness override before `is_mirror`, kind replaced only in bits 28-31 and only for
the whitelisted baked kinds, albedo and emission also on the bounce path; `copy_light` multiplies by the
tint only through the O(1) lookup.

### Phase 3: material files - sonnet

Files: new `code/rd-vulkan/rtx/rtx_material_file.h/.cpp` (or inside `rtx_material_edit.cpp`); optional
small shared tokenizer extracted from `rtx_light_file.cpp`; `vk_rtx_bsp.cpp` (load call next to 3334).

Responsibilities: read/write `maps/<map>.mat` and `materials/global.mat` (4.8) with the parsing rules
of 4.8; `.bak` before write; unknown keys and blocks kept; write a layer only when it changed; renderer
commands `pt_mat_save`, `pt_mat_reload`. (The tint on the light polys moved to phase 2.)

Risks: a tokenizer refactor that changes `.lgt` parsing (preferred: copy the ~60 lines; if extracted, the
reviewer diffs the logic line by line); a name with spaces/quotes (reuse `Quote`); writing the global
file from a map with no global edits must not drop entries of other maps (the global layer is loaded
whole and written whole, and is not written when unchanged); NaN/inf values; oversized names.

Done (code-only checks): both configs build; reviewer checks the round trip by reading the code (parse →
store → write gives the same keys, unknown keys preserved), every numeric read goes through the finite
check + clamp, the 4096 cap, the name length check, the matched parse session, backup before write, and
that `rtx_light_file.cpp` has no diff (or a line-by-line identical extraction).

### Phase 4: API v8 and cgame surface mode - opus

Files: `code/rd-common/rtx_light_edit_api.h` (version 8: `rtxMaterialDesc_t` = override of each layer +
effective values + read-only base info: name, base kind, has normal map, has physical map, emissive-list
index or -1; `GetMaterial`, `SetMaterial( name, layer, override )`, `ResetMaterial( name, layer )`,
`PickMaterial`, `SetMaterialHighlight`, `CountMaterialOverrides`/`GetMaterialOverride` for lists;
Save/Reload also cover materials). New members are **appended** after `GetEmissiveSurface` under a
"Version 8." comment, and `g_apiSync` (positional initializer, `rtx_light_edit.cpp:1850`) gets them in the
same order; every entry has an `LS_*` wrapper with `R_SyncRenderThread()` and the `IsReady` check;
`rtx_light_edit.cpp` (table, sync wrappers); new `code/cgame/cg_lightedit_material.cpp`;
`cg_lightedit_local.h`; `cg_lightedit.cpp` (mode flag, frame dispatch, panel, commands);
`cg_lightedit_props.cpp` (numeric entry hook); `cg_lightedit_undo.cpp` (`LEDU_MATERIAL`);
`cg_lightedit_keys.cpp` (Ctrl+T); `cg_lightedit_label.cpp` (`ledit_writebinds` text);
`code/game/CMakeLists.txt`.

Responsibilities: surface mode, tools 1/5/8 in surface mode, multi-selection of materials, panel,
live aimed name, highlight of the selection, undo/redo with wheel merge, `ledit_mat_*` commands,
`ledit_save`/`ledit_reload` integration, emission routing of 4.2.

Risks: the version check rejects a stale DLL (all three binaries must be rebuilt: say so in the
report); `rtxLightDesc_t`-based code paths (ActionTargets, selection pruning in `LE_Snapshot`) must
not see material ids as light ids (keep a separate selection vector); undo of a material edit after a
map change (clear on map load like the light undo).

Done (code-only checks): both configs build for the three targets; reviewer checks the mode cannot
leave light-mode behaviour changed (tools in light mode untouched: the diff of each light tool is only a
surface-mode early branch), every edit path creates exactly one undo group, undo stores the name, the
API members are appended (no reordering) with `version 8`, `g_apiSync` order matches the struct,
highlight is cleared on mode exit and map load, Ctrl+T handles both cases and ignores repeats.

### Phase 5: pipette, menu page, help - sonnet

Files: `cg_lightedit_pipette.cpp` (material clipboard + filters), `cg_lightedit_material.cpp`
(tool 6 in surface mode), `code/ui/ui_lightedit.cpp/.h` (page "Materials", feeder, fields, scripts),
`code/ui/ui_main.cpp` (feeder dispatch, as for `FEEDER_LIGHTEDIT_EMI`), the help lines of
`LE_DrawHelp` (`cg_lightedit.cpp:2165`).

Responsibilities: copy/paste with filters, paste onto a multi-selection as one undo group; menu page
that only calls cgame commands; help text of surface mode.

Risks: menu text is a C++ raw string with an optional external `ui/lightedit.menu`: keep both in step;
feeder id `0x23` (4.7; `0x22` is taken).

Done (code-only checks): both configs build; reviewer checks paste = one undo group, the menu sends only
commands, the feeder id is unique in `menudef.h`, `ui_main.cpp` dispatches it in the same three places as
`FEEDER_LIGHTEDIT_EMI` (lines ~1463, ~3309, ~3594).

### Phase 6: OUT OF SCOPE (orchestrator decision 2026-11-30). Kept as a sketch only; do not implement.

Only if the user wants one face different from the other faces of the same shader.
Design sketch: an edited world face gets a clone material index from the top of the table (as
`vk_rtx_build_frame_materials` does); the `material_id` of its primitives is patched in the world
vertex buffer (needs a table face → primitive ranges, recorded in `vk_rtx_collect_surfaces`,
`vk_rtx_bsp.cpp:2379`, and the cluster split); no BLAS rebuild (the material id is not in the BLAS).
Keyed in the file like emissive surfaces (`shader`, `face` rank, `check` centre). Models stay
per-shader. Risks: index space (4095 materials shared with frame materials), dynamic-material and
deform buffers rebuilt per frame (`vk_rtx_deform_world_geometry`) overwriting the patch.

## 6. Assumptions (resolved by the orchestrator, 2026-11-30) and limits to tell the user

1. Map layer + global layer, both keyed by shader name: accepted.
2. Glass/water on an opaque surface keeps its shadows (4.3): accepted as a v1 limit.
3. Ctrl+T: verified free (4.7).
4. Two-sided is not offered (4.4).
5. Q2RTX details in 3.2 are from memory (no code depends on them).
6. Limits to report: pick gives the first blended layer (4.6); unsaved edits lost at map load /
   vid_restart (4.9); a global `emission` value is not applied on a map where the shader casts light (4.2).

## 7. Phase list and models

| Phase | Content | Model | Depends on |
|---|---|---|---|
| 1 | store, rows, GPU buffer + binding, pick index, `pt_mat_*` | opus | - |
| 2 | GLSL reads overrides (+ bounce paths), kind, highlight, tint on light polys, blob splice | opus | 1 |
| 3 | `.mat` files (map + global), save/reload commands | sonnet | 1 |
| 4 | API v8, cgame surface mode, undo, Ctrl+T, `ledit_mat_*` | opus | 1, 3 (2 for visible result) |
| 5 | pipette, menu page, help | sonnet | 4 |

Each phase builds on its own (Debug + Release) and is committed after its review.
