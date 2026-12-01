# Review 2: UX test fixes, round 2 (ux-test-fixes.md, "Round 2")

Reviewer: opus, 2026-12-01. Branch feature/rtx-surface-editor at 4ff43e7b4, fixes not committed.

## Verdict: VALIDATED

## Checked

- Builds: Debug and Release of `rdsp-vulkan_x86_64`, `swglgamex86_64`, `SWGL_SP.x86_64`: OK, no warning, no error.
  Game not launched.
- CRLF: CR count = line count in the 6 code files, JOURNAL.md, ux-test-fixes.md and ux-test-fixes-review.md.
  No GLSL change. `docs/perf-2026-11-23/` not touched.

### Required change 1: help lines (`LE_DrawHelpLine`, `LE_FitText`, `LE_DrawTitle`)

- Bounded buffers: `src[512]`, `line[256]`, `word[256]`; every copy is `Q_strncpyz` or `Com_sprintf` with the buffer
  size. The space scan stops at `sizeof( line ) - 1`. The longest real item is about 170 chars (fireBuf/altBuf 160,
  target text 95, wheel line with "tint saturation" and the target text), so no `Com_sprintf` truncation message.
- Long word: when no space fits, the first word is cut in the middle (`LE_FitText`, binary search on `LE_TextW`) and the
  whole word is skipped; `cut >= 1`, so the loop always advances.
- Line cap: line 3 (`n == LE_HELP_MAX_LINES - 1`) is cut at the end with "..."; the function returns on every path.
- Width rule: line 1 `6 + w <= 634`, continuation lines start at 18 and end at 634. Same rule as `LE_DrawTitle`.
- `s_panelTop` follows: each call gives the y of its last line.
- No `va()` call inside `LE_DrawHelpLine` / `LE_TextW` / `LE_Text`; the number of `va()` calls in `LE_DrawHelp` is
  unchanged, so `fire` / `alt` / `title` stay valid.
- Light mode: title + "   " + hint gives the same text as before; Fire/Alt/Wheel/Keys text unchanged.
- Evidence: r2_help_tool5_wrap.jpg (Wheel wraps to 2 lines, indented), r2_help_tool6.jpg, r2_help_tool8.jpg.

### Required change 2: compare key ids

- Two-key hold: `LE_MatCompareDown` takes a free slot of `s_matCmpKeys[2]`; a key already in a slot is a repeat; a
  third key is ignored (as `IN_KeyDown`). The slot is set only when the compare is on.
- `LE_MatCompareUp`: an unknown id does nothing; the compare ends only when both slots are free.
- No key id: `+ledit_mat_compare` holds as -1; `-ledit_mat_compare` without an id (or id <= 0) clears all.
- Ctrl+B: down (not on repeat) and the B release use one id `A_LOW_B`; a bind on b gives the same id, its second
  release is unknown and does nothing.
- Clearing paths reset the ids: `LE_MatCompare( qfalse )` (mode leave, `lightedit 0`, every release), menu open in
  `LE_MatCompareUpdate`, `LE_MatHighlightDirty` (reload, map load, vid_restart), `LE_MatInit`.
- Evidence: r2_compare_keys.jpg (+200 +201 / -200 on / -999 on / -201 off / + on / -200 on / - off).

### Rest of the diff

- No regression found against round 1 (findings 1-6, LEMW tri-state callers, reload messages, compare clearing).
- Comments: ASD-STE100 style, one or two lines.

## Notes (not required)

- A bound `+ledit_mat_compare` key outside surface mode prints the "needs surface mode" message on each press.
- The round 1 notes (paste emissive `LEMW_FAIL` counted as unchanged, move undo entry on a failed second write,
  repeated no-emission line) stay open; not required.
