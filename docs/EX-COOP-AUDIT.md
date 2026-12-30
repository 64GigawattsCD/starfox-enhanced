# EX co-op audit

Status: native and desktop stage/boss clears, four-rate replay, pause/stalls,
effects-on comparison and virtual hotplug passed. Human whole-route testing and
other campaign integrations remain pending.

## What the inherited port already implements

- `GameSimulation::set_secondary_inputs` accepts four secondary input streams.
- `write_input` forwards player two to CONT1/CONTL1/TRIG1/JOY2L and all five
  players to CON1–CON5. NUMPLAYERS=1 with MULTITAPMODE enabled deliberately
  mirrors player one; that is not independent two-player co-op.
- `RuntimeInput` supports separate gamepads and keyboard-as-player-two.
- Existing simulation tests cover controller registers and previous-input
  state, but those checks alone do not prove ship movement or boss completion.
- The native two-player HUD has its own activation, damage and player-one-dead
  fields exposed through `MeterState`.

## Native EX mechanics to reuse

Reference revision: `Sunlitspace542/star-fox-ex`
`b5e2d837a15a72a532cd019bfe332b7a4b660924`, the installed source-data pin.
Only selected gameplay source files were inspected; no additional soundtrack
or ROM inputs were fetched. Reference copies are ignored under `local/`.

- `GSTRATS.ASM` waits for PLAYERTWOREADY, then calls
  `ACTIVATESECONDPLAYER_L` at a normal player-control point.
- `GSTRATS2.ASM` contains that activation routine. It selects the shared
  two-player camera, disables background tilt/scroll, and creates the second
  human ship. CPU helper/eraser modes are separate branches controlled by
  PLAYERTWOCPUACTIVATED.
- MULTITAPMODE can create 2–5 human ships according to NUMPLAYERS; its
  NUMPLAYERS=1 convenience mode is a separate behavior.
- `GASTRATS.ASM` contains TWOPLAYER_ISTRAT/TWOPLAYER_STRAT and the second
  player's collision/death routines. PLAYPTTWO identifies its native object.
  It follows the common forward progression and reads its own steering/fire
  buttons. Native Y2 fires; native A2 controls its bomb behavior.
- Player two has a separate object HP field, LIVESTWO, bomb counters and
  revive delay. Death decrements its lives, hides/disables collision on the
  ship, and schedules a 60-tick respawn while lives remain. Exhaustion removes
  the ship; the source also handles the both-dead path.
- PSTRATS.ASM includes player-one behavior when the second player is active.
  Shared-camera and player-one-death transitions need direct validation.
- SINGDOUB is a laser/configuration field. It is not the two-player enable
  switch and must not be used as one by host-side co-op code.
- LEVEL1_1 calls MAP1_1B, whose first boss is BOSS7 (the launcher/hatch boss).
  GB3STRAT.ASM gives the hatch and launchers separate damage windows, a shield,
  and a later body phase. MAP1_1B can continue into MAP2_1B after that boss.
  First-boss damage or defeat alone must not be reported as a full stage clear.

## Verification sequence

1. Build the complete desktop runtime and the no-window `starfox_ex_coop_check`.
2. Read the existing local Starfox-Assets.BIN in memory. Enable the native human
   mode and let the source spawn the second ship; do not substitute a fake actor.
3. Observe distinct handles/positions under opposing input. Verify independent
   firing, collision/health, death and respawn. Treat object-pointer recycling
   carefully when checking whether a player is still present.
4. Complete LEVEL1_1 and its authored boss through normal damage/progression.
   Do not count God Mode, forced boss HP, or a synthetic LEVELFINISHED write as
   a normal stage-clear result.
5. Replay the same tick-indexed inputs at different presentation rates, then
   run hidden/silent renderer and virtual-controller integration checks.

The probe defaults to observational mode. Use `--require-clear` for assertions
covering living players, distinct controls, steering movement by each ship,
boss defeat and stage results. `--record PATH` records exact tick-indexed
button masks; `--replay PATH` binds playback to the map and asset manifest.
The successful LEVEL1_1 run cleared at tick 5,874 and replayed identically at
30/60/120/240 FPS. See FORK-RUNTIME-VALIDATION.md for the receipt and limitations.

For this slice, retain EX's shared camera, separate HP/lives and native respawn.
An individual death continues the current encounter after the native revive
delay; it does not rewind both players or create a new shared checkpoint. The
clear finished with P1=3 lives and P2=4. Earlier ordinary-input probes also
observed P2 HP falling to zero, a life decrement and HP restored on respawn.
No new checkpoint or both-exhausted policy is claimed as implemented here.

## Validated host input change

The inherited desktop hotplug handler closed every controller and reopened a
compact list. Losing the first controller could therefore promote the second
controller to player one. EX now refreshes controllers by existing SDL device
identity, retains empty slots ahead of connected players, and fills available
slots on reconnect. Original keeps its existing device-selection behavior.
The virtual-controller test covers P1 removal while P2 holds a button, P1
replacement with a new device ID, P2 removal, and removal of all devices.
The complete runtime-input suite passed on 2026-12-30 with virtual controllers.
See FORK-RUNTIME-VALIDATION.md. This does not establish physical-controller or
whole-stage co-op acceptance.
