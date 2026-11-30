# RTX surface editor — shared context for agents

Branch: `feature/rtx-surface-editor` (main checkout, no worktree). Renderer: `code/rd-vulkan` (SP, rdsp-vulkan), RTX path in `code/rd-vulkan/rtx/`.

## Goal (from the user, 2026-11-30)
Surfaces must be editable to use what ray tracing can do. Extend the existing RTX **light editor** (ledit_* commands / tools, "lightedit 1") so it can also select and modify **surfaces/materials** (e.g. roughness, metalness, emissive strength/colour, material kind such as glass/water/mirror/opaque, normal/specular scale, two-sided, etc.), save the result per map or per shader, and reload it. Take inspiration from what JkSunny did (and from Q2RTX's material system, which sunny's work derives from) and adapt it.

## Where to look
- Our light editor: grep `ledit_` and `lightedit` in `code/` (cgame/game side and renderer side).
- Our RTX material/shading: `code/rd-vulkan/rtx/` (vk_rtx_*.cpp, shader sources, `shader_data_rtx.c`).
- Sunny's code: `C:\Users\lambe\source\repos\BE-Arbiter\OpenJK` — look at git branches/remotes named JkSunny/* (`git -C <path> branch -a`), MP code in `codemp/rd-vulkan`. Look for material editing (Q2RTX style `mat` commands, materials.csv, material flags).
- Memory notes describing past RTX work: `C:\Users\lambe\.claude\projects\C--Users-lambe-source-repos-OpenJK-SWGL\memory\` (MEMORY.md index; light edit, RTX glass kind, stage compose, lit/emissive split, PBR port, shader regen).

## Rules (from the user — mandatory)
- Never launch the game (SWGL_SP / test harness). Validation = build + code review only.
- Build BOTH Debug and Release (the user runs Debug). Build command: see memory `feedback_msys_sed_strips_crlf.md` and `feedback_build_both_configs.md`.
- RTX shader blobs: nothing rebuilds `shader_data_rtx.c` automatically — follow memory `project_rdsp_vulkan_rtx_shader_regen.md` (glslangValidator -DGLSL, splice only changed blobs, diff symbol list vs HEAD).
- Files are CRLF: do not use `sed -i`/`perl -pi` on them (memory `feedback_msys_sed_strips_crlf.md`). Use the Edit tool.
- Comments: ASD-STE100 style, one or two lines, none for self-evident code. No narrative.
- Never feed lightmaps/lightgrid into the tracer.
- Do not change unrelated behaviour; no "guess fixes".
- Commit each finished, reviewed phase on this branch with a clear message ending with:
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Stage only your own files (`git add <paths>`), never `git add -A`. Never push.
- `docs/perf-2026-11-23/` is unrelated work: do not touch or commit it.

## Documents in this folder
- `PLAN.md` — the plan (phases, each with files, design, done criteria).
- `PLAN_REVIEW.md` — best-practice review of the plan.
- `phase-N-impl.md` / `phase-N-review-K.md` — implementer report / reviewer verdict per phase.
- `JOURNAL.md` — one line per agent run, appended by each agent.

## Decisions taken by the orchestrator (user asleep, no questions allowed) — 2026-11-30
- Keying: map layer (`maps/<map>.mat`) over a global layer (`materials/global.mat`), both keyed by shader name. Accepted.
- Surface-mode key: Ctrl+T, only if no existing binding/use conflicts (reviewer checks); otherwise pick a free key and document it.
- Glass/water overrides keep their shadows in v1 (no world AS rebuild). Documented as a known limit.
- Two-sided: out of scope (no RTX shader reads it).
- Phase 6 (per-face overrides): out of scope, not implemented.
