# UX batch B review (points 7 presets and 9 A/B compare)

Reviewer: opus, 2026-12-01. Diff on 3f92cb764 (uncommitted batch B). Game not launched.

## Verdict: VALIDATED

1. **API v11.** `RTX_LIGHTEDIT_API_VERSION` 11; `CountMaterialPresets`, `GetMaterialPreset`, `SetMaterialBypass` appended at
   the end of `rtxLightEditAPI_t`; `g_apiSync` appends `LS_*` in the same order, each with `R_SyncRenderThread`. cgame
   (`cg_lightedit.cpp:119`) and ui (`ui_lightedit.cpp:348`) refuse any other version. All callers also check the member
   pointer.
2. **Preset parsing.** `LoadPresets` uses the same `ParseText` (1 MB cap, block/key/value caps, matched parse session) and
   the split-out `ReadKeys` (full-token `strtod`, `isfinite`, |v| <= 1e30) as the layer files, then `Sanitize` (clamp,
   bad kind or non-finite refused). Name: 1-31 of `A-Z a-z 0-9 _ - .`, so it is a safe command argument; at most 64;
   duplicate = last wins. A file with no usable block falls back to the built-ins. The layer parse is unchanged
   (`ApplyBlock` calls `ReadKeys` with the shader key).
3. **Built-in values.** mirror = kind mirror + roughness 0, under `MAX_MIRROR_ROUGHNESS` 0.02 (`constants.h`), so
   `is_mirror` holds and Toksvig is skipped (`path_tracer_rgen.h:1866-1872`). clear_glass / water set only the kind
   (transparent path, no roughness need). Metals metalness 1 with roughness 0.08 / 0.35; matte 1 / 0 / spec 0.5;
   plastic 0.15 / 0 / spec 1. All in the `Sanitize` ranges. "emissive" x4 acts only on a shader that emits (documented).
4. **Apply.** `LE_MatApplyPreset` = one `LE_UndoBegin/End` group around `LE_MatPasteFields` (write layer only, other fields
   stay, kind skipped on sky/other, bump needs a normal map). `ledit_mat_preset <name>` refuses with no selection.
5. **Presets file never written.** `MFILE_PRESETS_PATH` is only read; `RTX_MaterialFile_Save` writes `LayerPath` files only.
6. **Tool 6 wheel.** Filters then presets, wraps; index re-checked after a reload; fire (successful copy) returns to the
   clipboard. Help name, Alt line, wheel line and panel line all show "preset <name>" or "clipboard, filter <f>".
7. **Menu.** Feeder 0x24 = 36 matches the item. A row click only sets `ui_ledit_mat_preset`; "Apply preset" goes through
   the `LE_MatNeedSelection` guard first, then `LE_QuoteName`. The preset cache follows `Generation()` (reload bumps it).
8. **Ctrl+B.** No other Ctrl+B in cgame, ui, client or the tracked cfg files. Light mode returns qfalse (binds unchanged).
   A user-bound `CTRL+B` combo wins over the editor, as for the other Ctrl shortcuts (existing design).
9. **A/B bypass stuck (required check): handled.** The release path is reached in every listed case:
   - Key catcher change: `Key_SetCatcher` calls `Key_ClearStates()` *before* it stores the new catcher
     (`cl_keys.cpp:1564-1568`). The synthetic B release goes through `CL_KeyUpEvent` -> `CL_CgameKeyEvent` while the
     catcher is still 0, so `CG_LightEdit_KeyEvent` ends the compare. This covers console, Escape menu and Ctrl+M menu.
     Window focus loss: SDL2 sends key-up events on focus loss.
   - Surface mode left (`LE_MatSetMode`), editor left (`LE_MatLeave` from `LE_LeaveSide`), `lightedit 0 discard` and
     `ledit_reload` (`LE_MatHighlightDirty`) end it.
   - Map load and vid_restart: cgame restarts (`LE_MatInit` clears the state) and the world load runs
     `R_PreparePT` -> `RTX_MaterialEdit_ResetAll` (`vk_rtx_bsp.cpp:3323`), which clears `g_bypass`.
   - No save leak: the bypass only skips rows in `RTX_MaterialEdit_UpdateRows`; layers, kept data, undo and unsaved
     counts are not touched, and `ledit_save` writes the layers.
   - If `s_api` is gone during a release, `s_matCmpPushed` keeps the old list and the next `LE_MatCompareUpdate` sends
     the empty set (self-heals).
10. **Renderer set.** `g_bypass` is a string set keyed like the highlight; no index into it. The row loop is the existing
    bounded loop over the materials. Cleared by `ResetAll`.
11. **CRLF, comments, builds.** CR = LF in all 17 touched files. Comments short, present tense. Debug and Release of
    `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: OK.

## Notes (not blocking)

1. The "Limit" paragraph of `ux-batch-b-impl.md` (release lost in console/menu) is wrong: see item 9. The only remaining
   lost-release case is a release while an in-game cinematic runs or the client is not `CA_ACTIVE`
   (`CL_CgameKeyEvent` early return); the yellow panel line shows it, and the next Ctrl+B, mode change or map load ends it.
2. After a reload that changes the preset list but not its length, tool 6 keeps the index and so shows a different
   preset; the help name shows which one.
3. A preset block with both `preset` and `shader` prints "key shader ignored" (harmless).
