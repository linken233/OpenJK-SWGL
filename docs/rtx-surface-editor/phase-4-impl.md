# Phase 4 implementation report: API v8 and cgame surface mode

Implementer: opus, 2026-12-01. Not committed. Game not launched.

## Files changed

New:
- `code/cgame/cg_lightedit_material.cpp` - surface mode: state, pick, tools 1/5/8, wheel steps, numeric entry, panel,
  highlight push, `ledit_surface` and `ledit_mat_*` commands.

Modified:
- `code/rd-common/rtx_light_edit_api.h` - version 8; material types moved here from `rtx_material_edit.h`
  (layers, `RTX_MATK_*`, `RTX_MAT_F_*`, limits, `rtxMaterialOverride_t`) + new `RTX_MATK_OTHER`, `RTX_MAT_NAME_LEN`,
  `rtxMaterialDesc_t`; 7 members appended after `GetEmissiveSurface` under "Version 8."; Save/Reload comment.
- `code/rd-vulkan/rtx/rtx_material_edit.h` - includes the API header instead of its own copies; declares
  `RTX_MaterialEdit_Describe / PickName / SetHighlight`.
- `code/rd-vulkan/rtx/rtx_material_edit.cpp` - highlight set (lower-case names, own generation, part of the row
  rebuild key, cleared in `ResetAll`, bumps `RTX_LightEdit_BumpGeneration`); highlight bit OR-ed into the shader rows
  (frame materials copy it from the parent); `PickName`; `Describe` (base info + both layers + effective).
- `code/rd-vulkan/rtx/rtx_light_edit.cpp` - `LE_*` + `LS_*` (R_SyncRenderThread) wrappers, table entries in struct
  order; `LE_Save` also writes the material layers that changed; `LE_Reload` also reloads both `.mat` files.
- `code/cgame/cg_lightedit_local.h` - `LEDU_MATERIAL` (appended after `LEDU_SKY`), `LE_UndoPushMaterial`,
  `LE_HSVToColor`, `ledMatProp_t`, surface-mode functions.
- `code/cgame/cg_lightedit_undo.cpp` - material sub-entry (name + layer + before/after override), merge keyed by
  name + layer, apply through `SetMaterial`, group text.
- `code/cgame/cg_lightedit.cpp` - mode leave/init hooks, frame dispatch (early branch), Del / Ctrl+D branches,
  commands, invnext/invprev routing, help/panel/bottom-line branches, 2D drawing skips the light overlay in surface mode,
  highlight re-push after reload.
- `code/cgame/cg_lightedit_keys.cpp` - Ctrl+T; numeric entry on a material property.
- `code/cgame/cg_lightedit_props.cpp` - `LE_HSVToColor` no longer static (one word).
- `code/cgame/cg_lightedit_label.cpp` - `ledit_writebinds` text: Ctrl+T comment lines.
- `code/game/CMakeLists.txt` - new cgame file.

## UX

- **Surface mode**: Ctrl+T (both `A_CAP_T`/`A_LOW_T`, repeats ignored) or `ledit_surface [0|1]`, only while
  `lightedit` is active. Refused with a message when `IsAvailable()` is false. Light icons, labels, wires, sun marker are
  hidden; the help block shows the surface texts; the bottom line ends with "SURFACES, edits go to <layer>".
- **Aim**: `PickMaterial` each frame (centre-pixel readback, a few frames old); the panel shows "aim: <name>" live.
- **Tool 1**: fire = select the aimed material (replace; nothing aimed = clear); alt = add/remove the aimed one.
- **Tool 5**: wheel = step the active property on the targets (aimed material when not selected, else the selection);
  walk = fine; `]`/`[` cycle the property; alt = property back to "keep" in the write layer; Enter = numeric entry.
  Properties: kind (keep→regular→mirror→glass→water), roughness/metalness ±0.05 (fine 0.01), specular/bump/albedo
  ±0.1 (0.01), emission x1.1 (x1.01), tint hue ±10° (1°), tint saturation ±0.05 (0.01), scope (wheel up = global,
  down = map; editor state, no undo). The first step starts from the write layer, else the effective value, else the
  tracer value (roughness 1 / metalness 0 without a physical map; 0.5 / 0 with one).
- **Tool 8**: fire = remove the write-layer override of the targets (one undo group). Del does the same in surface mode.
- **Other tools**: message "tool N is not in surface mode".
- Ctrl+D clears the material selection; Ctrl+Z/Y undo/redo; Ctrl+S = `ledit_save` (also writes changed `.mat` layers).
- **Panel**: aim line, selection count, primary name, normal/physical map, "not in this map"/"not built", one line per
  property ("roughness: keep (1)" / "roughness: 0.25 map (was 1)"), emission of a light-casting shader as
  "x<factor> (light factor, emissive N)", scope line with "M map unsaved" / "M global unsaved". Active property yellow
  (tool 5), set properties orange.
- **Highlight**: the selection pulses (primary rays) while surface mode is on; removed on mode exit, editor exit, map
  load; re-pushed after `ledit_reload` / `lightedit 0 discard`.
- **Mirror**: choosing mirror sets roughness 0 in the same entry (same undo sub) when no layer has a roughness; with a
  roughness >= 0.02 a message says the tracer will not make a mirror.
- **Emission routing (4.2)**: a shader in the emissive list edits its emissive factor (`SetEmissiveScale`,
  `LEDU_EMISSIVE`, stays in `.lgt`) from the wheel, the entry, `ledit_mat_set emission` and "keep" (= factor 1).
- **Commands** (cgame, undoable, need `lightedit` active): `ledit_surface [0|1]`, `ledit_mat_list [filter]`,
  `ledit_mat_select <name|aim|none> [add]`, `ledit_mat_set <kind k|roughness v|metalness v|specular v|bump v|albedo v|
  emission v|tint r g b> ` (value `keep` clears) on the selection, `ledit_mat_reset <name|aim|all>` (write layer),
  `ledit_mat_scope <map|global>` (sets the write layer and moves the selected entries of the other layer into it,
  its fields winning, one undo group).

## API changes (version 7 -> 8)

Appended after `GetEmissiveSurface`, same order in `g_apiSync`:
`GetMaterial( shaderHint, name, rtxMaterialDesc_t* )`, `SetMaterial( name, layer, ov )`, `ResetMaterial( name, layer )`,
`PickMaterial( int *shader, char *name, int nameSize )`, `SetMaterialHighlight( const char * const *names, int count )`,
`CountMaterialOverrides( layer )`, `GetMaterialOverride( layer, i, name, nameSize, ov )`.
Every `LS_*` calls `R_SyncRenderThread()`; every `LE_*` fails cleanly (qfalse / 0 / -1 + LastError) when
`RTX_LightEdit_IsReady()` is false, except that SetMaterialHighlight with count 0 always clears (see focus points).
Consumers: cgame (`LE_GetAPI` version check), ui (`ui_lightedit.cpp` version check, recompiled, no code change).
rd-vanilla / rd-rend2 return NULL from `GetExtension` and do not include the header: unchanged. `DR_GetExtension`
(g_FastRendererSwitch) gives the Vulkan table; with the raster renderer drawing, `IsAvailable` / `IsReady` are false and
surface mode is refused or left. **All three binaries (renderer DLL, game DLL, exe) must be rebuilt together**: an old
one disables the editor through the version check.

## Deviations

1. `GetMaterial` takes a `shaderHint` (the picked index) so the base info comes from the shader that the tracer hit;
   without it the renderer uses `R_FindShaderByName` (hash, no linear scan), which gives the first shader of the name.
2. No separate `rtxMaterialDesc_t` "base kind" for every baked kind: `baseKind` is REGULAR/MIRROR/GLASS/WATER from
   `mat->flags`, or `RTX_MATK_OTHER` for sky (`shader->isSky`) and other kinds; kind edits are refused there.
3. `layerChanged[]` (unsaved flag per layer) is in `rtxMaterialDesc_t`, not in `rtxLightStats_t`; `unsavedChanges` and
   the "lightedit 0" warning still count lights only.
4. Numeric entry: the hook is in `cg_lightedit_keys.cpp` (where the entry lives), not `cg_lightedit_props.cpp`
   (props only exports `LE_HSVToColor`). Kind is typed 0-4, scope 0/1, tint hue "hue [sat]".
5. Tool 5 fire does nothing in surface mode (copy/paste is the phase-5 pipette); alt resets the active property
   (analogue of light mode). Tool 8 alt does nothing.
6. Surface-mode help texts for tools 1/5/8 are in phase 4 (the light texts would be wrong); the full help and the
   light-mode hint for Ctrl+T stay for phase 5.
7. `SetMaterialHighlight` change bumps `RTX_LightEdit_BumpGeneration` (accumulation restarts, the pulse shows at once).
8. Undo of a material group does not change the material selection.

## Build results

`cmake -S . -B build` (new cgame file), then:

| Target | Debug | Release |
|---|---|---|
| `rdsp-vulkan_x86_64` | OK | OK |
| `swglgamex86_64` | OK | OK |
| `SWGL_SP.x86_64` (ui recompiled for v8) | OK | OK |

No warning in any touched or new file (forced recompiles of `rtx_material_edit.cpp`, `rtx_light_edit.cpp`,
`cg_lightedit_material.cpp`). Every touched file CR = LF; `git diff --stat`: 11 files, +531 -77, no CRLF rewrite.
rd-vanilla / rd-rend2 / codemp not touched (no include of the API header).

## Reviewer focus points

- `g_apiSync` order = struct order (7 appended entries); `RTX_LIGHTEDIT_API_VERSION` 8; types moved to the API header
  are byte-identical to the phase 1 definitions (renderer row packing unchanged).
- Light-mode behaviour: every light-path change is an early `LE_MatMode()` branch (frame, Del, Ctrl+D, help, panel,
  Draw2D, invnext/invprev, Enter). Draw2D keeps the original order of the glyph-budget reset in light mode.
- Undo: every edit path opens one group (wheel merge by `LE_MatHash` over prop + layer + names; reset; entry;
  `ledit_mat_set`; `ledit_mat_reset`; `ledit_mat_scope` = 2 subs per name). Sub-entry keyed by name + layer; merge
  `LE_SameTarget`; `LE_MatWrite` pushes nothing when the renderer stored no change (clamp).
- Highlight lifecycle: mode off (`LE_MatSetMode`), editor leave (`LE_MatLeave` in `LE_LeaveSide`), map load
  (`ResetAll` + `LE_MatInit`), reload (`LE_MatHighlightDirty`). Clearing is allowed when RTX is not ready so a raster
  switch cannot leave a stale pulse.
- `UpdateRows`: with no entries and no highlight the rows stay all zero (default path unchanged); a highlight-only row
  has only bit 10.
- `Describe`: `R_FindShaderByName` returns `tr.defaultShader` for an unknown name; checked by name compare.
- `LE_Reload` reloads the `.mat` files before the `.lgt`; `pt_mat_reload` (renderer command) does not clear the cgame
  undo stack (entries hold absolute values, so an undo after it still sets valid values).
- Known limits for the user: pick = first blended layer; glass/water keep shadows; emission of a light-casting shader
  is its `.lgt` factor; unsaved material edits are lost at map load / vid_restart and not counted in the "unsaved
  changes" warning of `lightedit 0`.
