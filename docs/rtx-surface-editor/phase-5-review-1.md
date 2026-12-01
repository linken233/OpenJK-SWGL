# Phase 5 review 1: pipette, Materials menu page, help, NaN nits

Reviewer: opus, 2026-12-01. Game not launched. Method: read CONTEXT.md, PLAN.md (phase 5), phase-4-review-1.md,
phase-5-impl.md; read the full uncommitted diff (docs/perf-2026-11-23/ ignored); checked the claims against the code;
rebuilt Debug and Release.

Verdict: **VALIDATED**. 0 required changes, 5 nits.

## Checks

| Check | Result |
|---|---|
| Paste = one undo group | `LE_MatPaste` (`cg_lightedit_material.cpp:637`) opens `LE_UndoBegin("paste material")` once, loops the targets, `LE_UndoEnd`. Material subs (`LE_UndoPushMaterial`) and emissive-factor subs (`LE_UndoPushScale`) both go through `LE_UndoPushSub` into the open group. `LE_UndoEnd` pushes nothing when no sub was added; `LE_MatWrite` adds no sub when the entry does not change |
| Paste fields | only `clip.fields & filter`; other target fields stay (writes on `d.layer[s_matLayer]`); kind skipped on `RTX_MATK_OTHER`, bump skipped without normal map; kind bit only from `LE_MatSetKind` (mirror rule kept); emission of a light-casting target goes to `LE_MatWriteEmissive`, not to the override |
| Copy | effective override + emissive factor of a light-casting shader, cleaned with `LE_MatClean`; name copied with `Q_strncpyz` into `RTX_MAT_NAME_LEN` |
| Filter cycling | `LE_MatFilterStep` wraps for negative and large wheel values; `LE_MatFilterSet` case-insensitive, unknown name gives usage; filters reset on map load via `LE_PipetteInit` |
| Light-mode pipette | unchanged: light clipboard/filter code untouched; `LE_MatToolPipette` only reached from `LE_MatFrame` (surface mode); `LE_PipetteInit` only adds the material reset |
| Ctrl+T closes the entry | `LE_ShortcutKey` calls `LE_EntryClose` before the mode switch; `LE_KeysUpdate` also closes a light entry in surface mode and a material entry in light mode (covers `ledit_surface` and the menu button) |
| NaN / inf | numeric entry (`LE_EntryParse`, after the float cast, so a double overflow to inf is refused too), `LE_MatEntryApply`, `LE_MatApply`, `LE_MatWriteEmissive`, `ledit_mat_set`, `ledit_emissive`, `LE_EmiSetScale`; ui `LE_ParseNumber` (all pages) and the tint script; renderer `RTX_LightEmissive_Set` refuses a non-finite scale before `Com_Clamp` |
| Menu raw string | `s_menuTextMaterials` 12954 bytes (under the MSVC 16380 limit), braces 71/71, quotes even; every `visible 1` is tagged by `LE_TagPage("materials")`; page entry added to `f_page`; every `uiScript` is `ledit_mat_*` and `LE_RunMatScript` sends only `ledit_surface` / `ledit_mat_*` commands |
| Command injection | names quoted by `LE_QuoteName`, which refuses `" ; \ CR LF` and too long names; filter cvar only alphabetic; numbers sent with `%g`; `LE_Exec` buffer 256 with `Q_vsnprintf` |
| Kind table | `s_matKinds` index = `RTX_MATK_*` (KEEP 0 .. WATER 4, COUNT 5); `LE_LoadMatFields` bounds the index |
| Feeder | `FEEDER_LIGHTEDIT_MAT 0x23` unique in `menudef.h`; listbox `feeder 35`; `ui_main.cpp` dispatches it in item text (1467), count (3317), selection (3610), next to `FEEDER_LIGHTEDIT_EMI` |
| User `ui/lightedit.menu` | `LE_LoadMenu` uses the file instead of the built-in text, so that menu has no Materials page; documented in phase-5-impl.md with the steps; no such file in the repo |
| String buffers | panel line bounded by `LEDIT_MAT_PANEL_LINES` 20 (max 5 + LEMP_NUM); feeder buffers `RTX_MAT_NAME_LEN + 8`, letters column 9 bytes; help buffers via `Com_sprintf`; `LE_MatFieldsText` via `Q_strcat` into 96 bytes (max 59) |
| Rows cache | rebuilt on generation, both override counts and the search text; invalidated when the menu opens |
| CRLF | CR count = LF count in all 11 touched code files |
| Comments | ASD-STE100 style, one or two lines |
| Build | `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: Debug OK, Release OK |

## Required changes

None.

## Nits

1. `cg_lightedit_local.h:315`: the line break between `LE_MatDrawPanel` and `LE_MatDeselect` is lost; two declarations on
   one line. Cosmetic, compiles.
2. `cg_lightedit_material.cpp:660`: `done` counts a target where nothing changed (`LE_MatWrite` returns qtrue for an
   equal entry), so "pasted ... on N" can count no-op targets.
3. `cg_lightedit_material.cpp:573`: a light-casting shader always copies its emissive factor, also the default 1.0, so
   "has no override to copy" never shows for it, and a paste with filter `all`/`emission` writes an emission 1 override
   on a normal target. Harmless (neutral value), but it adds an entry.
4. `cg_lightedit.cpp:1402-1494` (`ledit_set` origin/color/intensity/radius/dir/cone) and `cg_lightedit_sky.cpp:167` still
   use `atof` without a finite check. Pre-existing light/sky paths, outside the phase-4 nit; the numeric entry and the
   ui pages are covered.
5. The Kind field with "Keep" and the Set button sends `ledit_mat_set kind keep`, which is the same as the Keep button.
   Consistent, no action needed.

All three binaries must be rebuilt together (the renderer file changed for the finite guard).
