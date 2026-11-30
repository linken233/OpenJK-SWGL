# Phase 3 review 1: .mat files

Reviewer: opus, 2026-12-01. Game not launched. Verdict: **VALIDATED**

## Checked

- Build: `rdsp-vulkan_x86_64` Debug and Release, exit 0. No warning in the touched files (the tr_init.cpp
  C4267/C4305 warnings are on old lines 507-1293, not in the diff).
- CRLF: every touched source file CR = LF; diff is 13 added lines in 4 files, no rewrite.
- `rtx_light_file.cpp` has no diff (tokenizer copied, as the plan prefers).
- Parse session: `rtx_material_file.cpp:138`/`215` matched, no return or break out of the function
  between them; all loops end on an empty token (`COM_ParseExt` returns "" at end of data and keeps
  `p == NULL`).
- Bounds: tokens bounded by `MAX_TOKEN_CHARS`; caps 1 MB file (`:366`), 8192 blocks (`:165`), 64 keys
  (`:203`), 16 values (`:197`); shader name `< MAX_QPATH` (`:249`, again in `MakeKey`); 4096 entries
  (Set, "material table full"); map path length checked (`:92`, 5 + 4 + NUL = 10).
- Numbers: `strtod` with full-token check, `isfinite`, `|v| <= 1e30` (`:109-119`), then `Sanitize`
  clamps and rejects non-finite again. `kind` whitelist (`:275-286`), unknown word kept as an extra key.
- FS buffers: freed on every path (`:360-361`, `:369`, `:377`, `:557-558`); every `ri.FS_FreeFile` is
  guarded, no `Z_Free(NULL)`.
- Write: only when `LayerChanged` (`:567`); `.bak` written first, a failed backup aborts (`:573`);
  `FS_Write` return checked (`:539`); path through `ri.FS_FOpenFileWrite( path, qtrue )` (homepath,
  same as the `.lgt`). Unknown keys of applied blocks and unknown blocks written back (`:477`, `:506-523`);
  extra keys survive removal of the entry. Global layer loaded whole, written whole, only when changed.
- Round trip parse -> store -> write: known keys from the override, duplicates/bad values as extras
  (stable on reload), `kind keep` written as `keep` and read back. `Lower` equals `MakeKey`, so the extra
  map and the store use the same key.
- Duplicate shader: `Set` replaces the whole override, so "last wins" is true; extras of the last block
  replace (or erase) the earlier ones.
- Timing: load after `RTX_LightFile_Load` in `R_PreparePT` (map load, save load, vid_restart, renderer
  switch all pass there); `Load` resets the store and `g_kept`, so reload does not duplicate entries;
  `ClearChanged` after load. `IsReady` checks `g_world == tr.world`, so `g_mapName` cannot be stale when
  a command runs. Path `maps/<baseName>.mat` matches the `.lgt`.
- Precedence: map layer before global in the row build (`rtx_material_edit.cpp:448-449`), unchanged.
- Tokenizer duplication: acceptable. About 80 lines, with caps and messages the `.lgt` parser does not
  have; a shared unit would put `.lgt` parsing at risk for no gain now.
- Comments: short, present tense, no narrative.

## Required changes

None.

## Nits (not blocking)

1. `rtx_material_file.cpp:366`: a file over 1 MB is not read, but a later save of that layer writes
   the file with the editor entries only. The `.bak` keeps the old file. A "not loaded, do not write"
   flag would be safer; real files are far below 1 MB.
2. `rtx_material_file.cpp:144`: an empty quoted token `""` at the top level ends the parse; the rest of
   the file is not loaded and is dropped by the next save (`.bak` keeps it). Same behaviour as the
   `.lgt` parser. Inside a block, `""` ends the block early.
3. `rtx_material_file.cpp:197`: values after the 16th are dropped without a message and are not
   written back.
4. Comments (`//`, `/* */`) and text outside blocks are not written back. Hand comments are lost at
   the first save.
5. `pt_mat_reload` bumps the generation once per entry (each `Set` calls `Changed`); the plan says one
   bump. Harmless: the rows rebuild once at the next upload.
6. `rtx_material_file.cpp:489`: `'0' + MFILE_VERSION` works only for a one-digit version.
7. A block with a valid shader but no usable key is kept as unknown; if the editor then adds that
   shader, the file has two blocks for it. Stable on reload (the unknown one is kept again).
8. Pre-existing (`q_shared.cpp:370-373`): an unterminated quote at the end of data sets the pointer one
   past the NUL. Not caused by this phase; same for every `COM_ParseExt` user.
9. `JOURNAL.md`: the implementer line ends with LF, the other lines with CRLF.
