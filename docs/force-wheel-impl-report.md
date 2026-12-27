# Force wheel: implementation report (iteration 1)

Plan: docs/force-wheel-plan.md, Revision 3. Branch feature/force-wheel-gamepad. Not committed, game not launched.

## Files
- code/client/vmachine.h: `CG_FORCE_WHEEL` appended to `cgameExport_t`.
- code/client/client.h: `in_forcewheel` and the `CL_ForceWheel_*` declarations.
- code/client/cl_forcewheel.cpp (new): state, 2 cvars, Init/Reset/Release/ClearCancel/Frame/MouseMove/TimeScale.
- code/client/cl_input.cpp: `in_forcewheel` kbutton, `+/-forcewheel`, Init call, Frame call at top of `CL_CreateCmd`, mouse hook, joystick view freeze, 0-msec usercmd guard in `CL_SendCmd`.
- code/client/cl_main.cpp: `CL_ForceWheel_Reset()` at end of `CL_ClearState`.
- code/client/cl_cgame.cpp: time nudge tests `com_frameTimescale == 1.0f`.
- code/qcommon/qcommon.h: `CL_ForceWheel_TimeScale`, `extern float com_frameTimescale`.
- code/qcommon/common.cpp: `com_frameTimescale`; `Com_ModifyMsec` applies min(timescale, wheel) and the 0-msec path only while wheelFactor < 1.
- code/cgame/cg_forcewheel.cpp (new): veto, slice selection, latch, commit, drawing.
- code/cgame/cg_local.h: `ForcePower_Valid`, `SetForcePowerTime`, `CG_ForceWheel_*`, 2 cvar externs.
- code/cgame/cg_main.cpp: `vmMain` case, `cg_forceWheel` / `cg_forceWheelDeadzone` cvars, Reset in `CG_Init`.
- code/cgame/cg_draw.cpp: `CG_ForceWheel_Draw()` after `CG_DrawForceSelect()`.
- code/CMakeLists.txt, code/game/CMakeLists.txt: the 2 new files.

## Deviations
1. Added `CL_ForceWheel_ClearCancel()` (client.h): `+forcewheel` must clear the cancel latch, which is static in cl_forcewheel.cpp. The plan's API had no function for it.
2. `Com_ModifyMsec` scales when `com_timescale->value || scale != 1.0f` (was `com_timescale->value`). Otherwise `timescale 0` with the wheel open does not slow down. With the wheel closed the result is bit-identical.
3. The stick vector clamps the length to 1 before it undoes `j_curve`: look acceleration (`j_accel`) can push the axis above 1 sensitivity unit.
4. The stick path also checks the axis indices against `MAX_JOYSTICK_AXIS`.
5. If a veto ends while the button is still held (for example a camera ends), the wheel opens again. The plan does not say otherwise.

## Build
- Debug SWGL_SP.x86_64: OK, no new warnings.
- Debug swglgamex86_64: OK, no new warnings.
- Release SWGL_SP.x86_64: OK, no new warnings.
- Release swglgamex86_64: OK, no new warnings.

## Not verified
- No in-game test: the whole manual checklist of the plan is open.
- Behaviour at 288 / 1000 fps (0-msec path, usercmd guard) is checked only by reading the code.
- While the wheel is open, `CL_ForceWheel_Frame` runs only on frames that make a usercmd (about every 5 real ms at 0.2 above 200 fps). The pointer and release update at that rate.

## Code review 1

Verdict: **VALIDATED** (code reading and build only; the in-game checklist is still open).

### Defects found and fixed
1. code/cgame/cg_forcewheel.cpp:122: with `cg_forceWheelDeadzone <= 0` a centred pointer selected a slice. `atan2f(0, -0.0f)` is π, so a release without the stick selected the bottom slice. Fix: the pick also requires `len > 0.0f`.
2. code/client/cl_input.cpp:366-374 (style): `IN_ForceWheelDown/Up` were in the middle of the one-line `IN_ButtonN` list (between Button2 and Button3). Moved after `IN_KickUp`, in their own group.

### Checked and correct
- `Com_ModifyMsec`, wheel closed: `CL_ForceWheel_TimeScale` returns the literal 1.0f at blend 0 (and exactly 1.0f when `cl_forceWheelTimescale` clamps to 1), so `wheelFactor < scale` is false for every `scale <= 1`. Then `scale` = `timescale` when it is not 0, and the multiply is the same float operation as before. Deviation 2 (`com_timescale->value || scale != 1.0f`): with timescale 0, `scale` = 1 and the branch is skipped as before. With timescale 1, 0.25 or 100, the branch runs with the same factor. `com_fixedtime` and `com_skippingcin` exclude the wheel. The `msec < 1` clamp is the old one when `wheelFactor` is 1. The result is bit-identical for timescale 0/1/0.25/100, fixedtime, cl_newClock on/off and com_skippingcin.
- `com_frameTimescale` is `timescale ? timescale : 1` when the wheel is closed, also with fixedtime and skippingcin. Thus `== 1.0f` in `CL_AdjustTimeDelta` is the old `== 0 || == 1` test.
- 0-msec path: it is only active when `wheelFactor < 1`, `scale < 1`, no skippingcin, no fixedtime and `cl_newClock` is not null and set (as plan Revision 3.1). The `CL_SendCmd` guard is after the pause test and exactly as the plan says. `cmd->serverTime = cl.serverTime` (cl_input.cpp:765) and `cl.cmdNumber` is the last command made, so a same-`serverTime` command is never made on a 0-msec frame. `cls.frametime` is 0 only on this path (avidemo forces msec). `cls.realtime` and `sv.timeResidual` advance by the fraction, so `cl.serverTime` advances and commands start again. A `RESET_TIME` delta reset can stop commands for some game ms, but not permanently.
- Key release time: `Sys_QueEvent` replaces time 0 with `Sys_Milliseconds()`, so only `Key_ClearStates` sends `-forcewheel <key> 0`. A normal gamepad release is not forced. The bind is queued with `Cbuf_AddText`, so the new catcher is already set when the handler runs.
- Stuck slow motion: blend goes to 0 when not CA_ACTIVE, in skippingcin or in an in-game cinematic. The target needs `open && !cancel && !catcher`. `CL_ClearState` (every gamestate: map, load, reconnect) resets. Menu/console/pause: the catcher change sends a forced release, so cancel is set and the ramp goes out during the pause (Com_ModifyMsec runs every frame). Death/camera/viewEntity/freecam/light edit: the cgame veto returns 0, so `open` goes false and the ramp goes out. Disconnect: not CA_ACTIVE. vid_restart: `CG_Init` resets the cgame side; the client state stays consistent with the button.
- No selection on cancel: state 2 and every veto reset without commit; the veto is checked before the state-0 commit; alt-tab cancels by `com_unfocused`; a button held through a menu, a load or alt-tab stays closed until the next press.
- View freeze: `CL_ForceWheel_Frame` runs before `CL_MouseMove`/`CL_JoystickMove` in the same `CL_CreateCmd`. Thus the open and the close take effect on the same command. Stick yaw/pitch, the strafe-branch yaw and `cl_mYawOverride`/`cl_mPitchOverride` are all 0 while open. Keyboard turning stays (plan).
- Bounds/null: axis indices checked against `MAX_JOYSTICK_AXIS`; `|sens| < 0.001` skipped; `n > 0` guaranteed by the veto before `2π/n`; `k` wraps by `% n`; `showPowers[]` values index `force_icons[NUM_FORCE_POWERS]`; `cg.snap` and `g_entities[0].client` tested before `ForcePower_Valid`; client cvars null-checked; `VM_Call(...) == 1` with `intptr_t` casts and `(int)` in `vmMain`.
- Stick maths matches sdl_input.cpp (value = raw · d^(c-1) · boost · sens, so `len^(1/c)` gives d when boost = 1). Deviation 3 (clamp before the undo) only affects the length with `j_accel` and keeps the direction.
- Deviations 1, 4 and 5 are justified. For deviation 5, the plan does not say what happens when a veto ends.
- Comments: ASD-STE100, one or two lines. CRLF: all 14 touched or new files are CRLF only (CR count = line count).

### Notes (not defects)
- While the game is paused under the ESC menu, the cgame still has `cfw.open` and draws the wheel behind the menu. The first frame after the resume closes it.
- Idle frames (button up, wheel closed) still call `CG_FORCE_WHEEL` with state 0, as the plan says. This is cheap (one veto pass).

### Build after the fixes
- Debug SWGL_SP.x86_64: OK.
- Debug swglgamex86_64: OK.
- Release SWGL_SP.x86_64: OK.
- Release swglgamex86_64: OK.

## Iteration 1b: visual
Only `CG_ForceWheel_Draw` and its constants changed (code/cgame/cg_forcewheel.cpp).
- The background disc, the highlight disc and the pointer dot are removed. No filled shape stays.
- Icons look like the weapon selector: white at alpha 0.6, and one big icon at full white. All use the fade alpha.
- The big icon is the pointed power, else `cg.forcepowerSelect`. The commit logic is not changed.
- The power name (`qhFontSmall`, `CT_ICON_BLUE`) is in the centre of the ring.
- Sizing: ring radius 160. `scale = min(1, 2 * 160 * sin(pi / n) / (sqrt(2) * (40 + 72) / 2))`. Icon sizes are `40 * scale` and `72 * scale`. At 18 powers, this gives about 28 and 50.
- No scale ease.
- Build: Debug and Release of swglgamex86_64 and SWGL_SP.x86_64 are OK. Not tested in game.

## Code review 1b
Verdict: VALIDATED after one fix.

Defect and fix:
- code/cgame/cg_forcewheel.cpp:13: `FW_BIG_ICON` was 72. The comment on line 12 says "same sizes as the weapon selector", which uses 40/80. Both reference menus use a big icon of 2x the small icon (weapon 40/80, force 30/60). Changed to 80.

Checks with no defect:
- No filled shape stays (no `CG_FillRect`, no disc, no pointer dot). No dead helper or constant.
- Colours: `cgi_R_SetColor` before each `CG_DrawPic`, white 0.6*a for small icons, white a for the big icon, `NULL` at the end. The text colour is a local copy of `colorTable[CT_ICON_BLUE]` with alpha a. `colorTable` is not changed.
- Text: `showPowersName[bigIdx]` with `cgi_SP_GetStringTextString`, `qhFontSmall`, x = (640 - w) / 2 with w from `StrLenPixels(..., widthRatioCoef)`, the same as `CG_DrawForceSelect`. y is centred on 240.
- Pic origin: `ix - size/2*coef`, width `size*coef`. The icon is centred on its slot.
- Angles: the draw puts slice k at k*360/n clockwise from the top (x = sin, y = -cos). The pick uses `atan2(vx, -vy)` with the same order. On screen, `x*coef` cancels the 640x480 stretch, thus the drawn angle is the stick angle. n = 1: `Q_max(n, 2)` prevents sin(pi) = 0; pick gives k = 0.
- Overlap: the x squeeze applies to the centre gap and to the widths, thus it cancels. Two axis-aligned squares do not overlap when the centre gap is >= sqrt(2) * mean size (worst case 45 deg). Neighbours have the smallest gap, so the test covers all pairs.
- Selection logic: same as the plan (dead zone, `atan2`, floor/mod, latch, commit with `SetForcePowerTime` + `selectSound2`, cancel and veto).
- Comments: ASD-STE100, one or two lines. CRLF: 201 CR for 201 LF.

Geometry (R = 160, needed = 60 * sqrt(2) = 84.9):

| n | chord 2R sin(pi/n) | scale | small | big |
|---|---|---|---|---|
| 1 | 320 (n clamped to 2) | 1 | 40 | 80 |
| 2 | 320 | 1 | 40 | 80 |
| 8 | 122.5 | 1 | 40 | 80 |
| 12 | 82.8 | 0.976 | 39.0 | 78.1 |
| 18 | 55.6 | 0.655 | 26.2 | 52.4 |

Bounds: y 240 +/- (160 + 40) = 40..440. x 320 +/- 200*coef = 120..520 at coef 1, smaller on wide screens. Inside 640x480. The free inner radius is 160 - 40 = 120, enough for the centred name.

Build: Debug and Release of swglgamex86_64 OK. Not tested in game.

## Iteration 1c
- Size +10 %: `FW_RADIUS` 176, `FW_SMALL_ICON` 44, `FW_BIG_ICON` 88. The wheel commit no longer calls `SetForcePowerTime()` (HUD timers only), thus no force strip shows after a selection.
- Fit: y 240 +/- (176 + 44) = 20..460, x 100..540 at coef 1. No clamp is necessary for n = 1..18 (scale 0.655 at n = 18).
- Build: Debug and Release of swglgamex86_64 OK. Not tested in game.

## Code review 1c
- Verdict: VALIDATED. Spacing / needed (93.3): n=1 352, n=8 134.7 (scale 1), n=12 91.1 (0.976), n=18 61.1 (0.655). No overlap; bounds x 100..540, y 20..460.
- `forcepowerSelectTime` drives only the HUD (no use in code/game). The commit still sets `cg.forcepowerSelect` and plays the sound.
- Removed the unused `SetForcePowerTime` declaration from `cg_local.h`. CRLF OK. Debug and Release rebuilt OK. Not tested in game.

## Iteration 1d: controls menu
- Repo: `code/ui/ui_shared.cpp`, `g_bindCommands`: added `+forcewheel` before `+forward`. No other table or count to change (`g_bindKeys` uses `ARRAY_LEN`).
- `SWGL_Menu.pk3`: `ui/Controls.menu` and `ui/IngameControls.menu` have a new item `fs4` (Force select page, y 251.5, glow y 253.5).
- `SWGL_Menu.pk3`: `strings/English/SWGL.str` and `strings/French/SWGL.str` have `CONTROLS_FORCE_WHEEL` and `CONTROLS_FORCE_WHEEL_DESC`.
- The other entries are byte-identical (665 entries, the 2 duplicate names kept). No other pk3 in `SWGL` overrides the 4 files.
- Backup: `GameData\pk3_backup_2026-12-27\SWGL_Menu.pk3`.
- Build: Debug and Release of `SWGL_SP.x86_64` OK. Not tested in game.

## Code review 1d
VALIDATED. `+forcewheel` in `g_bindCommands` (CRLF kept). pk3: 665 entries, same order, only the 4 files differ (additions only), testzip OK; fs4 matches fs3, row y 251.5 is free on the Force select page. Debug and Release build. Not tested in game.
