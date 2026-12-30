# All-range mechanics integration

Status: opt-in desktop flight prototype with software chase views; **not a
combat arena or an advertised campaign capability**. Original and EX rail gameplay do not call this core.
The G04/M3 acceptance item remains open.

## Existing runtime boundaries

The source audit found no existing all-range or walker flight adapter. EX's
second player is an independent native actor inside the existing rail world.
`GameSimulation::tick` runs native `UPDATE_OBJECTS_L`, restores map state, then
executes object strategies. `calculate_view` builds the native camera matrices
from cartridge RAM. Culling can remove objects behind that camera. Overwriting
ship coordinates after strategies would leave projectile direction, collisions,
map distance, camera and offscreen lifetime inconsistent.

Use a separate opt-in arena simulation adapter with explicit ownership of those
systems. Do not relabel the existing native rail movement as all-range support.
Campaign validation must continue rejecting unimplemented all-range/walker
requirements until the complete adapter exists.

## Implemented movement foundation

`AllRangeFlight` owns two independent pilot states and consumes one control pair
per 20 Hz simulation tick. It reuses the runtime's `TrigTables`; movement uses
integer Q8 coordinates and widened arithmetic. Rendering never changes it.
Zero yaw faces +Z, increasing yaw turns toward +X, and negative Y is up.
Pitch is bounded to +/-45 degrees; neutral input levels pitch and bank.

Prototype tuning: cruise 24, brake 12 and boost 40 world units/tick, with speed
changing by two units/tick. Forty energy units drain by two per boosted tick
and recover by one otherwise. Holding boost through exhaustion gives intermittent
boost as energy becomes available. Simultaneous boost/brake cancels both.
This is new prototype tuning, not a claim of SF2 physics fidelity.

The square arena bounds are 64..8192 units from center with height 256..8192.
Wall contact clamps the crossed coordinate and reflects the heading; ceiling
and floor reflect pitch. No partner teleport or shared-camera tether is used.
An inactive pilot stays frozen. A disconnected active pilot cruises neutrally;
session pause remains available to the owner. Death, respawn and reconnection
policy still require integration with the playable arena.

State restoration validates all pilots before committing. No binary save format
is defined here: the arena adapter must add a versioned, bounded save section
and reject incompatible configuration/content. Raw structs are not save data.

## Implemented view foundation

`prepare_all_range_view` takes one pilot and a shared immutable actor list. It
constructs an independent chase camera, transforms each actor from world space,
and sorts far-to-near with stable actor ID ties. It never removes actors because
they are behind one pilot, changes flight state, or advances native strategies.
The renderer clips geometry against each camera independently. Shape geometry
and materials are reused through the existing `SoftwareRenderer`.

The prototype camera sits 420 units behind and 48 units above its pilot in the
pilot's pitch/yaw frame. Ship bank does not roll the camera. Camera basis vectors
are normalized from the existing cartridge trigonometry and remain orthogonal
at interpolated angles. Each view has a separate 224x192 framebuffer. The capture
test composes them side by side. The desktop prototype uses the same views with
pilot labels and boost readouts.
Actor shape pointers are borrowed for preparation/drawing and must stay alive.
The current path uses painter sorting, not a new depth buffer or GPU renderer.

`starfox_all_range_view_tests [ASSETS.BIN OUTPUT_DIRECTORY]` runs without a
window or audio. With an existing user asset bundle it additionally renders
the native EX Arwing with both pilots turning independently and captures ticks
0, 40, 80 and 140. These use a diagnostic palette and simple authored landmarks,
not finished scenery. Native ship framing is checked at neutral/full bank.
Asset-free tests verify opposing-camera visibility, camera basis and chase
offset, actor-order stability, target isolation and no simulation mutation.

## Desktop flight prototype

Run the built game with an existing user asset companion:

```powershell
starfox_pc.exe --arena "E:\NativePorts\StarFoxSNES\game\Starfox-Assets.BIN"
```

This opens two live chase views over an authored wire grid. It uses the native
EX ship and font with a diagnostic palette. There is no combat, collision with
scenery, mission objective or campaign integration yet. Audio is not initialized.
The mode bypasses ordinary settings/save loading and leaves Original untouched.

| Action | Player 1 keyboard | Player 2 keyboard | Each gamepad |
| --- | --- | --- | --- |
| Steer / pitch | Arrow keys | WASD | Left stick or D-pad |
| Boost | Z | Left Shift | South face button |
| Brake | X | Left Ctrl | West face button |
| Pause | P | P | Start |
| Exit | Escape | Escape | Window close |

The first two detected gamepads occupy independent slots and override the
corresponding keyboard controls while connected. Removal releases that slot to
keyboard; a newly connected pad fills the first free slot. Focus loss pauses a
visible window. Physical-controller handling still needs direct validation.

Presentation defaults to 60 FPS (`--fps 20..480`); simulation stays at 20 Hz.
`--record FILE` writes tick-indexed button masks. `--replay FILE` accepts only
the `ALL_RANGE_V1` recording identity and matching asset manifest. The replay
defines the finite tick count unless `--ticks` requests a shorter prefix.
Existing recording and capture files are not overwritten. There is no save-file
format yet; recordings reproduce input from the standard initial arena state.
Recording ends after 100,000 ticks to stay within the replay format's limit.

For automation, `--hidden --ticks N` runs without a visible window. Finite runs
use a synthetic presentation clock and run unpaced. `--stalls` and
`--pause-at-frame N --pause-frames N` inject bounded timing cases, while
`--capture FILE.bmp` saves the final composed frame. These test options do not
claim measured wall-clock performance. Hidden runs must have a finite limit.
`tools/fork-arena-runtime.py --exe EXE --assets BIN --output NEW_DIRECTORY`
compares final state and captures at 30/60/120 FPS, with stalls/pause, checks
record/replay and rejects a rail-stage replay. It disables physical-controller
drivers for deterministic tests and starts all children with hidden consoles.

## Integration order and acceptance

1. Add an opt-in arena configuration and select it only for compatible Enhanced
   packs. Stage transitions initialize/release all arena state explicitly.
2. Provide a stable world coordinate system and actor identities. Disable rail
   distance progression and behind-camera destruction only for arena-owned
   actors. Preserve native rail behavior and lifetime rules elsewhere.
3. Integrate the chase views with split-screen local co-op. A shared camera does
   not support independently turning pilots reliably. Validate projection, HUD,
   culling and software/GPU rendering separately for both views; this is a
   design decision; the software desktop prototype exists, while GPU and full
   combat HUD integration remain open.
4. Add player-owned projectiles, collisions, damage, target selection and an
   original arena boss using the same world coordinates. Prove both players
   contribute damage and can survive, die and rejoin without actor aliasing.
5. Integrate replay, versioned saves, pause, controller hotplug, mission clear
   and transitions. Compare identical input at 30/60/120/240 FPS plus stalls.
6. Produce a playable arena pack with native/user-provided visual assets and
   original encounter content. Run hidden silent software/GPU checks, then
   record the remaining human handling/readability review explicitly.
7. Implement walker movement/transformation as a separate tested mode, then
   bridge flight and walker state without resetting player identity or health.

The asset-free core tests cover cardinal directions, pilot independence,
disconnect/pause/inactive behavior, boost/brake, corner reflection, long bounded
movement, rejected restores and restored continuation. Five presentation rates
and batched catch-up must yield identical final state. These movement tests do
not prove collision, combat, campaign or save-file integration. The separate
view tests exercise software model rendering; GPU, combat HUD and campaign
integration remain open. Desktop replay tests cover the opt-in flight window.
