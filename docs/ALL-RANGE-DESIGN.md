# All-range mechanics integration

Status: opt-in desktop flight and sentry-combat prototype with software/GPU chase
views; the explicit `arena-sentry` campaign adapter uses this encounter. Original
and ordinary EX rail gameplay do not call this core.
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
session pause remains available to the owner. The desktop adapter supplies
keyboard fallback, while sentry combat supplies death and respawn rules below.

State restoration validates all pilots before committing. The desktop now has
a [versioned bounded checkpoint format](ARENA-SAVE-FORMAT.md), with mode, rules
and content checks. The arena-sentry campaign adapter now owns mission entry,
layout validation, checkpoints and handoff to native stages.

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
EX ship and font with a diagnostic palette. Add `--boss` for the original sentry
encounter described below. Optional terrain and interior solids provide scenery
collision; authored arena-sentry missions use the campaign adapter. Audio is not
initialized in the standalone arena.
The mode bypasses ordinary settings/save loading and leaves Original untouched.

Add `--gpu` to run model transform, clipping and rasterization through the
existing GPU scene pipeline. Each pilot owns a separate scene and target; the
same prepared camera poses and ordered actors feed either renderer. This first
integration reads back each completed view for the existing HUD and split-screen
composition. It is not a zero-readback presentation path or a lighting-effects
implementation. GPU failure is explicit, with no silent software fallback.
The default remains software, and builds without SDL GPU support reject the flag.

| Action | Player 1 keyboard | Player 2 keyboard | Each gamepad |
| --- | --- | --- | --- |
| Steer / pitch | Arrow keys | WASD | Left stick or D-pad |
| Boost | Z | Left Shift | South face button |
| Brake | X | Left Ctrl | West face button |
| Fire (`--boss`) | C | Space | Right trigger or east face button |
| Transform flight/walker | V | F | North face button |
| Pause | P | P | Start |
| Retry after clear/defeat (live boss mode) | R | R | Start |
| Exit | Escape | Escape | Window close |

The first two detected gamepads occupy independent slots and override the
corresponding keyboard controls while connected. Removal releases that slot to
keyboard; a newly connected pad fills the first free slot. Focus loss pauses a
visible window. Controller slots now share the tested `ArenaInput` owner: removal
clears only that pilot's history, while a held Start on connection is suppressed
until a fresh press. This prevents disconnecting one pad from toggling pause via
the partner's held button. Physical-controller handling still needs direct validation.

`starfox_arena_input_tests` uses SDL virtual gamepads through the same owner and
sampling code as the desktop. It covers distinct axes/buttons, keyboard fallback,
dead zones, D-pad/trigger fire, duplicate/full-slot rejection, simultaneous and
held Start, disconnect-before-event fallback, replacement and stable partner
identity. Those sampled controls also drive two-pilot sentry damage/clear. The
test initializes gamepads only, disables physical backends, and opens no window
or audio device. It is registered in the full runtime CTest suite, separately
from the asset-free baseline that does not depend on SDL.

Fire transitions are now retained until a simulation tick consumes them. SDL
button/trigger events and keyboard fire events preserve even a press/release in
one host event batch. Released taps coalesce into one pending fire input per
pilot; held fire keeps its normal cadence. Direction/boost/brake still use the
latest held state. A catch-up batch consumes a pending tap only once, and weapon
cooldowns still apply. Pausing clears pending taps; disconnect/reassignment
clears only the affected pilot's tap. The desktop records the consumed tick
mask, so playback reproduces the same firing decision without changing the
existing recording format. The virtual-controller tests cover short taps,
trigger pulls, keyboard priority, single consumption, held fire and cancellation.

Presentation defaults to 60 FPS (`--fps 20..480`); simulation stays at 20 Hz.
`--record FILE` writes tick-indexed button masks. `--replay FILE` accepts only
the `ALL_RANGE_V1` recording identity and matching asset manifest. The replay
defines the finite tick count unless `--ticks` requests a shorter prefix.
Existing recording and capture files are not overwritten. Recordings reproduce
input from the standard initial arena state; `--load FILE` can resume using the
same full replay, skipping its already-consumed prefix. `--ticks` is an absolute
ending tick. Loaded sessions cannot record. `--save NEW_FILE` writes a versioned
checkpoint on normal exit; live loads begin paused. See the
[checkpoint contract](ARENA-SAVE-FORMAT.md) for compatibility and validation.
Recording ends after 100,000 ticks to stay within the replay format's limit.

## Walker transformation prototype

Each arena pilot can independently land, walk and take off without resetting
health, reserves, weapon cooldown, shot ownership or partner state. A fresh
transform press starts landing or takeoff; holding it does not toggle repeatedly.
During the transition, horizontal motion stops and altitude approaches the
flat-floor standing height (-24) or takeoff height (-128) at 16 units/tick.
Transition input cannot reverse an in-progress transformation. Pause freezes
the transition, and an inactive pilot cannot transform. Combat remains active
during landing/takeoff; the existing respawn returns a defeated pilot in flight.

On the ground, up/down move forward/reverse at eight units/tick, with two-unit
acceleration; left/right turn at 1024 angle units/tick. Boost while moving forward
dashes at 16 units/tick using the existing energy reserve. Brake plants the feet
immediately and changes up/down into vertical weapon aiming, bounded to 45
degrees. Aim remains set when released. Ground movement clamps at arena walls
without reflecting yaw. Disconnected walkers decelerate to rest rather than
cruising; no input or movement is transferred to the partner.

The shared scene uses an original articulated geometric walker and mode labels.
The torso stays level, legs swing and lift during forward/reverse movement, and
the gun barrel follows the weapon's vertical aim. P1 uses blue accents and P2
green. Geometry is derived from the saved tick, speed and aim without a separate
animation clock, so pause and checkpoint continuation retain the same pose.
Idle pilots stop stepping. Terrain height/collision and smooth pose interpolation
are now integrated as described below. Transformation now folds/retracts the
flight shell while the walker body and legs deploy. Normal transformation
boundaries also interpolate; stationary turns now use independent counter-stepping
feet with interpolated start/stop poses. This is new
prototype tuning inspired by the requested mechanic, not an SF2 physics port.
The standalone bindings above and arena campaign SNES A input select transform.
Native rail missions retain their existing A-button behavior. Checkpoints retain
vehicle mode and held-transform history through the version-2 extension.

`tools/fork-walker-runtime.py` runs the two-ground-pilot sentry fight at
30/60/120/240 FPS, with pause/stalls, software/GPU geometry, mid-fight save/resume,
and return to flight. It uses hidden windows and dummy audio. Walker integration
does not close the full M3 mechanics, terrain, controller or campaign-content gates.
Add `--motion` to exercise forward/dash and reverse/turn articulation, with
the same renderer, timing and save/resume comparisons. The motion case ends
at tick 122 so its final capture includes a non-neutral stride pose.

`tools/fork-arena-lifecycle.py --walker --exe EXE --assets BIN --output NEW_DIRECTORY`
lands one pilot while the partner keeps flying. Input-only sentry attacks kill
P1 at tick 374 or P2 at 394; each returns in flight exactly 60 ticks later with
100 HP and one remaining reserve. The other pilot stays active. Version-2 saves
at ticks 379/399 preserve the disabled walker and live partner, and resume to
identical final events, state and image at tick 600. P1 also matches at 120 FPS
with pause/stalls. Core tests verify no disabled-pilot movement during the whole
death delay and exact restored continuation for either slot. These receipts
cover software rendering. The later walker-gpu-lifecycle/receipt.json checks
both natural deaths/respawns on raised terrain through GPU geometry at 30 FPS.
P1 goes down/returns at 375/435 and P2 at 395/455; both final saves and images
match the software terrain receipts exactly. Captures show the partner active
through each death and return to flight. Physical handling remains a separate
acceptance check.

## Sentry combat prototype

`starfox_pc --arena ASSETS.BIN --boss` starts both pilots approaching an original
stationary crystal sentry. Its simple mesh is authored in the host code, not
borrowed from another game's boss. It has 240 HP. At half health it changes from
single aimed shots every 20 ticks to three-shot fans every 12 ticks. The current
encounter is a short mechanics demonstration, not calibrated campaign difficulty.

Player fire has independent four-tick cooldowns, 100-unit/tick shots and ten
damage per hit. Sentry shots travel at 40 units/tick and deal 12 damage; touching
the sentry deals 20. Swept fixed-point collision handles projectiles crossing
targets between ticks and moving pilot targets. Friendly shots do not hit the
partner. The 128-slot projectile pool is bounded and shared by both teams.

Each pilot starts with 100 HP and two respawn reserves. Damage grants ten ticks
of invulnerability. Death disables only that pilot for 60 ticks before respawn,
consuming a reserve. Exhausting both pilots' reserves produces TEAM DOWN; boss
defeat removes outstanding shots and produces ARENA CLEAR. Flight can continue
after the outcome, while combat stops. HUD shows each pilot's HP/reserves and the
shared sentry health. Boss and projectile art remain diagnostic, without audio.

Live, unrecorded boss sessions offer R or a fresh Start press after either
outcome to retry. This restores both pilots, reserves, shots, timers and boss
state while keeping controller slots. Recordings remain single-attempt streams.

Combat snapshots include owned shots, timers, damage contributions, health and
the flight state. Restoration validates ranges and outcome/accounting consistency
before committing. The desktop checkpoint codec serializes these fields
explicitly and reuses that validation before restoring them.
Combat recordings use `ALL_RANGE_BOSS_V1`; flight-only `ALL_RANGE_V1` recordings
remain unchanged and cannot silently enter the other mode.

`--boss --require-clear` requires boss defeat and nonzero damage from both pilots.
The optional `--boss` flag on `tools/fork-arena-runtime.py` checks this gate across
30/60/120 FPS, pauses/stalls, a mid-fight capture and a no-fire negative. Asset-free
combat tests additionally cover shot ownership, pre-contact enemy damage,
friendly fire, death/respawn, team defeat and restored continuation. Physical
controller combat remains unverified. Optional GPU geometry uses the same
replay checks with `--gpu` on the runtime helper.

`tools/fork-arena-lifecycle.py --exe EXE --assets BIN --output NEW_DIRECTORY`
checks natural input-only deaths and rendered respawns for each pilot. P1 goes
down at tick 207 and returns at 267; P2 goes down at 235 and returns at 295.
Each consumes one reserve and returns at 100 HP while the partner remains active.
P1's events and final state/frame match at 60 FPS and 120 FPS with pause/stalls.
The helper also exercises the shared retry reset after a clear and compares the
second attempt with a fresh run. Live keyboard/controller retry triggers still
need direct handling review.

Finite boss runs accept `--require-respawn 1|2|3` (P1, P2, or both) and
`--lifecycle-captures NEW_DIRECTORY` to capture the first down/respawn frame per
pilot, at most four images. Captures occur after presentation, so catch-up can
place the image a few ticks after its logged event. `--retry-on-clear` retries
once using the same replay and cannot be combined with lifecycle captures.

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

The campaign simulation now has an internal `arena_sentry` mission kind.
`GameSimulation` owns its combat state, suspends native map/video updates, and
uses the existing two controller tick inputs. The host video-phase gate continues
at 60 Hz, with one arena tick per three phases even under Original Speed settings;
only native map/video work freezes. Start pauses during combat, continues through
the route after clear, or retries after team defeat. Each
arena entry starts a fresh two-pilot encounter; its clear contributes 240 points
to the authored route ledger. Moving to a native mission releases arena state
before the existing native stage launcher runs. Original routes never enter
this branch. Arena-containing routes currently require two local pilots.

Campaign checkpoints append an arena section only for routes containing arena
missions. The inner bounded codec is bound to route identity; the outer game
archive still binds native assets. A native mission must have no arena section,
while an arena mission must restore validated combat state. Existing native-only
archive layout remains unchanged. Pack version 7 exposes this mission kind;
the main desktop loop renders it through the shared software arena scene and
then returns to native presentation or the campaign completion screen.
The generic all-range/walker mechanics and complete M3 acceptance remain open.

1. Add an opt-in arena configuration and select it only for compatible Enhanced
   packs. Stage transitions initialize/release all arena state explicitly.
2. Provide a stable world coordinate system and actor identities. Disable rail
   distance progression and behind-camera destruction only for arena-owned
   actors. Preserve native rail behavior and lifetime rules elsewhere.
3. Integrate the chase views with split-screen local co-op. A shared camera does
   not support independently turning pilots reliably. Validate projection, HUD,
   culling and software/GPU rendering separately for both views; this is a
   design decision. Software and GPU geometry paths exist in the desktop;
   GPU presentation still reads back for CPU HUD/split composition.
4. Expand the implemented player-owned shots, collisions, damage and original
   sentry into campaign-ready encounters. Both players contribute to the desktop
   clear; death/respawn is covered in simulation and rendered software replays.
   Verify actual controller play before treating the combat adapter as complete.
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
view tests exercise software model rendering; optional desktop GPU replays
exercise both independent scenes. Campaign integration remains open.

## Terrain foundation

ArenaTerrain defines an optional 9-by-9 grid over the default arena, with
world-unit elevations from 0 through 512 and deterministic Q8 height queries.
Each cell uses the same B-C diagonal in the sampler and original render mesh.
The conservative horizontal segment query checks grid/diagonal crossings and
adjacent Q8 samples, preventing a narrow ridge from disappearing between
endpoints. Outside-domain segment endpoints clamp to the boundary first.
This query is not a general three-dimensional projectile intersection test.

Asset-free view tests cover both triangle halves, noncoplanar cells, border
clamping, invalid elevations, normals and dense segment samples in both
directions. The optional --terrain NEW.bmp argument captures the diagnostic
mesh. The standalone --terrain-hills preview now connects the grid to both pilots,
landing, walking, takeoff and flight clearance. Grounded centers stay 24 units
above the sampled surface; takeoff ends 128 units above it. Flight uses the
conservative segment bound with 24-unit clearance, while the chase camera stays
48 units above the highest ground toward the pilot. Raised grids require the
default arena width and room for takeoff under the ceiling. The default flat
arena keeps its historical floor behavior and presentation. Raised terrain is
split into 128 independently depth-ordered triangle patches; a single landscape
object would paint over walkers. This uses the existing painter renderer, not
a per-pixel depth buffer; complex intersecting geometry remains a renderer limit.

Version/rules 3 flight checkpoints include all 81 elevations after the vehicle
fields (254 bytes total); non-flat states always retain this version, including
after takeoff. Versions 1 and 2 remain the canonical encodings for their existing
flat states. Loading restores the saved grid, so --load cannot be combined with
--terrain-hills. Terrain also contributes to the runtime state checksum.

The --boss --terrain-hills encounter now uses terrain-relative sentry, initial
pilot and respawn positions. The sentry and returning ships remain 256 units
above their local surface. Retry preserves the grid. Combat checkpoints use the
existing version/rules 3 grid layout (3766 bytes), including both players,
projectiles, damage ownership and respawn timers. Flat arenas retain their
historical collision behavior and save encodings.

Raised-terrain shots stop at their earliest surface contact. The bounded sweep
splits at grid lines and triangle diagonals, selects each intervening plane
using an exact rational midpoint, then solves that plane with integer arithmetic.
Damage checks use the clipped segment; moving-player positions are evaluated
at the same contact fraction. Hits before the hill still count, while targets
behind it are shielded. Border heights extend outside the arena. Queries reject
coordinates outside +/-16512 units or axis movement over 128 units per tick.
Contact coordinates round to Q8; the contact fraction retains the plane result.

Version-8 campaign packs now carry per-mission terrain, with an explicit
arena-terrain capability and a typed 9-by-9 grid in the route editor. The
campaign initializes each mission from its grid and checks saved terrain
against that mission. See [the format guide](CAMPAIGN-PROJECT-FORMAT.md).
Arbitrary encounter authoring and broader mechanics acceptance remain open.
Standalone input streams are still
ALL_RANGE_V1 for movement and ALL_RANGE_BOSS_V1 for combat; controls alone do not
carry the terrain grid. The initial world comes from --terrain-hills or a saved
checkpoint. These are not self-contained terrain replay files.

## Arena presentation interpolation

Standalone and campaign arena presentation keep adjacent simulation snapshots
outside the saved game. Pilot positions, shortest-arc yaw, pitch/bank and moving
walker geometry blend between 20 Hz ticks. Continuing projectiles blend only
when their slot, owner, lifetime and velocity describe the same shot. Spawned,
removed or reused slots use current state. HUD, damage, outcomes and saves
always use the authoritative simulation state.

Walker centers follow the terrain triangle at their interpolated X/Z; other
vehicles retain terrain clearance. An unexpected vehicle-mode change, inactive
pilot or large relocation snaps that pilot while allowing its partner to blend. Scene
changes, loads, same-tick state changes, skipped history, terrain changes and
pause discard history. Campaign catch-up that skips multiple arena ticks snaps
to the current frame. This is presentation smoothing, not a higher physics rate
or transformation morphing.

Finite standalone captures default to the current tick for stable comparisons.
Use --capture-alpha 0..1000 with --capture and a finite tick limit or replay to
sample the preceding/current pair explicitly; 500 captures the midpoint.
This diagnostic option changes the final picture only. It does not change
recordings, simulation ticks or saved state.

## Flight shell and walker deployment

The shared arena scene now shows a geometric transformation instead of swapping
to the complete walker at the start of landing. Between 128 and 24 units above
the local terrain, the flight shell folds inward/down and retracts while the
walker chassis and legs extend. Takeoff follows the same height-driven sequence
in reverse. Higher approaches retain the native flight mesh until reaching that
height band. The two meshes keep independent face indices and temporary actor
IDs, avoiding native topology changes. Fully flying/walking endpoints retain
their previous models and actor ordering.

Deployment comes from the presented pilot position and local ground; no timer,
physics field or save version is added. Existing interpolation supplies the
between-tick positions during each transition mode and validated mode changes.
Low starting altitudes still use the simulation's short transition, with the
presentation blending its available previous/current poses. This is an original geometric animation,
not an imported SF2 model or a vertex-for-vertex morph of its assets.

walker-deployment/receipt.json records matching software/GPU landing, takeoff,
fractional landing and terrain frames, plus mid-landing save continuation into
takeoff. Fully walking and returned-to-flight saves/images match the prior
walker-animation receipts exactly. All 20 baseline suites and the full desktop
build pass. Runtime checks remained hidden and silent. Human animation/handling
review and the broader walker-interior acceptance remain open.

Normal flight/landing/walker/takeoff boundaries now blend altitude, flight-only
pitch, bank and deployment, including a single-tick low landing. Only mode
changes matching the simulation's transform edge, unchanged horizontal pose,
16-unit vertical approach and endpoint speed qualify. Other mode changes,
death/respawn, scene changes and invalid history retain immediate resets. The
chase camera blends flight pitch toward level without treating walker weapon
elevation as camera tilt. Authoritative mode labels and combat state stay current.

Folding updates every native animation frame's render vertices as well as the
base vertices. Earlier deployment captures matched between renderers but both
renderers were still selecting unchanged native frame vertices; those captures
do not establish correct shell retraction. walker-boundary-final/receipt.json
supersedes that visual evidence with four distinct boundary midpoints, matching
software/GPU images, pause/stalls, checkpoint continuation at touchdown and an
unchanged final flight save/image. The solid animated-frame regression test
checks actual rendered silhouette reduction. Final logs are
walker-boundary-runtime-build-final.log and walker-boundary-baseline-verified.log.

## Standalone walker interior

Launch the original two-entrance sentry room with:

```powershell
starfox_pc.exe --arena "E:\NativePorts\StarFoxSNES\game\Starfox-Assets.BIN" --boss --interior-room
```

This preset requires flat ground and a fresh boss session. To resume an interior
checkpoint, use --boss --load FILE without --interior-room; the save owns its
layout. Add --gpu to use GPU geometry with the existing readback composition.
Original/native campaigns are unaffected. Campaign packs do not yet author rooms.

P1 transforms with V and walks with Up/Down; P2 transforms with F and walks with
W/S. Both pilots begin lined up with separate low entrances. Land, walk through
and farther into the tall chamber, then hold brake while aiming upward and fire.
P1 uses X to brake/aim and C to fire; P2 uses left Ctrl and Space. Controller
A/B remain transform/fire, with the existing arena controls for movement.
The low lintels stop flight bodies and prevent takeoff under the entrance roof.
The sentry remains the existing original two-phase encounter. Respawn returns
the same pilot to a validated flight position on the apron.

Walls and terrain retract each chase camera. If its arm falls below 200 units,
only that camera's own shell/chassis is hidden to prevent a close-up ship from
blocking the view; the partner and gameplay state remain intact. Human handling
and full editor/campaign integration remain open acceptance items.

The reusable hidden/silent batch is tools/fork-interior-runtime.py --exe EXE
--assets BIN --output NEW_DIRECTORY. It checks the room clear at four cadences,
software/GPU doorway and fight samples, checkpoint continuation and retry.
Natural death/respawn with a live partner is covered by
tools/fork-arena-lifecycle.py --interior with the same three path arguments.


## Stationary walker turning

ArenaPresentation derives each pilot's signed 1024-unit yaw step from adjacent,
active walker snapshots with unchanged position and zero current speed. The
presentation mesh uses an eight-tick alternating foot cycle with up to four units
of lift, reversing the stepping direction for the opposite turn. Torso and weapon
geometry stay unchanged, and moving walkers retain the existing forward/reverse
gait. This adds no simulation field, input bit, checkpoint byte or gameplay hash.

Previous/current turn poses interpolate independently for each pilot, including
a return to rest when turning stops. Pausing discards positional interpolation
but retains the current frozen foot pose. Missed ticks, changed scene/layout,
respawn or mode changes clear stale history. A restored checkpoint starts with
no presentation history; two observed ticks rebuild the same fractional mesh.

The full desktop rebuild and all 21 baseline suites pass in
walker-turn-runtime-final-build.log and walker-turn-baseline-final.log. The
hidden/silent tools/fork-walker-turn-runtime.py batch records
walker-turn-final/receipt.json: opposite turns at tick 18 match state
9e2f384d3a5ee366 and images at 30/60/120/240 FPS, with nine paused frames during
a turn and injected stalls. Actual GPU geometry, checkpoint continuation,
independent stopping at tick 34 and both pilots settled at 64 match software
saves/images. Turning positions remain fixed at X -32/+32, Y -24, Z 0.
The inspected captures show the turn, independent stop and settled poses.
walker-turn-legacy/receipt.json preserves the existing sentry room's exact final
save and image (state 4e2d740a68d541aa).

The first runtime fixture incorrectly assumed sentry spawn positions in a
flight-only arena; its failure is superseded by the final receipt. Physical
handling acceptance, broader mechanics and full campaign gates remain open.


## Programmed sentry prototype

Add --boss --pulse-sentry to a fresh standalone arena for an original three-phase
encounter with 360 HP. It locks a pilot position during windup, fires a 1/3/5-shot
fan, and exposes its core during recovery. The HUD shows phase, locked player
and countdown; a wireframe marker shows the aim point. Existing --boss alone
retains its historical behavior. Saved programs load with --boss --load FILE,
without --pulse-sentry. Retry retains the program definition.

See [the boss authoring contract and receipts](ARENA-BOSS-AUTHORING.md). The
program now supports campaign mission fields, typed phase editing, exact
checkpoint ownership and seeded boss pools with authored cost limits. Optional
deterministic patrols also support moving collisions, interpolation and editor
controls. Independent damageable shield parts now gate the core, with typed
authoring and save ownership. More varied body geometry, part-specific weapons
and broader encounter balance remain open.


## Independent ship handling classes

The standalone arena now accepts `--p1-ship` and `--p2-ship`, each choosing
Balanced, Interceptor or Sentinel (lowercase CLI values). Balanced preserves the
existing movement/save/replay behavior. Interceptor favors flight speed/turning;
Sentinel favors walker movement. Respawn, retry, recording and versioned saves
retain each choice. See [class rules, validation and remaining campaign gates](ARENA-SHIP-CLASSES.md).
