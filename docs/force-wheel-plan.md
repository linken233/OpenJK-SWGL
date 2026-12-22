# Force-power wheel for gamepad players: plan (iteration 1)

## Revision 3 (second review, see force-wheel-plan-review.md "Second review")
1. The 0-msec / fraction path in `Com_ModifyMsec` runs only while the wheel factor is below 1. With the wheel closed, `Com_ModifyMsec` output is bit-identical to today (Force Speed at high fps unchanged).
2. A 0-msec frame must not create a usercmd: `CL_SendCmd` returns when `cls.frametime == 0` and `cl.serverTime` equals the last usercmd's `serverTime`. Else `ClientThink` (`g_active.cpp:5365-5369`) and `Pmove` (`bg_pmove.cpp:15452-15455`) clamp the 0-ms command to 1 ms and the player runs at full speed during the slow-down.
3. `com_frameTimescale` = the scale used, also with `com_fixedtime` (the drift test stays identical when the wheel is closed).
4. `CL_ForceWheel_TimeScale`: null-cvar guard, real msec clamped to 0-100, ramp time 0 = instant (no division by 0), blend clamped to [0,1].
5. Export call only when `cls.state == CA_ACTIVE && cls.cgameStarted`; skip when `!open && (cancel || !gate)`. `CL_ForceWheel_Reset` sets `cancel = in_forcewheel.active`.
6. `j_curve` is also static in sdl_input.cpp: read by name.
7. Veto order: `!cg.snap` and `g_entities[0].client` before `ForcePower_Valid` (it dereferences the client); misc_camera is covered by the viewEntity veto (`CG_RenderingFromMiscCamera` is static, do not call it); use `CG_FreeCam_Active()` / `CG_LightEdit_Active()` (include `cg_freecam.h`, `cg_lightedit.h`).

## Revision 2 (after review, see force-wheel-plan-review.md)
1. Export state is 0 release / 1 held / 2 cancel; client cancel latch (time-0 `-forcewheel`, catcher, gate failure) so ESC/console/pause/alt-tab never commit.
2. `Com_ModifyMsec`: sub-1-ms scaled frames return 0 msec + fraction (cl_newClock) instead of clamping to 1; else 0.2 fails above ~200 fps.
3. `j_sens_yaw/pitch` are static in sdl_input.cpp: read by cvar name; divide by signed value.
4. `open = (VM_Call(...) == 1)`, `(intptr_t)` casts, `(int)` in vmMain.
5. Exact `CL_MouseMove` hook (after the mouseIndex swap) and `CL_JoystickMove` freeze form.
6. Veto `cg_draw2D 0` and `cg.levelShot`.
7. `+/-forcewheel` registered in cl_input.cpp; no stub needed for common.cpp; pointer length undoes `j_curve`; pitch sign confirmed.

## Goal
Hold a bindable button (`+forcewheel`): the game slows to about 0.2 with a short ramp and a radial menu of known force powers appears. The look stick (or mouse) points at a slice without turning the view. On release, the pointed power becomes the selected power (used with the normal `+useforce`). If nothing was pointed, nothing changes. Time always returns to whatever the other systems want.

## Findings

### Timescale
- `timescale` is created in the exe as `CVAR_CHEAT` (`code/qcommon/common.cpp:1204`) and applied only in `Com_ModifyMsec` (`common.cpp:1372-1414`), called once per frame in `Com_Frame` (`common.cpp:1516`) before `SV_Frame` (`:1527`) and `CL_Frame` (`:1556`). Both server and client get the scaled msec.
- Game reads it as `g_timescale` (`code/game/g_main.cpp:752`), cgame as `cg_timescale` (`code/cgame/cg_main.cpp:542`).
- Writers: Force Speed every frame (`wp_saber.cpp:15480-15497`; the "ramp" there is dead, it re-reads the value it just set); Force Rage (`wp_saber.cpp:16350-16359`); power stop resets "1" (speed `wp_saber.cpp:14869`, rage `:15170`); cinematic skip start 100 / stop 1 (`g_active.cpp:4339/4351/4357`); skip end 1 (`g_active.cpp:5030`, `cg_camera.cpp:174`, `cg_draw.cpp:2581`); map change to menu (`g_utils.cpp:1958`); Matrix effect (`cg_ents.cpp:2171`, `2238`, `2248`, started by `g_combat.cpp:894`); scripts (`Q3_Interface.cpp:3039`); engine (`cl_cin.cpp:1823`, `cl_main.cpp:289` disconnect, `sv_init.cpp:207` `SV_SpawnServer` = every map/load).
- `G_StartMatrixEffect` refuses if `g_timescale != 1` or `in_camera` (`g_combat.cpp:897`).
- Compensation reads only `g_timescale`/`cg_timescale` and requires `FP_SPEED`/`FP_RAGE` active: `PM_GetTimeScaleMod` (`bg_panimate.cpp:4657-4675`), `bg_pmove.cpp:13250, 14372, 14528, 14723`, `cg_players.cpp:1909, 9421`, `NPC_utils.cpp:234`.
- Other `timescale < 1` keyed behaviour (no power check): saber transition damage `wp_saber.cpp:4851, 5042`; pickup-sound hack `g_items.cpp:1097`; step smoothing `cg_event.cpp:389`; head anim speed `cg_players.cpp:5337` (always 1/timescale).
- Client time-nudge `cl_cgame.cpp:1570` drifts only when `com_timescale` is 0 or 1.
- Real-time ramp: `cls.frametime` is scaled msec (`cl_main.cpp:812`); `frame_msec` used by input is real (`cl_input.cpp:821`).

### Input
- SDL gamepad: `IN_GamepadMove` (`shared/sdl/sdl_input.cpp:836-962`). Look stick (right, or left with `in_joystickSwapSticks 1`) gets dead zone `joy_lookThreshold` (`:870`), curve `j_curve` (`:938-944`), times `j_sens_yaw`/`j_sens_pitch` (`:958-959`), sent as `SE_JOYSTICK_AXIS` on `j_yaw_axis` (2) / `j_pitch_axis` (3) via `IN_SetGameAxis` (`:811-819`). Cvars registered `:649-688`.
- Client stores axes in `cl.joystickAxis[]` (`cl_input.cpp:497-505`, `client.h:95`). `CL_JoystickMove` (`cl_input.cpp:512-569`) turns yaw/pitch into `cl.viewangles`. Mouse: `CL_MouseMove` (`cl_input.cpp:610-683`). Both from `CL_CreateCmd` (`cl_input.cpp:756-805`), called by `CL_SendCmd` (`:991-1011`, skips while paused).
- Commands registered in `CL_InitInput` (`cl_input.cpp:1019-1135`); kbutton helpers `IN_KeyDown`/`IN_KeyUp` (`:181`, `:217`).
- `+` bind releases always run, even in menus (`cl_keys.cpp:1462-1490`). `Key_SetCatcher` clears all key states on catcher change (`cl_keys.cpp:1533-1566`), so menu/console open sends `-forcewheel`. `CL_MapLoading` sets catcher 0 (`cl_main.cpp:184`); `CL_ClearState` wipes `cl` before every gamestate (`cl_main.cpp:220-226`). Focus loss does not clear keys (`sdl_input.cpp:1508-1512`).
- Cgame console commands only run when `cls.state == CA_ACTIVE` (`cl_cgame.cpp:1459-1465`), so a cgame-owned `-forcewheel` can be lost: the kbutton must live in the client.
- Exe→cgame call precedent: `CG_KEY_EVENT` (`code/client/vmachine.h:68`, called `cl_lightedit_keys.cpp:45`, handled `cg_main.cpp:219`).
- usercmd has no spare field for a vector (`q_shared.h:2429-2435`).

### Force selection and HUD
- Selectable set: `showPowers[MAX_SHOWPOWERS=18]` (`cg_main.cpp:3975-3998`, `cg_local.h:524`); names `showPowersName` (`cg_main.cpp:4001`). Validity `ForcePower_Valid(index)` (`cg_main.cpp:4066-4079`): known and level > 0.
- `CG_NextForcePower_f` (`cg_main.cpp:4086-4121`): guard `!cg.snap || in_camera`, `SetForcePowerTime()` (`:3960`), change `cg.forcepowerSelect`, play `cgs.media.selectSound2`. Game reads `showPowers[cg.forcepowerSelect]` directly (`bg_pmove.cpp:14574, 14623`). Saved via `gi_cg_forcepowerSelect` (`cg_main.cpp:2055, 2088`).
- HUD strip `CG_DrawForceSelect` (`cg_main.cpp:4171-4320`) uses `force_icons[]` (`cg_main.cpp:87`, registered `:2394`), `cgs.widthRatioCoef`, `cgi_SP_GetStringTextString` + `qhFontSmall`. Called from `CG_Draw2D` (`cg_draw.cpp:4235`) inside the health > 0 block; `CG_Draw2D` returns early for freecam (`:4123`), intermission, `in_camera` (`:4160`), misc camera, light edit (`:4174`).
- Tools: `CG_FillRect` (`cg_drawtools.cpp:70`), `CG_DrawPic` (`:100`), `CG_DrawRotatePic2` (`:140`); real clock `cgi_Milliseconds` (`cg_syscalls.cpp:55`). Cgame cvars `cvarTable` (`cg_main.cpp:453`); `CG_Init` `cg_main.cpp:2346`.

### Build
- Targets `SWGL_SP.${Architecture}` and `swglgame${Architecture}` (`CMakeLists.txt:172-173`) → `SWGL_SP.x86_64`, `swglgamex86_64`. Source lists explicit: client `code/CMakeLists.txt:141-143`; cgame/game `code/game/CMakeLists.txt:201-228`.

## Design

### State ownership
| Concern | Owner | Where |
|---|---|---|
| Button held (`in_forcewheel` kbutton) | client (exe) | `cl_input.cpp` |
| Stick/mouse vector, view freeze | client | `cl_input.cpp` + new `cl_forcewheel.cpp` |
| Time ramp (real time), wheel factor | client | `cl_forcewheel.cpp`, read by `Com_ModifyMsec` |
| May the wheel open (veto), slice choice, commit, drawing | cgame | new `cg_forcewheel.cpp` |

Each frame, top of `CL_CreateCmd`, the client calls `open = (VM_Call(CG_FORCE_WHEEL, (intptr_t)state, (intptr_t)(x*1000), (intptr_t)(y*1000)) == 1)` (normalised pointer vector, screen axes, y down). `state`: 0 = button released (commit if latched), 1 = held, 2 = cancel (close, no commit). The cgame returns 1 if the wheel is open this frame, 0 if not / vetoed / just closed. `== 1` because `VM_Call`/`vmMain` return -1 for no DLL / unknown command. The client uses `open` for the view freeze and the ramp target.

### Timescale ownership and priority
- The wheel never calls `Cvar_Set("timescale")`. `Com_ModifyMsec` computes `scale = (timescale != 0 ? timescale : 1)`, then if `!com_skippingcin && !com_fixedtime && scale <= 1`, `scale = min(scale, wheelFactor)`.
- `wheelFactor = 1 + (target - 1) * blend`, `target = cl_forceWheelTimescale` (0.2); `blend` moves 0↔1 over `cl_forceWheelRampTime` ms of real time.
- Rules:
  - Open during Force Speed/Rage: effective `min(speedTS, wheel)`. Player keeps speed compensation. On close, Force Speed's value returns at once.
  - Force Speed ends while open: speed code resets cvar to 1; wheel still holds 0.2; on close → 1.
  - Matrix: min of the two, both keep their own logic.
  - Cinematic skip (100): wheel factor ignored, cgame vetoes, blend snaps to 0.
  - Camera/cinematic/death/viewEntity/intermission/freecam/light edit: cgame vetoes, closes without commit; blend ramps out (cinematic snaps 0).
  - Menu/console/map load: catcher change sends `-forcewheel`; `CL_ClearState` resets wheel (blend 0).
- `Com_ModifyMsec` stores the used scale in `com_frameTimescale` (always `scale`, also with `com_fixedtime`, so a cvar of 0 or 1 gives 1 as today); `cl_cgame.cpp:1570` tests `com_frameTimescale == 1.0f` instead of `com_timescale`.
- Sub-millisecond frames: today `msec < 1` becomes 1 with fraction 0 (`common.cpp:1394-1398`), so at 1000 fps the wheel gives 1.0 and at 288 fps about 0.3. New rule, only while the wheel is involved: if `wheelFactor < 1.0f && scale < 1 && !com_skippingcin->integer && !com_fixedtime->integer && cl_newClock && cl_newClock->integer` and the scaled value < 1, return `msec = 0` and `fraction = scaled value`. Else keep the old clamp exactly (Force Speed or `timescale` alone: no change). `wheelFactor` is exactly 1.0f when blend is 0.
- 0-msec consumers (checked): `SV_Frame` adds 0 + fraction, `sv.timeResidual++` at >= 1 (`sv_main.cpp:517-525`), no game frame runs below `frameMsec`; `SV_GameFrameSlices` guards msec 0 (`sv_main.cpp:473`); `CL_Frame` sets `cls.frametime = cls.realFrametime = 0`, `cls.realtime++` at >= 1 (`cl_main.cpp:809-836`); `CL_SetCGameTime` keeps `serverTime >= oldServerTime` (`cl_cgame.cpp:1655-1660`); FX `AdjustTime(0)` freezes (`FxSystem.cpp:64`); the only `/ cg.frametime` is camera-only (`cg_camera.cpp:812`, vetoed); `frame_msec` for input is real and >= 1 (`cl_input.cpp:821-826`). Unsafe: usercmds. `cmd->serverTime = cl.serverTime` (`cl_input.cpp:742`); a command with the same `serverTime` as the last one gets `msec = 1` in `ClientThink` (`g_active.cpp:5365-5369`) and in `Pmove` (`bg_pmove.cpp:15452-15455`), one per client frame, so at 1000 fps the player moves at full speed. Guard: `CL_SendCmd` returns (no `CL_CreateNewCommands`, no packet) when `cls.frametime == 0 && cl.cmdNumber > 0 && cl.cmds[cl.cmdNumber & CMD_MASK].serverTime == cl.serverTime`. `cls.frametime` is never 0 outside the new path, so nothing else changes. Button presses survive (`wasPressed`), mouse deltas stay in `cl.mouseDx`.
- Limitation (iteration 1): `cls.frametime` is 0 on 0-msec frames, and the fraction adds only to `cls.realtime`, so keyboard/stick turning (`cl_input.cpp:396, 530`) stops while the wheel is open above about 1/(target ms) fps (200 fps at 0.2). The view is frozen for the stick; keyboard turning in the wheel is not needed.
- Accepted side effect for iteration 1: `g_timescale < 1` hacks do not fire during the wheel. Check pickup sound / step smoothing in game.

### Input path
- `CL_ForceWheel_Frame()` at top of `CL_CreateCmd`: `gate = cls.state == CA_ACTIVE && cls.cgameStarted && !Key_GetCatcher() && !CL_IsRunningInGameCinematic() && !Cvar_VariableIntegerValue("com_unfocused")`. If `cls.state != CA_ACTIVE || !cls.cgameStarted`, set `open = qfalse` and return (no call into a cgame that is not running; `CG_Init` resets the cgame side). If `in_forcewheel.active && !gate`, set `cancel`. `state = cancel ? 2 : (in_forcewheel.active ? 1 : 0)`. If `!open && (cancel || !gate)`, skip the call (nothing to close). Build vector, call export, store `open`. The `-forcewheel` handler sets `cancel` when `Cmd_Argv(2)` is "0" (forced release from `Key_ClearStates`, `cl_keys.cpp:1540`) or `Key_GetCatcher() != 0`; `+forcewheel` clears it. Reason: `CL_SendCmd` does not run while paused (`cl_input.cpp:998`), so the first frame after a menu would otherwise look like a release and commit.
- Stick: if `in_joystick`, `sx = joystickAxis[j_yaw_axis] / (32767*sensYaw)`, `sy = joystickAxis[j_pitch_axis] / (32767*sensPitch)`, with `sensYaw = Cvar_VariableValue("j_sens_yaw")` (static in sdl_input.cpp, no extern), signed so an inverted sensitivity does not mirror the pointer; skip the stick if `|sens| < 0.001`. Undo the look curve: `len' = pow(len, 1/clamp(Cvar_VariableValue("j_curve"),1,4))` (`j_curve` is also static, `sdl_input.cpp:46`), rescale; clamp length to 1. Pitch sign: SDL Y is positive down = screen down, no flip.
- Mouse fallback: while open, `CL_MouseMove` adds raw mx/my to an accumulator clamped to 150 counts and returns before touching the view. Hook point: right after `cl.mouseIndex ^= 1;` and the delta clear (`cl_input.cpp:626-628`), before `rate = ...` (`:630`). Reset on open. Stick wins when non-zero.
- View freeze: when open, `CL_JoystickMove` sets the locals `yaw = pitch = 0` (`cl_input.cpp:523, 526`) before the branches, and in the strafe branch skips `cl.viewangles[YAW] += anglespeed * right;` (`:548`). Forward/side movement stays. Keyboard turning stays.
- `CL_ForceWheel_TimeScale` target is open only if `open && !cancel && !Key_GetCatcher() && cls.state == CA_ACTIVE` (`open` is stale while paused).
- Ramp clock: the `msec` given to `Com_ModifyMsec` is `com_frameTime - lastTime` (`common.cpp:1510-1512`), real and unscaled, but unbounded after a load or hitch. `CL_ForceWheel_TimeScale` returns 1 if its cvars are not registered, clamps `realMsec` to 0-100, sets `blend = target` when ramp time is 0, else steps by `realMsec / rampTime`, and clamps `blend` to [0,1].
- `CL_ForceWheel_Reset` (from `CL_ClearState`): `open = 0`, `blend = 0`, mouse 0, `cancel = in_forcewheel.active` (a button held through a load stays closed until pressed again).

### Selection rules (cgame)
- Slices from `ForcePower_Valid(i)`, `i=0..17`. Slice `k` centred at `k*360/n` degrees clockwise from top.
- If `|v| >= cg_forceWheelDeadzone` (0.35): `a = atan2(x, -y)` in [0,2π), `k = floor((a + π/n)/(2π/n)) mod n`. Latches (last pointed slice stays). Initially none.
- State 0 while open: if latched, `cg.forcepowerSelect = idx`, `SetForcePowerTime()`, play `selectSound2`. Else nothing. State 2 or veto: close without commit.

### Drawing (cgame, 640x480 virtual)
- Fade alpha 0→1 over 100 ms (`cgi_Milliseconds`). Centre (320,240), R=125, x scaled by `cgs.widthRatioCoef`.
- `CG_FillRect` resets the colour to NULL: call `cgi_R_SetColor` before each `CG_DrawPic`.
- Disc: 2-px scanline `CG_FillRect` strips, colour (0,0,0,0.55·a). Icons on radius 95, size 32 (26 when n>12), dim 0.6 when not selected. Highlight: scanline disc r=24 (0.3,0.6,1,0.5·a) behind a 44 icon. Pointer: 6x6 dot at centre+v·R. Name of highlighted (else current) power at y=240+R+8, `qhFontSmall`. `cgi_R_SetColor(NULL)` at end.
- Hook `CG_ForceWheel_Draw()` after `CG_DrawForceSelect()` (`cg_draw.cpp:4235`).

### Commands and cvars
| Name | Side | Default | Flags | Meaning |
|---|---|---|---|---|
| `+forcewheel`/`-forcewheel` | client | – | cmd | hold wheel open |
| `cl_forceWheelTimescale` | client | 0.2 | ARCHIVE_ND | target factor, clamp 0.05–1 |
| `cl_forceWheelRampTime` | client | 150 | ARCHIVE_ND | ramp real ms, clamp 0–1000 |
| `cg_forceWheel` | cgame | 1 | ARCHIVE | 0 vetoes the wheel |
| `cg_forceWheelDeadzone` | cgame | 0.35 | ARCHIVE | pointer length to pick |

Test bind: `bind PAD0_LEFTSHOULDER +forcewheel`.

## Step-by-step changes per file
CRLF files, Edit tool only, ASD-STE100 comments of one or two lines.

1. `code/client/vmachine.h:70`: add a comma after `CG_GET_PREVIEW_WEAPON`, append `CG_FORCE_WHEEL` (comment: state 0/1/2, x, y).
2. `code/client/client.h`: declare `CL_ForceWheel_Init/Reset/Frame`, `qboolean CL_ForceWheel_Open(void)`, `qboolean CL_ForceWheel_MouseMove(float mx, float my)`, `void CL_ForceWheel_Release(qboolean forced)`, `extern kbutton_t in_forcewheel;`.
3. `code/client/cl_forcewheel.cpp` (new; add to `code/CMakeLists.txt` near `cl_input.cpp:141`): static state `{open, cancel, blend, mouse[2]}`, two cvars; Init registers cvars; Reset; Release (sets `cancel` when forced); Frame (gate, cancel latch, state, vector, `VM_Call(...) == 1`, open edge resets mouse); MouseMove; `float CL_ForceWheel_TimeScale(int realMsec)` (return 1 if cvars null; clamp `realMsec` 0-100; blend 0 if not CA_ACTIVE / skipping / in-game cinematic; target open only if `open && !cancel && !Key_GetCatcher()`; ramp time 0 = instant; clamp blend [0,1]; return factor, exactly 1.0f at blend 0).
4. `code/client/cl_input.cpp`: define `in_forcewheel` (`:61-66`) and `IN_ForceWheelDown` (`IN_KeyDown`, clear cancel) / `IN_ForceWheelUp` (`IN_KeyUp`, then `CL_ForceWheel_Release(Cmd_Argv(2)[0]=='0' || Key_GetCatcher())`); register `+/-forcewheel` next to `+useforce` (`:1052`); `CL_ForceWheel_Init()` end of `CL_InitInput`; `CL_ForceWheel_Frame()` top of `CL_CreateCmd`; `CL_MouseMove` after the delta clear (`:628`): `if (CL_ForceWheel_MouseMove(mx,my)) return;`; `CL_JoystickMove`: `yaw = pitch = 0` when open, skip strafe-branch yaw turn (`:548`); `CL_SendCmd` after the pause test (`:1000`): return when `cls.frametime == 0 && cl.cmdNumber > 0 && cl.cmds[cl.cmdNumber & CMD_MASK].serverTime == cl.serverTime` (0-msec frame, see Timescale).
5. `code/client/cl_main.cpp:220`: `CL_ForceWheel_Reset()` in `CL_ClearState`.
6. `code/qcommon/qcommon.h:748`: declare `CL_ForceWheel_TimeScale`, `extern float com_frameTimescale;`.
7. `code/qcommon/common.cpp`: define `com_frameTimescale`; in `Com_ModifyMsec` call `wheelFactor = CL_ForceWheel_TimeScale(msec)` first with real msec, compute `scale` as above, keep the floor/fraction maths, store `com_frameTimescale = scale` (also with fixedtime); 0-msec rule above only when `wheelFactor < 1.0f`, else the old `msec < 1` clamp unchanged (`extern cvar_t *cl_newClock`, null-checked). No stub: `common.cpp` is only in `SWGL_SP` (`code/CMakeLists.txt:183`) and already calls `CL_Frame`.
8. `code/client/cl_cgame.cpp:1570`: test `com_frameTimescale == 1.0f`.
9. `code/cgame/cg_forcewheel.cpp` (new; add to `code/game/CMakeLists.txt` near `cg_draw.cpp:201`): state `{open, latched, vx, vy, openTime}`; `int CG_ForceWheel_Update(int state, int x, int y)` with veto list in this order (`!cg_forceWheel`, `!cg.snap`, `!g_entities[0].client`, `!cg_draw2D.integer`, `cg.levelShot`, `in_camera`, `cg_skippingcin`, health <= 0, viewEntity in (0,ENTITYNUM_WORLD) (covers misc_camera: `CG_RenderingFromMiscCamera` is static and draws, `cg_draw.cpp:3706-3712`, do not call it), PM_INTERMISSION, `CG_FreeCam_Active()` (`cg_freecam.h:20`), `CG_LightEdit_Active()` (`cg_lightedit.h:11`), then no valid power: `ForcePower_Valid` dereferences `g_entities[0].client`, `cg_main.cpp:4068-4072`); `CG_ForceWheel_Draw`; `CG_ForceWheel_Reset`. Declare in `cg_local.h` near `:525` (plus `ForcePower_Valid`, `SetForcePowerTime` if missing).
10. `code/cgame/cg_main.cpp`: `vmMain` case `CG_FORCE_WHEEL: return CG_ForceWheel_Update((int)arg0, (int)arg1, (int)arg2);`; cvars + `cvarTable` rows + externs; `CG_ForceWheel_Reset()` in `CG_Init`.
11. `code/cgame/cg_draw.cpp:4235`: `CG_ForceWheel_Draw();` after `CG_DrawForceSelect();`.

No change in `code/game/`, `code/ui`, or the 3 protected files.

## Edge cases
| Case | Expected |
|---|---|
| No known powers | Nothing opens |
| Open, stick centred, release | No change, time back over 150 ms |
| Point, stick springs back, release | Latched slice selected |
| Open during Force Speed | 0.2, player faster than world; close → speed slow-mo |
| Force Speed ends while open | 0.2; close → 1.0 |
| Matrix while open | Slowest wins, no crash |
| Death while open | Closes, no selection |
| Camera/cinematic starts | Closes, no selection; skip works at full speed |
| ESC/console while open | Closes, no selection |
| Quick save/load while open | Normal speed after load |
| Alt-tab while open | Closes |
| `timescale 0.5` set | min(0.5, wheel); close keeps 0.5 |
| Keyboard bind | Mouse selects, view does not turn |
| `in_joystickUseAnalog 0` | Only mouse selects (limitation) |
| `cg_draw2D 0` | Nothing opens |
| `com_maxfps 1000` / 288 | Effective 0.2 (sub-1-ms rule), player slowed too (no 0-ms usercmds) |
| Force Speed alone at 1000 fps, wheel closed | Same as today (old clamp) |
| Button still held after menu/alt-tab | Stays closed until re-pressed |

## Build
```
cmake --build build --config Debug   --target SWGL_SP.x86_64 -- -m -v:minimal -nologo
cmake --build build --config Debug   --target swglgamex86_64 -- -m -v:minimal -nologo
cmake --build build --config Release --target SWGL_SP.x86_64 -- -m -v:minimal -nologo
cmake --build build --config Release --target swglgamex86_64 -- -m -v:minimal -nologo
```
Ship exe and DLL together (shared export enum).

## Manual test checklist (Release, `map mp/duel1`)
1. `bind PAD0_LEFTSHOULDER +forcewheel`; give all powers (`setforceall 3`).
2. Hold: smooth slow-down, disc appears, right stick does not turn view, left stick walks.
3. Highlight follows the stick in all 8 directions, including top.
4. Release on a slice: HUD strip shows new power, select sound; `+useforce` uses it.
5. Release without stick: no change.
6. Force Speed then wheel: speed slow-mo resumes after close; speed runs out while open: normal after close.
7. ESC / console while open: normal speed after resume.
8. Quick save while open, release, quick load: normal speed.
9. `kill` while open: wheel gone, no stuck slow-mo.
10. `timescale 0.5`, open/close: still 0.5.
11. Keyboard bind + mouse selection.
12. `cg_forceWheel 0`; `cl_forceWheelTimescale 0.5`; `cl_forceWheelRampTime 0`.
13. `in_joystickSwapSticks 1`: left stick drives the wheel.
14. `com_maxfps 1000`, wheel open, walk with the left stick: player and world both slow. Wheel closed, Force Speed: same as before the change.

## Deferred (iteration 2+)
- `cg_forceWheelActivate` (activate on release; rule for hold powers).
- Block attack/force buttons while open; cancel button.
- Wheel art, level pips, cost tint.
- Controls-menu entry and default gamepad bind.
- Wheel factor exposed to game for the `g_timescale < 1` hacks if needed.
- Raw joystick path, `in_joystickUseAnalog 0`.
- Sound effect during slow-mo.

## Open questions
1. Latch rule (keep last pointed slice) — assumed yes.
2. Player keeps Force Speed advantage inside the wheel — assumed yes.
3. 0.2 / 150 ms; mouse range as cvar?
4. Block in vehicles / emplaced guns? Not in iteration 1.
5. ~~Pitch-axis sign~~ resolved: no flip (SDL Y down = screen down).
6. ~~Sub-1-ms fix changes Force Speed~~ resolved: the 0-msec path runs only while the wheel factor is below 1; Force Speed alone keeps today's behaviour. Fixing Force Speed above ~200 fps is a separate decision (iteration 2+).
