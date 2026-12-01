# RTX surface editor: UX review

Reviewer: opus, 2026-12-01. Branch `feature/rtx-surface-editor` at 3c8d1a22e. Code read and screenshots only; no code
change, game not launched. Point of view: a level designer who knows the light editor and now edits materials.

## Summary

The surface mode is a good fit: the same tools, numbers, wheel, Enter entry, undo and pipette as light mode, and the
panel states clearly "keep (tracer value)" against "value layer (was ...)". The core loop (aim, wheel, look) works with
few steps, and the refusals (no emission, no normal map, sky) have clear messages after the fix pass.

The weak points are feedback and the two-layer model:
- the selection pulse covers the surface in flat blue, so you cannot see the edit on what you selected;
- the mode and scope indicator is at the end of the bottom line and falls off the screen in every screenshot;
- the scope has two behaviours (tool 5 wheel only switches; the command and menu buttons also move entries), and the
  panel does not show a global value that a map value hides;
- unsaved material edits are lost at map load without a warning, and the "*" unsaved mark counts lights only;
- the menu shows the values of a list row, but Set writes to the cgame selection, which can be another material or empty.

Missing features with the best value for their cost: presets (polished metal, glass, water...), select by name
pattern, a "show original" A/B toggle, tool 1 wheel to cycle blended layers under the crosshair, and a count of the
surfaces that share the shader.

## Findings

Severity: high = causes wrong edits or lost work, or blocks a common task; medium = slows the user or misleads;
low = polish. Cost: S = under half a day, M = 1 to 2 days, L = more.

### Feedback

**F1. The selection pulse hides the material under edit.** High, S.
Evidence: `shots/t3_01_pulse.jpg`, `fixes/fb1_01_no_emission.jpg` (floor flat blue);
`code/rd-vulkan/shaders/glsl/rtx/material_override.h:101-110` adds `0.1 0.35 0.6 * pulse` to the primary emission; the
test report says "Before each effect screenshot the selection was cleared, so the pulse does not hide the effect".
Problem: the normal workflow is select, then tune. While selected, the surface is saturated blue at the pulse peak, so
roughness, metal, mirror and glass edits cannot be judged. The user must deselect to look and reselect to edit again.
Recommendation: (a) much lower amplitude and a short pulse (for example 150 ms flash once per 2 s), or an edge/fresnel
tint instead of a flat add; (b) suspend the highlight while the wheel or Enter changes a value, and for 2 s after;
(c) a toggle key (for example H, or `ledit_mat_highlight 0|1`) as in Radiant's "hide selection" habit.
Do (b) and (c) first; they need no shader change.

**F2. The mode and scope indicator is not visible.** High, S.
Evidence: `cg_lightedit.cpp:2677-2701` appends " | SURFACES, edits go to <layer>" at the end of a line that is already
wider than 640; every screenshot cuts it at "grid 16 snap o" (`shots/t3_01_pulse.jpg`, `t4_02_paste.jpg`,
`fixes/fb1_01_no_emission.jpg`).
Problem: the write layer (map or global) is the most important state of a material edit; the user sees it only in the
panel's last line, and only when a material is shown.
Recommendation: in surface mode put "SURFACES -> MAP" (or "-> GLOBAL", with GLOBAL in orange) at the start of the
bottom line, and drop the light counters that do not apply (entity, lgt, added, slots, grid, snap). Also add the scope
to the help title: "SURFACE EDIT [map]  tool 5 ...".

**F3. Unsaved material edits: no global mark, lost at map load.** High, S/M.
Evidence: bottom line "*" uses `s_stats.unsavedChanges` (lights only, `cg_lightedit.cpp:2680`); the `lightedit 0`
warning counts lights only (`cg_lightedit.cpp:1151-1153`); `LE_MatInit` (`cg_lightedit_material.cpp:44-56`) and the
renderer `ResetAll` drop the layers at map load; phase-4-impl "Known limits".
Problem: an hour of material tuning disappears on `map`/`devmap`/`vid_restart` with no prompt. The only unsaved hint is
"M map unsaved" at the end of the panel's scope line, which is visible only while a material is shown.
Recommendation: (1) S: add the material `layerChanged[]` to the "*" of the bottom line and to the `lightedit 0`
warning; show "map*" / "global*" next to the scope indicator of F2. (2) M: at map load with a changed layer, write an
autosave `maps/<map>.mat.autosave` (and the global one) and print where it is, as the `.bak` mechanism already writes
files. A real "save before leaving?" prompt is not possible from the cgame at map load; an autosave is.

**F4. Panel does not show a global value that a map value hides.** Medium, S.
Evidence: `LE_MatPropText` (`cg_lightedit_material.cpp:1085-1174`): `from` is "map" when the map layer has the field,
else "global"; the global value is never shown when both are set.
Problem: the user sets roughness 0.2 globally, later 0.6 in the map; the panel says "0.6 map (was 1)". "was" is the
tracer value, not the global value that applies on other maps. After `ledit_mat_reset` of the map entry the value jumps
to 0.2, which surprises.
Recommendation: when both layers set a field, show "0.6 map (global 0.2, tracer 1)"; when the write layer is global
and the map layer overrides it, show the line in grey with "hidden by map" so the user knows a global edit has no
visible effect on this map.

**F5. Wheel edit on a global-only value writes a copy into the map layer.** Medium, S.
Evidence: `LE_MatStart` (`cg_lightedit_material.cpp:211-225`) starts from the effective value, then `LE_MatStep`
writes into `s_matLayer`.
Problem: correct behaviour, but silent: one notch on a material that has only a global override creates a map entry
with all the copied start values of that field. That is how Unreal material instances behave too, but Unreal shows a
per-parameter override check box. Here nothing tells the user that the map now "pins" the value.
Recommendation: message once per material and layer: "roughness now set in the map layer (global value 0.2 hidden on
this map)". Combine with F4.

**F6. Active property and step size are not shown in surface mode.** Low, S.
Evidence: light help shows the step ("+-0.05, walk 0.01", `cg_lightedit_props.cpp:672-699`) and draws a gauge
(`LE_PropsDrawGauge`); surface help shows only the property name (`LE_MatHelp`, `cg_lightedit_material.cpp:944`), no gauge.
Recommendation: copy the light texts: "roughness +-0.05, walk 0.01 (0..1)", "emission x1.1, walk x1.01 (0..100)",
"kind: keep > regular > mirror > glass > water"; draw the same gauge for 0..1 values.

**F7. The panel follows the crosshair when nothing is selected.** Low, S.
Evidence: `LE_MatDrawPanel` shows `s_matAim` when the selection is empty (`cg_lightedit_material.cpp:1183`);
`shots/t4_01_emission.jpg` shows the wall while the edited strip was u_light04.
Problem: after a direct edit (aim + wheel, no selection), looking away hides the values just changed. This is the same
rule as light mode, so it is consistent, but materials are larger and the aim moves more often.
Recommendation: keep the last edited material in the panel for 2-3 s after a wheel step, or show "last edit: <name>
roughness 0.25" in the message line (already partly there).

### Consistency with light mode

**C1. Scope has two different behaviours.** High, S.
Evidence: tool 5 wheel on "scope" only switches `s_matLayer` (`cg_lightedit_material.cpp:846-851`), Enter on scope too
(`1052-1057`); `ledit_mat_scope` and the menu buttons "Edits to map / global" also MOVE the selected materials' entries
from the other layer (`1558-1606`, `ui_lightedit.cpp:1577-1581`). The test report lists this as a pitfall.
Problem: the same word does two things. A user who clicks "Edits to global" with a selection to "look at global
values" moves the map entries into the global file, so they now change every map. That is undoable, but not visible
(F2, F4).
Recommendation: make "scope" only switch the write layer everywhere. Make the move a separate, explicit action:
`ledit_mat_move <map|global>` and menu buttons "Move to map / Move to global" with the count in the label ("Move 3 to
global"). Remove "scope" from the tool 5 property cycle (it is editor state, not a property; see C3).

**C2. Tool 5 fire does nothing in surface mode.** Medium, S.
Evidence: `LE_MatHelp` "Fire: none" (`cg_lightedit_material.cpp:942`); light mode fire = "copy the <prop> of the aimed
light to the selection" (`cg_lightedit_props.cpp:694`, `LE_PropsCopyToSelection`).
Problem: the light user expects the same "match this one property" gesture. It is the fastest way to give 10 surfaces
the roughness of one reference surface without the pipette filter dance.
Recommendation: fire = copy the active property of the aimed material to the selection (one undo group), same help
text as light mode.

**C3. "scope" is in the property cycle.** Low, S.
Evidence: `s_matPropNames` (`cg_lightedit_material.cpp:32-34`), `LEMP_SCOPE`.
Problem: `]`/`[` passes through an item that is not a material property and has no undo; wheel up = global, down = map
is arbitrary. Light mode has no editor state in its cycle.
Recommendation: a key for the scope (for example Ctrl+G toggles map/global, free in `LE_ShortcutKey`), shown in the
help; remove it from the cycle.

**C4. Tool 1 wheel is unused; light mode cycles candidates.** Medium, M.
Evidence: surface `Wheel: none` (`LE_MatHelp`, 936); light tool 1 "cycle among the lights under the crosshair"
(`cg_lightedit.cpp:2284`); phase-4 known limit "pick = first blended layer".
Problem: a decal, a glass pane or a blended overlay hides the material behind it; the user cannot reach the wall under
a glass or the floor under a decal.
Recommendation: wheel in tool 1 steps the pick depth (the renderer pick returns the n-th hit along the centre ray). The
panel shows "aim (2/3): <name>". If the renderer change is too large, add `ledit_mat_select aim 2`.

**C5. Tint: HSV in game, RGB in menu and command.** Low, S.
Evidence: wheel tint hue/saturation (`cg_lightedit_material.cpp:423-446`), Enter "hue [sat]"; `ledit_mat_set tint r g b`
(`1470-1493`); menu "Tint r g b (0-1)" (`ui_lightedit.cpp:245`); light mode has hue/sat/temperature K.
Recommendation: accept both in the command and menu (`tint hsv 30 0.6`, `tint k 3200`) and add a "tint temp" property
(K) as light mode has; panel shows hue/sat and the RGB.

**C6. Del in surface mode removes the whole entry; light mode alt in tool 5 resets one property.** Low, S.
Evidence: `LE_MatResetTargets` / `LE_MatResetList` (`cg_lightedit_material.cpp:532-554, 798-809`); help "Del reset".
Problem: "Del reset" removes every field of the write layer entry. That is the strongest reset with the easiest key.
Recommendation: help text "Del: remove all overrides (map layer)"; message lists what was removed ("roughness metalness
kind removed from n_floor02"). Undo covers it, so no confirmation needed.

### Discoverability

**D1. Surface mode is announced only in the light help title.** Medium, S.
Evidence: "(keys 1 2 3 4 5 6 7 8 9, Ctrl+T: surfaces)" (`cg_lightedit.cpp:2287`); `ledit_writebinds` comment
(`cg_lightedit_label.cpp:271`); no line in the Lights menu page.
Problem: the designer who never reads the title does not find the feature; Ctrl+T is not a convention of other editors.
Recommendation: print once per session at `lightedit 1`: "Ctrl+T: edit surfaces (materials)". Add a "Surfaces (Ctrl+T)"
button to the Lights page next to the page selector. When the user aims at a surface for 1 s in light mode with tool 5
and no light is aimed, show a dim hint "Ctrl+T to edit this material".

**D2. Tools outside 1/5/6/8 only print a message.** Low, S.
Evidence: `LE_MatFrame` default branch (`cg_lightedit_material.cpp:916-921`).
Recommendation: when the user presses 2, 3, 4, 7 or 9 in surface mode, switch back to light mode automatically (with
the message) or skip to the nearest surface tool; both avoid a dead state. At least show "keys 1 5 6 8" in the bottom
line as well.

**D3. The menu does not open on the Materials page from surface mode.** Low, S.
Evidence: `UI_LightEdit_ConsoleCommand` (`ui_lightedit.cpp:516-554`) keeps `ui_ledit_page`.
Recommendation: when `ledit_menu` comes from surface mode, set `ui_ledit_page materials` (and back to lights from
light mode, unless the user chose a page in this session).

### Efficiency (common tasks)

Step counts with the current code (Ctrl+T and tool keys included):

| Task | Steps now | Note |
|---|---|---|
| Glossy floor (roughness 0.15) | Ctrl+T, 5, aim, Enter, type, Enter = 6 | good; default property is roughness. Wheel: 17 notches |
| Wall to mirror | Ctrl+T, 5, `[` x1, aim, wheel up x2 = 6 | roughness 0 added automatically; good |
| Copy material to 10 surfaces | 6, fire on source, 1, fire + alt x9 on targets, 6, alt while aiming at a selected one = 15+ | alt on an unselected surface pastes only there (E2) |
| Emissive strip orange | 5, `]` to tint hue (7 presses from roughness), wheel, `]`, wheel | no direct colour entry in game; RGB only in the menu |

**E1. No presets.** Medium, M.
Problem: most edits are "make it polished metal / brushed metal / glossy tile / mirror / glass / water / matte". Each
needs 2-4 properties set by hand. Q2RTX ships its materials as a CSV of named settings; Unreal and Hammer users choose
from a library.
Recommendation: `materials/presets.mat` in the same file format (one block per preset name), `ledit_mat_preset
<name>` on the targets (one undo group), and a "Preset:" multi-list + Apply button on the Materials page. In game,
tool 6 wheel could cycle "clipboard, preset 1, preset 2..." so alt fire pastes a preset. Ship 6-8 defaults.

**E2. Paste/edit target rule is easy to miss.** Medium, S.
Evidence: `LE_MatTargets` (`cg_lightedit_material.cpp:104-113`): the aimed material when it is not selected, else the
selection. Same rule as light mode (`LE_ActionTargets`, `cg_lightedit.cpp:262-271`).
Problem: with 10 surfaces selected, a wheel notch or paste while the crosshair is on an 11th surface edits only that
one. With lights the icons make the aim obvious; with materials the aim is any pixel of the world, so the trap fires
much more often.
Recommendation: keep the rule (consistency), but in the panel title show the target of the next action: "next edit:
10 selected" or "next edit: aimed u_wall10 (not selected)" in yellow; the help line "Alt: paste on u_wall10 only (aim
at a selected surface for all 10)".

**E3. No select by name pattern, no select all of a property.** Medium, S.
Evidence: `ledit_mat_select <name|aim|none> [add]` takes one exact name (`cg_lightedit_material.cpp:1356-1393`);
`ledit_mat_list [filter]` already has substring matching (`1267-1279`).
Recommendation: `ledit_mat_select textures/bespin/n_floor* add` (wildcard over the shaders of the map), and
`ledit_mat_select overridden` (all with an override in the write layer). Radiant and Hammer both have "select all faces
with this texture"; here a material already is "all faces with this shader", so the pattern is the next level.

**E4. Kind and tint are far apart in the cycle; no direct keys.** Low, S.
Evidence: order kind, roughness, metalness, specular, bump, albedo, emission, tint hue, tint sat, scope
(`cg_lightedit_material.cpp:32-34`).
Recommendation: number keys are taken by tools, but Shift+wheel could step the property (light mode tool 2 already uses
"shift: <prop>"), or show the cycle as a small list in the panel with the active line, which the panel already does.
Lower priority than E1.

**E5. Menu applies one field per click.** Low, S.
Evidence: each value row has its own Set (`ui_lightedit.cpp:208-249`).
Recommendation: add "Set all changed fields" (fields that differ from the loaded row). Cheap and saves 3-4 clicks when
entering a full material.

### Error prevention and recovery

**R1. Menu fields belong to a row, Set writes to the selection.** High, S.
Evidence: fix-test-bugs bug 7: fields load "from the chosen row ... It does not select the material in the cgame";
`LE_FollowGame` (`ui_lightedit.cpp:1287-1309`); Set sends `ledit_mat_set` on `s_matSel`
(`cg_lightedit_material.cpp:1397-1517`); `fixes/fb1_02_menu.jpg` shows "Values of the selected materials" with
u_metalgreen values while the message line says "material selection cleared".
Problem: what you see is not what you change. With a cgame selection B, the user reads A's 0.3 in the menu, changes it to
0.35 and presses Set: B gets 0.35. With no selection, Set refuses with a console message the menu hides.
Recommendation: one rule: the fields show the PRIMARY cgame selection (`ledit_sel`-style cvar, as the Lights page does),
the list highlights the selected rows, and a row click selects (already does). Heading "Values of: <name> (+N more)" or
"No material selected: pick a row or aim with tool 1". Disable Set/Keep with no selection.

**R2. The list shows only overridden materials.** Medium, M.
Evidence: `LE_MatRows` iterates `GetMaterialOverride` (`ui_lightedit.cpp:908-960`).
Problem: you cannot search "floor" to find a shader that has no override yet, so the menu is useless as a starting
point; you must find the surface in the world first.
Recommendation: a toggle "Show: overridden / all in map"; "all" lists the drawn shaders of the map (the renderer
already knows them for `PickName`). Search then works as a shader browser (Radiant's "show in use").

**R3. "Reset all (layer)" has no confirmation and no count.** Low, S.
Evidence: `ui_lightedit.cpp:198, 1573` -> `ledit_mat_reset all`.
Problem: undoable in one step, so not destructive, but the label does not say which layer.
Recommendation: label "Reset all map (12)" / "Reset all global (3)" from the current scope and counts.

**R4. Global scope has a wide blast radius with no hint.** Medium, S.
Evidence: global layer = every map that draws the shader (CONTEXT decisions; PLAN 4.8).
Problem: a designer tunes `textures/bespin/n_floor02` globally for duel1; every bespin map changes, unseen.
Recommendation: when the write layer is global, the panel's scope line in orange "GLOBAL: applies to every map"; at
`ledit_save`, print "global.mat: 4 shaders changed (applies to all maps)".

**R5. Emission of a light-casting shader ignores the scope.** Low, S.
Evidence: `LE_MatWriteEmissive` writes the `.lgt` emissive factor (per map) whatever `s_matLayer` is
(`cg_lightedit_material.cpp:346-366`); help "Alt: emission back to keep in the global layer" is then wrong.
Recommendation: panel already says "(light factor, emissive N)"; add "map .lgt" and make the help say "factor 1 (light
file)" for such a target.

**R6. Undo does not restore the material selection.** Low, M.
Evidence: phase-4-impl deviation 8.
Problem: after undo of a paste on 10 surfaces, the selection may differ, so redo/next edit targets something else.
Recommendation: store the selection names in the undo group and restore them on undo/redo, as Hammer and Unreal do.

### Readability

**V1. Help block runs into the menu.** Low, S.
Evidence: `shots/t4_04_menu.jpg`, `fixes/fb1_02_menu.jpg` ("Ctrl+T: lights)" and "Del reset Enter value" under the
menu frame); fix-test-bugs bug 7 note.
Recommendation: skip `LE_DrawHelp` too while the menu is open (the panel is already skipped on the Materials page), or
wrap the help at x = 312 while `ui_ledit_open` is 1.

**V2. Jargon: KRMSBAET, "keep (1)", "M map unsaved", "primary last".** Medium, S.
Evidence: menu column "layer KRMSBAET shader" with "......ET" strings (`ui_lightedit.cpp:190, 259`,
`shots/t4_04_menu.jpg`); panel "keep (1)", "scope: edits go to map  M map unsaved", "N materials (primary last)"
(`cg_lightedit_material.cpp:1107-1108, 1172, 1202`).
Problem: a dotted 8-letter mask needs the legend at the bottom of the page; "keep" is a programmer word for "not
overridden"; "(1)" does not say it is the tracer default.
Recommendation: list column "set: rough metal kind" (short words, ellipsis when long) or coloured short tags;
panel "roughness: 1 (default)" in white vs "roughness: 0.25 [map]" in orange; menu "Keep" button -> "Default";
"M map unsaved" -> "map: unsaved". Keep `keep` as the file/command keyword only.

**V3. Panel contrast and size.** Low, S.
Evidence: `colMatPanel` alpha 0.45 (`cg_lightedit_material.cpp:38`); the box disappears on dark scenes
(`shots/t3_02_rough_metal.jpg`) and is tinted by the blue pulse (`t3_01_pulse.jpg`); menu text scale .4 for the list
and notes (`ui_lightedit.cpp:186-190, 258-259`), 11 px rows.
Recommendation: alpha 0.65 for both light and surface panels; list textscale .45-.5 with 12-13 px rows; the shader
column gets the room the mask column frees (V2).

**V4. Shader names cut at the start.** Low, S.
Evidence: `LE_MatShort` keeps the last 43 chars with "~" (`cg_lightedit_material.cpp:78-83`).
Recommendation: fine for most names; keep the folder and the file ("textures/~/n_floor02") so two similar names in
different folders stay apart.

### Missing features (not yet listed above)

**M1. A/B compare: original vs override.** Medium, S.
Recommendation: hold a key (for example Backspace or Ctrl+B) to render the targets without their overrides (renderer:
skip the rows of the highlighted/selected names, or a global `pt_mat_bypass` for all). The fastest way to judge an edit;
Unreal's "show original" in material instances and Q2RTX's toggle cvars serve the same purpose.

**M2. Surfaces that share the shader.** Medium, M.
Problem: the override is per shader, so a floor edit also changes the same floor in another room, and a trim shader
changes 200 faces. The pulse shows only the ones in view.
Recommendation: panel line "used by N surfaces in this map (M in view)" (BSP draw-surface count by shader, known at
load); optional `ledit_mat_goto next` to fly the camera to the next surface with that shader (like light mode's Use
"go to").

**M3. Preview before apply.** Low, n/a.
In a live renderer the edit is the preview, and undo is one key. M1 covers the real need; a separate preview state is
not worth the complexity.

**M4. Per-property reset in the menu and in tool 5.** Covered: Keep buttons and tool 5 alt. Only naming (V2) and the
missing "Reset all properties of this material" button in the menu (Reset exists, but acts on the row name, not the
selection; align with R1).

## Comparison notes

- **Q2RTX** (`mat` commands, materials.csv): aim-based `mat which/print`, a console write per attribute, save to a
  file. This tool already exceeds it with the wheel, undo and the menu. Worth taking: named presets in a file (E1).
- **Radiant / Hammer surface inspector**: select by texture, shader browser filtered to "in use", numeric fields that
  always show the current selection. Worth taking: R1 (fields follow the selection), R2 (all-in-map list), E3 (select by
  pattern).
- **Unreal material instances**: per-parameter override check box with inherited value shown grey, and a reset arrow
  per parameter. Worth taking: F4/F5 (show the inherited global value next to the map value) and the clear
  default/overridden colour coding (V2).

## Top 10 (priority order)

| # | Finding | Severity | Cost |
|---|---|---|---|
| 1 | F1 pulse hides the edited surface: suspend during edits + toggle key, softer pulse | high | S |
| 2 | R1 menu fields show a row, Set writes the selection: fields follow the primary selection | high | S |
| 3 | C1 scope switch also moves entries: split "write to" and "move to" | high | S |
| 4 | F3 unsaved material edits: include in "*" and lightedit 0 warning; autosave at map load | high | S/M |
| 5 | F2 mode/scope indicator off screen: put "SURFACES -> MAP/GLOBAL" first on the bottom line | high | S |
| 6 | F4/F5 show the global value hidden by a map value; tell when an edit pins a map copy | medium | S |
| 7 | E1 presets library (presets.mat, ledit_mat_preset, menu list, tool 6 wheel) | medium | M |
| 8 | E2 + C2 show the target of the next action; tool 5 fire copies the active property | medium | S |
| 9 | M1 A/B hold-key to show the original material | medium | S |
| 10 | V2 + V1 plain wording (no KRMSBAET, "default" for keep), help not under the menu | medium | S |

Next in line: R2 (all shaders of the map in the menu list), E3 (select by pattern), C4 (tool 1 wheel through blended
layers), M2 (count of surfaces that share the shader), R4 (global blast-radius hint).
