# UX batch A review

Reviewer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 9dc4507a7, batch A uncommitted. Code review and build
only; game not launched.

## Verdict: VALIDATED

## Points against UX_REVIEW.md

1. F1 pulse: `LE_MatWrite` and `LE_MatWriteEmissive` set `s_matHlQuietUntil` only when a value really changes;
   `LE_MatHighlightUpdate` runs every surface-mode frame (`LE_MatFrame` end) and shows the pulse again after 2 s.
   Cannot get stuck: the test `quietUntil - cg.time > 2000` catches a time that goes back, `LE_MatInit` and
   `LE_MatHighlightSet` reset it to 0. Ctrl+H / `ledit_mat_highlight [0|1]` work; state shown on the panel line. Solved.
2. R1 menu target: `LE_MatPublish` (every frame through `LE_PublishSelection`, cvar writes only on change) gives
   `ledit_mat_sel`/`ledit_mat_nsel`; `LE_FollowMaterial` reloads fields, heading and chosen row from the primary
   selection, also after a Set (effective override and emissive factor compared). Set/Default/Paste/Move refuse with
   no selection (`LE_MatNeedSelection`), Reset row/Copy/Add refuse with no row (`LE_QuoteName`). Solved.
3. C1 scope: `ledit_mat_scope` only switches and tells about entries in the other layer; `ledit_mat_move` moves
   (one undo group, refuses with no selection, write layer unchanged); scope out of the cycle and the Enter entry;
   menu has separate Edits to / Move to buttons. Solved.
4. F3 unsaved: `RTX_MaterialEdit_CountUnsaved` counts added, changed and removed entries against the saved copy
   (same key as `ClearChanged`); used in the bottom line "*" of both modes, the menu stats line and the `lightedit 0`
   message. `lightedit 0 discard` reloads the material files too (`LE_Reload` -> `RTX_MaterialFile_Load`), so the
   message is right. Light count unchanged (`st.unsavedChanges` still the light term). Autosave not done, as lights.
5. F2 indicator: surface bottom line starts with "SURFACES -> MAP/GLOBAL" (orange), light counters dropped; help
   title carries the layer. Solved.
6. F4/F5: `LE_MatPropText` shows map, global and default values per layer, grey "- hidden by map" when the write
   layer is global; `LE_MatPinNote`/`LE_MatPinReport` print the pin message only for a field new in the map layer.
   Solved.
8. E2+C2: "next edit:" line (yellow when the aim is outside the selection) and the same target text in the tool
   5/6/8 help; tool 5 fire copies the active property to the other selected materials in one undo group. Solved.
10. V2+V1: "default" wording in panel, kind names, Enter prompt, menu buttons; `keep` stays the keyword and
   `default` is also parsed; KRMSBAET column and legend gone; help skipped while the menu is open. Solved.

## Checks

- API v10: one member appended at the end of `rtxLightEditAPI_t`, `g_apiSync` appended at the end in the same order,
  version 10 in the header; cgame (`cg_lightedit.cpp:119`) and ui (`ui_lightedit.cpp:328`) compare with `!=`, so an
  old DLL disables the editor; both callers also test the pointer for null.
- Keys: Ctrl+G and Ctrl+H are not used anywhere else in `LE_ShortcutKey`, the light tools or `ledit_writebinds`; no
  default config binds g/h. In light mode the case returns qfalse, same as before. Documented in the help title,
  the surface-mode message and the `ledit_writebinds` comments.
- Light mode: only the intended changes (bottom-line "*" and `lightedit 0` message include materials, no help while
  the menu is open). `LE_MatPublish` writes two cvars only on change.
- Old commands: `ledit_mat_scope` works (switch only, with a hint to `ledit_mat_move`); `ledit_mat_set ... keep` and
  `kind keep` still parse; `ledit_mat_set scope` gives the usage line.
- Buffers: every new text goes through `Com_sprintf`/`Q_strncpyz`/`Q_strcat` with the buffer size; feeder cut at 20
  writes inside `buffers[]`; `va()` in `LE_MatTargetText` is used before any other `va()` call.
- CRLF: CR count = LF count in all 10 code files and the docs.
- Comments: short, present tense, no narrative.
- Builds: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64` OK, no warning.

## Nits (no change required)

1. `ui_lightedit.cpp:186` list columns: the shader column has maxchars 170 and the listbox does not clip to the
   column width (`ui_shared.cpp:8057`), so names longer than about 30 characters run into the "set fields" column.
   A maxchars near 30 (or a cut at the start, as `LE_MatShort`) keeps the columns apart.
2. `cg_lightedit.cpp:1155` `lightedit 0` prints "N unsaved changes and 0 unsaved materials" when only lights changed;
   leave out the zero term.
3. A Set in the menu reloads all fields (`LE_FollowMaterial`), so a value typed in another field and not yet sent is
   lost. Acceptable with one Set per field; note it for E5 ("Set all changed fields").
4. Global-layer wheel edits under a map value print the "hides it on this map" message at every notch (the map-pin
   message is once only). Harmless, the line is replaced.
5. `LE_MatUnsaved` is called up to 4 times per frame through the sync table; cheap (early return when the layer is
   unchanged), but one value per frame would do.
