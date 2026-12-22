# Review of force-wheel-plan.md (revision 1)

## Verdict
CHANGES REQUIRED. The architecture (client-owned button and ramp, factor fed into `Com_ModifyMsec`, cgame-owned veto/selection/draw) is sound. Six defects would ship real bugs: ESC/console commits a selection, sub-millisecond frames defeat the slow-down at high fps, a client compile error (static sensitivity cvars), an unguarded `VM_Call` return, an ambiguous mouse hook point, and an invisible wheel with `cg_draw2D 0`.

## Required changes

1. **Cancel must be distinct from release (ESC, console, pause, focus loss, cinematic).**
   Evidence: `Key_SetCatcher` -> `Key_ClearStates` calls `CL_KeyEvent(i, qfalse, 0)` (`cl_keys.cpp:1540`), which queues `-forcewheel <key> 0` (`cl_keys.cpp:1363-1365`). `CL_SendCmd` returns while paused (`cl_input.cpp:998`), so `CL_ForceWheel_Frame` does not run while the menu is up; the first frame after the menu closes sends `held=0` to a cgame that is still open, and the plan's rule "release while open: commit" selects the latched power. The same occurs for the console (gate `!Key_GetCatcher()` turns `held` to 0) and for alt-tab.
   Correction: `CL_ForceWheel_Frame` passes a state, not a bool: `0` released (commit if latched), `1` held, `2` cancel (close, no commit). The client sets a cancel latch when (a) `-forcewheel` arrives with time argument `0` (`Cmd_Argv(2)`) or with `Key_GetCatcher() != 0` at execution, or (b) the button is active but the gate fails (`cls.state`, catcher, in-game cinematic, `com_unfocused`). The latch stays until the next `+forcewheel` down. While latched, send `2`. `CL_ForceWheel_TimeScale` targets 0 when `!open || cancel || Key_GetCatcher() || cls.state != CA_ACTIVE`, because `open` is stale while paused.

2. **Sub-millisecond frames defeat the slow-down.**
   Evidence: `Com_ModifyMsec` clamps `msec < 1` to 1 and zeroes the fraction (`common.cpp:1394-1398`). With `com_maxfps` 1000 (`common.cpp:1482`, real msec 1) the wheel gives 1.0 (no slow-mo); at 288 fps (3-4 ms) it gives about 0.3 instead of 0.2. The user runs 288/1000 fps caps.
   Correction: in `Com_ModifyMsec`, when the scaled value is below 1, `scale < 1`, `!com_skippingcin`, `!com_fixedtime` and `cl_newClock->integer`, return `msec = 0` and keep `fraction` (the scaled value). The server (`sv_main.cpp:517-525`) and client (`cl_main.cpp:828-836`) already turn an accumulated fraction >= 1 into one ms. Zero-advance cgame frames already occur (`cl_cgame.cpp:1660-1661` clamps `serverTime` to `oldServerTime`); the only `/ cg.frametime` is camera-only (`cg_camera.cpp:812`, vetoed). Keep the old clamp otherwise. Side effect to report: Force Speed also slows correctly above ~200 fps after this change.

3. **`j_sens_yaw` / `j_sens_pitch` are `static` in `shared/sdl/sdl_input.cpp:52-53`.** The client cannot `extern` them (only `j_yaw_axis` etc. are global, `:55-64`, used in `cl_input.cpp:71-81`).
   Correction: read them with `Cvar_VariableValue("j_sens_yaw")` / `("j_sens_pitch")` (or `Cvar_Get` in `CL_ForceWheel_Init` with the same defaults "0.2" and `CVAR_ARCHIVE_ND`). Divide by the signed value, not `|sens|`, so a negative sensitivity does not mirror the pointer. Guard `|sens| < 0.001`.

4. **Guard the `VM_Call` return and cast the arguments.**
   Evidence: `VM_Call` returns -1 without an entry point (`vmachine.cpp:47`) and `vmMain` returns -1 for an unknown command (`cg_main.cpp:222`): an older DLL makes `open` true forever (permanent slow-mo). Variadic `int` arguments are read as `intptr_t` (`vmachine.cpp:41-43`).
   Correction: `open = ( VM_Call( CG_FORCE_WHEEL, (intptr_t)state, (intptr_t)x, (intptr_t)y ) == 1 );` like `cl_lightedit_keys.cpp:45`; in `vmMain`, `return CG_ForceWheel_Update( (int)arg0, (int)arg1, (int)arg2 );`.

5. **Exact `CL_MouseMove` hook point.** "After filter" is ambiguous. The hook must be after `cl.mouseIndex ^= 1; cl.mouseDx/Dy[cl.mouseIndex] = 0;` (`cl_input.cpp:626-628`) so deltas are consumed, and before the sensitivity/acceleration maths (`:630`), so the accumulator gets raw counts. Placed before the swap, the same delta is re-added every frame.

6. **Veto when `cg_draw2D 0` or `cg.levelShot`.** `CG_Draw2D` returns before the hook in both cases (`cg_draw.cpp:4112-4120`): the wheel would slow time with nothing on screen. Add both to the veto list in step 9.

7. **Freeze points in `CL_JoystickMove`, exact form.** Zero the local `yaw` and `pitch` (`cl_input.cpp:523, 526`) when open, before the branches. That covers both `cl_mYawOverride` paths and the strafe `rightmove` from the yaw stick (`:549`). In the strafe branch also skip `cl.viewangles[YAW] += anglespeed * right;` (`:548`), which turns the view from the move stick.

8. **Command registration location.** `IN_KeyDown` / `IN_KeyUp` are not declared in `client.h` (defined `cl_input.cpp:181, 217`). Define `in_forcewheel`, the two wrappers, and their `Cmd_AddCommand` in `cl_input.cpp` next to `+useforce` (`:1052`); `cl_forcewheel.cpp` reads `in_forcewheel` through `client.h`. The `-forcewheel` wrapper also sets the cancel latch (change 1). `com_unfocused` is declared in `shared/sys/sys_public.h:77`, not `qcommon.h`: include it or use `Cvar_VariableIntegerValue("com_unfocused")`.

9. **Remove the stub note (step 7).** `common.cpp` is compiled only into `SWGL_SP` (`code/CMakeLists.txt:183`); it already calls `CL_Init` / `CL_Frame` directly (`common.cpp:1253, 1556`). No dedicated or null-client SP target exists. No stub.

## Recommended changes
- Step 1: `CG_GET_PREVIEW_WEAPON` has no trailing comma (`vmachine.h:70`); add it.
- Pointer magnitude is curved: `deflection^j_curve` (`sdl_input.cpp:938-944`) after the look dead-zone remap (`:772-790`). Deadzone 0.35 needs about 47 % physical tilt at `j_curve 1.4`. Undo it: `len' = pow(len, 1/clamp(j_curve,1,4))`, rescale the vector. `j_lookAccel` boost up to 5x (`:953`) is handled by the length clamp.
- Pitch sign: SDL Y is positive down and `j_pitch` is positive (look down), so `cl.joystickAxis[j_pitch_axis]` is already screen-down. No flip. Close open question 5.
- `CG_FillRect` resets the colour to NULL (`cg_drawtools.cpp:73`): call `cgi_R_SetColor` before each `CG_DrawPic`.
- Mention in the plan: `cls.frametime` is scaled, so keyboard turning (`CL_AdjustAngles`) and stick turning slow down with the wheel; pre-existing with Force Speed.

## Timescale audit (point 2): no other msec-scaling site
`Com_ModifyMsec` is the only scaler (`common.cpp:1372`, single caller `:1516`). Sites that read the cvar:
| Site | Effect during wheel | Class |
|---|---|---|
| `cl_cgame.cpp:1570` drift | plan switches to `com_frameTimescale` | covered |
| `cl_cin.cpp:1202,1275,1433-1445` RoQ timing | wheel vetoed in cinematics | acceptable |
| `cg_view.cpp:563,667` camera damp `1/cg_timescale` | 3rd-person camera lags in game time (consistent slow-mo) | acceptable |
| `cg_view.cpp:2194` zoom speed | zoom slower | acceptable |
| `cg_players.cpp:1911, 5337, 9421`, `NPC_utils.cpp:236`, `bg_pmove`, `bg_panimate.cpp:4660` | compensation only with FP_SPEED/RAGE or cvar < 1; not triggered by wheel | acceptable (intended) |
| `wp_saber.cpp` weaponTime `* g_timescale` (8662 ...) | only in speed paths | acceptable |
| `g_combat.cpp:897` Matrix refuses if cvar != 1 | Matrix can start during wheel; min() rule covers | acceptable |
| `wp_saber.cpp:4979`, `g_items.cpp:1097`, `cg_event.cpp:389` | do not fire during wheel | accepted in plan |
| Sound | no pitch change (same as Force Speed) | acceptable |
| `tr_ghoul2_phys.cpp:2191` dt from `refdef.time` | small/zero dt handled (`dt < 0` stale; 0 ok) | acceptable |
| Force Speed duration (`level.time`) | lasts longer in real time while wheel open | acceptable |

## Confirmed points
- All Findings file:line references checked; only small offsets (<= 5 lines), none wrong.
- Writers of `timescale` list is complete (grep of `"timescale"` in game/cgame/client/server).
- `cls.frametime` scaled (`cl_main.cpp:813`), `frame_msec` real (`cl_input.cpp:821`).
- `CL_ClearState` wipes `cl` (`cl_main.cpp:220-226`); `CL_MapLoading` sets catcher 0 (`:184`).
- `+` releases run under a catcher (`cl_keys.cpp:1346-1366`); cgame commands need CA_ACTIVE (`cl_cgame.cpp:1457-1463`): kbutton in the client is right.
- VM dispatch: fixed 8 args, appending an enum value is safe; exe and DLL must ship together.
- `ForcePower_Valid` / `SetForcePowerTime` / `showPowers` / `selectSound2` semantics match; writing `cg.forcepowerSelect` is all the game reads (`bg_pmove.cpp:14574, 14621`); save uses `gi_cg_forcepowerSelect` (`cg_main.cpp:2055, 2088, 2150`). Nothing else to update.
- `showPowers`, `showPowersName`, `force_icons` already extern in `cg_local.h:525-527`; `ForcePower_Valid` and `SetForcePowerTime` are not: declare them.
- `CG_Draw2D` hook at `cg_draw.cpp:4235` is inside `health > 0` and after the freecam/intermission/in_camera/misc-camera/light-edit returns.
- No other view-turn path from the stick (no gyro; `in_joystickUseAnalog 0` sends keys bound to keyboard turning, accepted limitation).

# Second review (revision 2 -> revision 3)

## Verdict
APPROVED after the revision 3 edits in force-wheel-plan.md. Revision 2 was correct on all nine first-review points except one gap that the scope change exposed: 0-msec frames create 0-ms usercmds that the game runs as 1 ms.

## Revision 2 changes checked
| Change | Result | Evidence |
|---|---|---|
| State 0/1/2 + cancel latch | Correct. `Key_ClearStates` queues `-forcewheel <key> 0` after the catcher is set, so `Cmd_Argv(2)=="0"` and `Key_GetCatcher()` both hold at execution | `cl_keys.cpp:1356-1365, 1533-1566` |
| Sub-1-ms 0 msec + fraction | Correct maths, but needed a usercmd guard (finding 1) and the wheel-only scope (finding 2) | `common.cpp:1371-1414`, `sv_main.cpp:517-525`, `cl_main.cpp:809-836` |
| `j_sens_yaw/pitch` by name | Correct; `j_curve` is static too (finding 4) | `sdl_input.cpp:46, 52-53, 656, 669-670` |
| `VM_Call(...) == 1`, casts | Correct | `vmachine.cpp:34-48`, `cg_main.cpp:219-222` |
| Mouse hook after `mouseIndex ^= 1` | Correct, before `rate` | `cl_input.cpp:626-630` |
| Veto `cg_draw2D`, `cg.levelShot` | Correct | `cg_draw.cpp:4112-4120` |
| Freeze `yaw = pitch = 0`, skip `:548` | Correct | `cl_input.cpp:523, 526, 548` |
| Commands in cl_input.cpp, no stub | Correct | `cl_input.cpp:181, 217, 1052`; `IN_KeyUp` returns early on a non-matching key, harmless |
| `com_unfocused` by name | Correct | `sys_main.cpp:171` |

## Findings (applied in revision 3)
1. **0-ms usercmds run as 1 ms (player not slowed at high fps).** `cmd->serverTime = cl.serverTime` (`cl_input.cpp:742`); on a 0-msec frame `cls.realtime` does not move, so the new command repeats the last `serverTime`. `ClientThink` clamps `msec < 1` to 1 (`g_active.cpp:5365-5369`), `Pmove` too (`bg_pmove.cpp:15452-15455`); SP runs one `ClientThink` per command per client frame (`sv_client.cpp:518-520`, loopback sends every frame `cl_input.cpp:867`). At 1000 fps and 0.2 about 800 extra 1-ms moves per second: the player moves at full speed in a slowed world. Fix: `CL_SendCmd` returns when `cls.frametime == 0` and `cl.serverTime` equals the last command's `serverTime`. `cls.frametime` is never 0 outside the new path (old clamp), so no behaviour change otherwise.
2. **Scope: 0-msec path only while `wheelFactor < 1`.** Applied. With blend 0 the factor is exactly 1.0f and the old clamp runs: Force Speed / `timescale` output is identical to today. `com_frameTimescale` = `scale` also with `com_fixedtime`, so the drift test at `cl_cgame.cpp:1570` keeps its old result. Open question 6 closed.
3. **Other 0-msec consumers are safe:** `SV_GameFrameSlices` guards 0 (`sv_main.cpp:473`); no game frame below `frameMsec`; `CL_SetCGameTime` clamps backward time (`cl_cgame.cpp:1655-1660`); FX freezes on 0 (`FxSystem.cpp:64`); `/ cg.frametime` only in the camera (`cg_camera.cpp:812`, vetoed); `frame_msec` real and >= 1 (`cl_input.cpp:821-826`). Known limitation noted: keyboard turning stops while open above ~200 fps (`cls.frametime` 0, `cl_input.cpp:396, 530`).
4. **`j_curve` is static** (`sdl_input.cpp:46`): read by name, else compile error.
5. **Ramp clock:** real msec is `com_frameTime - lastTime` (`common.cpp:1510-1512`), unscaled but unbounded after a load. Added: clamp 0-100, ramp time 0 = instant (division by 0), blend clamp [0,1], null-cvar guard.
6. **Export call into a stopped cgame:** the revision 2 skip rule still called `VM_Call(state 2)` every frame while the latch was set and `cls.state != CA_ACTIVE`. Now: no call unless `CA_ACTIVE && cgameStarted`; skip when `!open && (cancel || !gate)`. `Reset` keeps `cancel` if the button is still held across a load.
7. **Veto order / compile:** `ForcePower_Valid` dereferences `g_entities[0].client` (`cg_main.cpp:4068-4072`): test `cg.snap` and the client first. `CG_RenderingFromMiscCamera` is `static` and draws (`cg_draw.cpp:3706`): not usable; the viewEntity veto covers misc_camera. Use `CG_FreeCam_Active` (`cg_freecam.h:20`), `CG_LightEdit_Active` (`cg_lightedit.h:11`).
