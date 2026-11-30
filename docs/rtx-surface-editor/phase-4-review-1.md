# Phase 4 review 1: API v8 and cgame surface mode

Reviewer: opus, 2026-12-01. Game not launched. Method: read CONTEXT.md, PLAN.md (phase 4, 4.9), PLAN_REVIEW.md,
phase-4-impl.md; read the full uncommitted diff and the new `cg_lightedit_material.cpp`; checked the claims against
the code; rebuilt Debug and Release.

Verdict: **VALIDATED**. 0 required changes, 6 nits.

## Checks

| Check | Result |
|---|---|
| API version | `RTX_LIGHTEDIT_API_VERSION` 8; 7 members appended after `GetEmissiveSurface` under "Version 8." |
| `g_apiSync` order | `LS_GetMaterial, LS_SetMaterial, LS_ResetMaterial, LS_PickMaterial, LS_SetMaterialHighlight, LS_CountMaterialOverrides, LS_GetMaterialOverride` = struct order |
| Struct identical on every side | one header (`rd-common/rtx_light_edit_api.h`) for renderer, cgame (`cg_lightedit_local.h`) and ui (`ui_lightedit.cpp`); `rtxMaterialOverride_t`, layers, kinds, field bits and limits moved byte-identical from `rtx_material_edit.h`; no padding (ints + floats), so the `memcmp` compares are valid |
| Version check | cgame `cg_lightedit.cpp:119` and ui `ui_lightedit.cpp:225` refuse a table with another version (existing behaviour) |
| Thread safety | every `LS_*` calls `R_SyncRenderThread()` first, as the v7 entries; cgame calls come from the main thread only; `g_highlight` is read by `UpdateRows` on the render thread only after the sync. No new lock, so no deadlock path with RTX off, during map load or vid_restart |
| Not-ready behaviour | `LE_NotReady()` on Get/Set/Reset/Pick/GetOverride, Count gives 0; highlight clear (count 0) passes through without RTX, which only touches CPU sets and the generation counter (safe with `g_world` NULL) |
| rd-vanilla / rend2 | not touched, do not include the header, `GetExtension` stays NULL |
| g_FastRendererSwitch | `CG_LightEdit_Frame` leaves the editor when `IsAvailable()` is false; `LE_LeaveSide` -> `LE_MatLeave` clears the highlight; `LE_MatSetMode(1)` and every `ledit_mat_*` refuse without `IsAvailable()` |
| Ctrl+T | no other user of `A_CAP_T`/`A_LOW_T` in `code/` (only the key table of `cl_keys.cpp`); `LE_ShortcutKey` handles both cases and ignores repeats |
| Light mode unchanged | every light path change is an early `LE_MatMode()` branch: frame (after `GetStats`, before `LE_Snapshot`), use key, Del, Ctrl+D, invnext/invprev, help, panel, bottom line, Draw2D (light order kept in the else branch), numeric entry open/apply |
| Undo | `LEDU_MATERIAL` appended after `LEDU_SKY` (so `>= LEDU_EMISSIVE` "not lights" tests stay right); sub keyed by name + layer (`LE_SameTarget`); depth bounded by `LEDIT_UNDO_DEPTH` 256; each edit path opens one group (wheel merge, alt reset, entry, set, reset, scope = 2 subs per name); no entry when the renderer stored no change; cleared on map load and reload |
| Numeric entry / command values | prop values clamped to their limits, kind rounded and clamped 0..4, hue wrapped, saturation clamped, scope 0/1; non-finite override values refused by `Sanitize`; names >= 64 refused before the call |
| String buffers | panel lines `[96]`, help buffers, list line `[256]` all through `Com_sprintf` / `Q_strncpyz` / `Q_strcat` |
| Save / reload | `LE_Save` writes `.lgt` as before, then only changed `.mat` layers (`SaveLayer` returns early when unchanged); `LE_Reload` re-reads both `.mat` files (`ResetAll` also clears the highlight; cgame re-pushes via `LE_MatHighlightDirty`) then the `.lgt` as before |
| Highlight lifecycle | mode off, editor leave, map load (`ResetAll` + `LE_MatInit`), reload: all handled; default rows stay all zero with no entry and no highlight |
| CRLF | every touched file and the new file: CR count = LF count; `git diff --stat` 11 code files, no rewrite |
| Comments | ASD-STE100 style, one or two lines |
| Build | `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: Debug OK, Release OK; no warning in a touched file (warnings only in `vk_rtx_physical_sky.cpp`, `tr_init.cpp`, pre-existing) |

## Required changes

None.

## Nits

1. `cg_lightedit_material.cpp:340` / `:449` (and `rtx_light_emissive.cpp:457`): "nan" typed in the entry or in
   `ledit_mat_set emission nan` on a light-casting shader reaches `SetEmissiveScale`; `strtod`/`atof` accept it and
   `Com_Clamp` passes NaN. Pre-existing in `ledit_emissive` (cgame `atof` + same setter); the clean fix is a finite
   check in `RTX_LightEmissive_Set`. Material overrides are safe (`Sanitize`).
2. `cg_lightedit_keys.cpp:46`: a numeric entry opened in light mode stays open after Ctrl+T; Enter in surface mode
   then applies the light property to the light selection. Close the entry on any mode change.
3. `cg_lightedit_undo.cpp:179`: empty line left at the start of `LE_UndoPushSub` after the two locals were removed.
4. `rtx_light_edit.cpp:1830`: on the not-ready path `LE_GetMaterial` leaves `shader` and `emissiveIndex` at 0 (memset),
   not -1 as `Describe` does. Callers check the return value, so no effect today.
5. Surface mode adds 2-3 synced calls per frame (`PickMaterial`, `GetMaterial` for the panel, `GetEmissiveShader` for a
   light-casting shader). Same pattern as light mode; acceptable.
6. Known limits are correctly listed in phase-4-impl.md (pick = first blended layer, glass/water keep shadows, emission
   of a light-casting shader is its `.lgt` factor, unsaved material edits not in the `lightedit 0` warning). The final
   report to the user should repeat that all three binaries must be rebuilt together.
