# Detachable Arwing and vehicle bodies

The owner's expanded requirement replaces the planned production walker
transformation with an Arwing that docks into a separate mech body. The same
core-craft arrangement applies to a Landmaster-style tank and Blue Marine-style
submarine. The Arwing can eject from each body and be controlled independently,
in the manner of a detachable core fighter. This is an addition to G03/G04 and
the existing full fork roadmap, not a replacement for other campaign work.

## Required player behavior

- Each pilot owns an independently controlled Arwing core. P1 may fly while P2
  uses a mech, tank or submarine; shared vehicle mode is not acceptable.
- Bodies are real persistent world objects with stable identities, docking
  sockets, collision, health and occupancy. Docking changes which combined
  vehicle the pilot controls; it does not fold the Arwing into a walker or
  conjure a body at the pilot's location.
- An empty usable body can be approached and docked with an explicit action.
  Its type determines movement, weapons, camera, collision and environmental
  constraints. The core remains visibly identifiable in its socket.
- Manual ejection returns control to that same core, leaves the body in the
  world, and supports later redocking. Body destruction and emergency ejection
  need an explicit result; they must not create a second core or free health.
- Ejection is collision checked. A blocked socket reports the obstruction and
  keeps the pilot docked, rather than teleporting through a roof or wall.
  In Aquas and Zoness, submarine ejection transfers the core to the authored
  upper Arwing route; ordinary air-flight physics cannot run underwater. A
  sealed-core transition may bridge the water column, with collision-safe
  authored ascent/arrival points rather than arbitrary relocation.
- Both players may request the same body on the same source tick. A documented,
  stable arbitration rule assigns at most one occupant. Disconnect/reconnect,
  death, retry and a saved game must preserve ownership coherently.

The first tuning assumption is separate core and body health, no healing on
redock, and no automatic pilot death merely because body armor reaches zero.
Emergency ejection succeeds only if the core is alive and a valid clearance
path exists. These rules require playtesting before final balance acceptance.

## Implementation sequence

1. Add an opt-in dockable-vehicle simulation contract: bounded body registry,
   stable IDs, per-pilot core/occupancy state and source-tick docking/ejection
   requests. Preserve the existing walker prototype as a legacy compatibility
   path; it no longer satisfies the production vehicle requirement.
2. Implement swept socket approach and ejection clearance, simultaneous request
   arbitration, body/core damage ownership and retry/respawn rules. Version saves
   and replays, reject invalid duplicate occupancy, and bind state to authored
   body layouts. No presentation frame may change a docking outcome.
3. Reuse the walker movement/interior foundation for the separate mech body.
   Replace the fold/unfold presentation with visibly entering/leaving its socket.
   Author two available bodies in one room so both pilots can dock, fight a boss,
   eject and redock independently.
4. Add tank ground movement, turret aiming and terrain contact; add submarine
   depth/buoyancy, underwater weapons and sealed-core egress. Each needs actual
   stage geometry and objectives, not a reskinned walker.
5. Extend mission packs and typed tools with bodies, socket orientation, safe
   egress volumes, starting occupancy and environment. Validate body references,
   impossible clearances and mission routes; support undo/reopen/preview.
6. Integrate campaign acquisition/reuse and strategic encounters, gamepad and
   mobile actions, per-pilot HUD/cameras, and capability-appropriate rendering.
   Use original low-poly body meshes and clear socket silhouettes; generated
   assets must be tested in the actual two-player scene.

## Acceptance evidence

For every body type, prove P1-only, P2-only and simultaneous operation; empty,
occupied, destroyed and obstructed-body behavior; ejection/redocking; airborne,
grounded and submerged boundary behavior as appropriate; damage/death and retry;
save/continue during each transition; and frame-rate-independent replay under
stalls. Test two different body types together and competing for the same body.
Render both pilots and empty bodies correctly in software/GPU views, including
interiors. Complete one appropriate stage and boss with both players, then phone
and TV control/readability checks. Human handling review remains required.

## Current implementation status

The existing `ArenaVehicle` states (flight, landing, walker, taking_off), shared
ship/walker geometry and transform button belong to the earlier prototype.
An opt-in ownership foundation now exists in
`include/starfox/simulation/dockable_vehicles.hpp`: up to 32 stable body IDs,
mech/tank/sub kinds, separate body/core health, independent pilot occupancy,
ejection-before-docking transactions and P1 arbitration for simultaneous
requests. Disconnection retains ownership, pause does not advance the source
tick, redocking never heals, and destroying a core releases its body. A wreck
retains a living core until a stage adapter approves a safe ejection.

Component save version 1 uses explicit little-endian fields and binds the full
sorted ID/kind/maximum-health layout. Restore rejects duplicate occupancy,
unknown bodies, invalid health/players, truncated/trailing data and changed
layouts before changing live state. The targeted C++ suite passes mixed-body,
competition/handoff, damage, pause/disconnection and 80-tick resumed/uninterrupted
comparisons, plus every truncation of the component save.

The desktop/combat host and campaign saves do not select these components yet.
The source-tick mech controller described below now accepts normal movement controls.
Requests must represent geometry-confirmed transactions; the ownership class
cannot authorize an approach, move a core, bypass a blocked socket or approve
underwater flight. The world adapter below supplies authored body spawns, mutable body/core
positions, checked chassis displacement and approaches/egress. Chassis forces/rotation,
retry/respawn, rendering, editor/mobile integration and completed content remain
open. These foundations do not close vehicle acceptance.

## Aquas and Zoness: upper and lower routes

The owner explicitly wants both reimagined stages to support a lower submarine
path and an upper Arwing path. Ejection from the submarine sends that pilot to
the upper route. This supersedes the earlier assumption of freely controlling
the ejected Arwing underwater; any submerged core movement is a bounded
transition to flight, not a fourth full vehicle mode.

- Author two playable spatial layers in each stage. The lower layer carries
  submarine navigation, underwater encounters and objectives; the upper layer
  carries air/surface navigation, encounters and objectives. Neither is merely
  a fallback empty corridor or a separate campaign mission.
- Bind submarine ejection to a safe ascent/transfer and upper-lane arrival for
  the pilot's current progress segment. Preserve direction, health and ownership
  intentionally; never return the player to a stale checkpoint or skip an
  objective because their body changed. Manual and emergency ejection need a
  defined valid destination throughout every playable lower-path segment.
- Provide authored return opportunities: dock into an available submarine body
  and enter the lower route through a valid descent transition. Spent, occupied
  or destroyed bodies do not silently respawn for free.
- P1 and P2 may occupy different layers simultaneously. Use independent views,
  a common mission clock/progress contract, readable partner status and linked
  objectives where appropriate. A player's ejection must not switch their
  partner's layer or unload the partner's encounters.
- Save body locations, occupancy, each pilot's layer and any pending transfer.
  Retry, disconnect/reconnect, death and checkpoints must not duplicate bodies,
  strand a pilot underwater or place an Arwing inside scenery.
- Design boss access and exit progression for both layers, including when all
  pilots have ejected and no usable submarine remains. Required underwater
  objectives must have an authored recovery path; the stage cannot softlock.

Validate both stages with two submarines, two Arwings and mixed-layer co-op;
manual/emergency ejection at early/middle/boss segments; return docking; body
loss; saved continuation mid-transfer; and all required objective/exit paths.
These are stage-production requirements, not completed content or runtime code.


## World adapter

`include/starfox/simulation/dockable_world.hpp` now connects the ownership
component to authored body spawns and persistent Q8 body/core positions. A
`DockSite` supplies the hull box, socket offset/capture volume and outward egress
point. Its `DockableWorld` consumes bounded proposed free-flight endpoints,
occupied chassis displacements and explicit actions once per source tick; it
does not calculate flight or ground forces.

- Swept socket capture detects an opening even when both movement endpoints
  are outside it. The approach must first reach that opening without crossing
  any closed hull or scene solid. Only the final socket segment may enter the
  requested body's authored bay. This prevents docking through the underside.
- Other bodies, occupied or empty, remain solid. Blocked proposed free flight
  stays at its previous location; flight acceleration/terrain/sliding remain
  responsibilities of the movement adapter.
- Ejection checks the entire outward path against scene solids and other bodies.
  A blocked path retains ownership and position. Wrecked bodies request an
  emergency exit even if the controller is disconnected, but retain a living
  core when that path is blocked. No health is replenished.
- Ejections still precede docking arbitration. Two pilots may exchange an emptied
  body in the same tick; independent bodies can have different outcomes.
- World component save version 2 binds the complete sorted spawn definitions,
  hull/socket/egress geometry and scene solids, then stores dynamic Q8 body
  positions, checked ownership and core positions. Version 1 remains readable,
  restoring bodies at their authored spawns. Changed geometry, invalid poses,
  overlapping bodies, invalid occupancy and malformed data are rejected before
  live state changes.

`dockable-world-tests.log` records both targeted suites passing. Coverage includes
swept/grazing/missed sockets, closed-hull and roof obstructions, independent
mech/tank body occupancy, blocked P1/clear P2 ejection and redocking, emergency
exit, disconnection, pause, resumed/uninterrupted ticks, changed geometry,
overlapping layouts, all truncated saves and atomic rejection of invalid input.
The arena collision implementation is reused without changing Original mode.

This adapter currently uses axis-aligned hulls with mutable Q8 positions and
commits checked movement/docking/ejection positions at the source tick. The mech
adapter below now connects it to `AllRangeFlight` and the existing combat host.
Visual transition animation and authored campaign saves remain pending. Chassis forces/rotation, real mech/tank handling and a rendered two-player
stage remain required. Submarine sites are explicitly rejected here: a separate
authored upper/lower-route transfer must supply sealed-core ascent and safe
Arwing arrival before that vehicle can use a production world adapter.


### Occupied chassis displacement

A connected pilot can propose up to 64 world units per axis of Q8 chassis
movement per source tick. Only that pilot's healthy occupied body can move;
free, disconnected, ejecting and wrecked states cannot drive a chassis. Body
movement preserves fractional coordinates and carries the core/socket/egress
with it. Ejecting leaves the body at its new location, where it can be redocked.

The adapter sweeps the chassis hull and attached core against scene geometry
and other body hulls. It also prevents a moving hull from embedding the other
pilot's living core. A low obstacle may block the chassis, while a higher canopy
may block only its attached Arwing. P1's chassis proposal resolves before P2's;
blocked proposals remain stationary. Chassis movement precedes free-flight and
docking/ejection processing. Invalid input or save data rolls back the whole
transaction, including a valid earlier P1 movement.

`dockable-movement-tests.log` records both targeted suites passing: fractional
movement, carried core, moved-body ejection/redocking, pause/disconnection/wreck
rules, independent hull/core obstacles, opposing chassis arbitration, resumed
movement, legacy-v1 migration into an already moved world, malformed/overlapping
v2 poses and atomic failure. These tests establish the world movement contract,
not a playable mech controller or grounded tank simulation. The mech controller below now feeds proposals from shared source-tick
ground handling. The combat integration below consumes its body/core poses and
retains complete standalone arena save state.


### Mech source-control integration

`include/starfox/simulation/dockable_mech.hpp` adds `DockableMechs`, consuming the
existing `AllRangeControls` type. Its `advance_ground_controls` entry point in
`all_range.cpp` calls the same ground routine used by the legacy walker; the
legacy path itself remains unchanged. The initial mech tuning uses the balanced
ground profile: forward/reverse acceleration, independent yaw, boost energy and
brake-held vertical aiming. The body's center follows the existing triangular
terrain contact rule, accounting for its authored half-height.

Drive state belongs to each body: heading, aim, speed and boost energy persist
independently of the pilot. Empty bodies park with zero speed while retaining
heading/aim/energy. Disconnects stop driving; reconnecting with Transform held
does not create a fresh docking/ejection press. Transform edges are per pilot;
a free core uses an explicit selected body ID, while a docked core requests
checked ejection. A held press cannot immediately undo its successful action.

The controller supplies Q8 chassis proposals to `DockableWorld`, retaining its
hull/core collision checks. Blocked movement resets chassis speed. Free-flight
endpoints remain the flight controller's input and are constrained by bounds,
height and swept terrain clearance here. Tanks and submarines are rejected by
this mech-specific driver. The initial mech collider is an upright square
horizontal envelope with a central upward socket/egress; the eventual rendered
mesh must fit that envelope at every heading.

Controller save version 1 contains bounds, terrain, the complete world save,
per-body drive state and per-pilot input-edge/reconnection history. Restore
validates all fields before changing live state. It does not overwrite a
changed terrain/configuration or accept inconsistent disconnected input state.

`dockable-mech-tests.log` records four suites passing, including the existing
all-range movement suite. New coverage exercises two normal control streams,
held-button/reconnect/restore edges, steering, boost, stationary aiming,
parking/ejection/redocking, collision feedback, inclined terrain contact,
mid-drive continuation, malformed saves and wrong chassis types. Tests are
silent and asset-free. These component tests establish source-control integration.
The existing-host integration below adds combat and presentation; physical input,
production models and full-stage acceptance remain separate.


### Existing arena combat and desktop integration

`ArenaCombat` accepts an optional authored mech layout. Ordinary free-core movement
uses `AllRangeFlight`; docked controls use `DockableMechs`. Legacy transformation
inputs are suppressed only in this opt-in mode. The Arwing remains a separate
flight actor at its socket, with chassis heading/aim and its own flight handling.
Chassis speed and boost belong to the chassis controller, not a fake walker mode.
Source clocks, core positions and health must agree when restoring a save.

Player shots originate at the core/socket. Sentries aim at a healthy occupied
chassis center, reverting to the free/exposed core when appropriate. Enemy shots sweep against moving body
bounds and damage the struck hull independently of the core; both friendly and
enemy projectiles stop at a chassis. Empty and wrecked hulls remain obstacles.
Exposed-core hits retain the existing invulnerability, reserves and respawn rules.
Respawn never repairs a chassis. An occupied respawn location delays re-entry
until it is clear. A destroyed chassis requests the existing checked emergency
ejection on the following source tick.

Arena save version 10 wraps one canonical pre-mech combat save and a bounded,
self-contained mech layout/spawn/controller record. It preserves per-body damage,
movement, occupancy and input-edge state. Nested mech envelopes, truncated records
and inconsistent core/clock state reject before changing the live game. Existing
non-mech saves retain versions 1â€“9 and their canonical bytes. The enclosing size
limit is now 32 KiB; component and body-count bounds remain enforced.

The existing desktop host opts in with `--arena ASSETS.BIN --boss --mechs`.
Transform selects a nearby socket (stable body-ID tie order); the world adapter
still requires a valid swept approach. When docked, the same button requests
checked ejection. Two tall test chassis start beneath the existing two pilots.
Retry retains the layout. Replays use the `_MECHS_V1` identity suffix and hashes
include the complete mech save. Both cores and parked/occupied/wrecked chassis
render in the same arena scene, with separate chassis/core health in the HUD.
Docked boost displays the chassis reserve. Its camera frames the tall body and
stays level during weapon elevation. A checked outer-shoulder offset and longer
view frame the body without covering the boss; free Arwings retain their flight camera.
The initial block placeholder is superseded by the original Kestrel chassis
art pass described below; it does not fold the Arwing or replace it with a walker. Chassis-aware presentation now blends continuous body poses and keeps each
attached core at the displayed socket. Dock/eject, occupancy/layout changes and
discontinuous history snap. Terrain contact is recomputed and conservative
wall/other-body/core checks reject unsafe blends. Free cores resume the existing
flight interpolation only when its swept envelope clears the chassis. This is
presentation-only; gameplay ticks, collision decisions and saves are unchanged.
Production art and dynamic-body camera avoidance remain open.

Source-only validation: `mech-combat-tests.log` passes all 33 suites. The added
integration test clears the existing sentry with both docked pilots, checks
independent body movement/ejection, chassis-only damage, emergency ejection,
core death/reserves/respawn, pause, exact saved continuation, all truncated save
prefixes and atomic rejection of mismatched clocks/health. The targeted three
combat/save suites also pass after final-tick hull contacts and natural sentry
chassis targeting were added (`mech-combat-hull-tests.log`).

This milestone established opt-in standalone host integration. The authored
campaign/editor extension is documented below. Production campaign content,
tank/submarine handling and Aquas/Zoness dual-route criteria remain open.


Desktop evidence: `mech-combat-framed/receipt.json` records seven hidden,
silent runs. Both pilots clear the sentry at source tick 58 (120 damage each),
retain 100 core HP each, and leave chassis health at 88/100 after independent
ejection. One chassis moves while the other stays parked. The final state is
`216cc1b5b2262241`; software 60/120 FPS (including stalls/pause), GPU, saved
continuation at 240 FPS and retry have identical final saves/images. Fight and
mixed Arwing/mech captures were inspected; these supersede earlier camera views.
The full desktop build passes in `mech-combat-runtime-bounds-build.log`.

`mech-combat-bounds-tests.log` additionally covers a valid distant saved projectile
without exceeding the body-relative collision query bounds. The final executable
resumes the same fight to identical save/image bytes in
`mech-combat-bounds/receipt.json`. `mech-original-ex-smoke/receipt.json` records
successful 120-frame hidden Original and EX smoke runs. No phone/TV deployment or
physical controller/audio acceptance is claimed for this milestone.


## Authored campaign mech integration

Mission projects now accept bounded `mechs` layouts through the typed Routes
editor, with automatic `dockable-mechs` capability tracking, undo and preservation
in bulk edits. SFECPK17 wraps the existing campaign format; legacy packs retain
their bytes. Campaign arenas share desktop socket selection and the existing
combat/scene path. Whole-game saves bind chassis geometry, health limits and
entry spawns to the selected mission and reject incompatible layouts.

The `arena_example.py --mechs` recipe creates a selectable Dockable Mech Assault
prototype: an existing native rail fixture followed by the two-player sentry.
`campaign-mechs/route-check.log` records entry at tick 647, both pilots dealing
120 damage, clear at 704 and campaign completion at 705. A checkpoint at 677
continues identically for 28 checks; changed chassis definitions reject.
`campaign-mechs/runtime/receipt.json` records hidden, silent software/GPU-window
library selections with eight identical gameplay checkpoints and final state
`5b7ff9ef34e36ca7`. The fight capture was inspected: both mech HUDs, chassis and
sentry are visible. Campaign arena geometry remains software-rendered in either
window backend. All 33 baseline suites pass in `campaign-mechs-baseline-tests.log`;
the real hidden Tk edit/store/undo check is `campaign-mechs/editor-receipt.json`.
The full desktop/probe build is `campaign-mechs-runtime-build.log`.

This closes the prototype campaign/editor connection, not production SF2 rail
content. Chassis art, tank/submarine drivers, Aquas/Zoness routes,
human handling and mobile integration remain open. Installed Android v25 accepts
packs only through SFECPK14; this pack has not been deployed to phone or TV.


## Smooth dockable mech presentation

The shared arena presentation now interpolates stable chassis poses, heading and
attached Arwing sockets together. Cameras follow those displayed poses. Docking,
ejection, changed occupancy/layout, scene changes and missed ticks discard the
affected history. Terrain contact is retained; conservative swept envelopes and
static-geometry checks prevent smoothing through other bodies or scenery. Close
or obstructed motions may still snap. Free flight regains normal interpolation
when it clears the chassis. Gameplay controllers, saves and source timing are
unchanged; production art and dynamic-body camera avoidance remain open.

`mech-presentation-tests.log` passes all 33 suites, including 500 sub-frame
samples of two moving mechs and mixed flight with no core/hull or hull/hull
overlap. `mech-presentation-final-tests.log` adds the removed-layout history
regression. The final desktop build is `mech-presentation-final-runtime-build.log`.
`mech-presentation-runtime/receipt.json` passes 12 hidden, silent runs, including
60/120/240 FPS, pause/stall, saved continuation, retry, software/GPU geometry and
explicit start/mid/end interpolation fractions. The midpoint images match across
60/240 FPS and GPU, while all fraction saves remain identical. Final state stays
`216cc1b5b2262241`; `legacy-comparison.json` proves the previous final save/image
bytes are unchanged. Moving and mixed-mode captures were inspected.
`mech-presentation-campaign/receipt.json` also selects the authored pack through
the library and completes the rail-to-mech route with all eight previous gameplay
checkpoints unchanged (tick 705, state `5b7ff9ef34e36ca7`). No phone/TV deployment
or human handling acceptance is claimed.


## Original Kestrel chassis art pass

`assets/models/dockable_mech/chassis.json` now supplies an original MIT-licensed
mesh with an open cradle, beveled chest/shoulders, separate leg armor, broad feet
and side/rear pods. The Arwing remains the existing separate core actor. The
mesh stays within the authored hull bounds and uses 224 vertices and 368 native
triangles; per-face visibility and per-camera depth ordering serve the existing
software/GPU render paths. Occupied P1/P2, empty and wrecked bodies have distinct
material roles. This changes no collision, weapons, save bytes or source timing.

`tools/generate_dockable_mech.py --check` validates bounded coordinates, native
indices, nondegenerate triangles and the generated header. The source hash is
canonical JSON for cross-platform checkout stability. The baseline now includes
34 suites, all passing in `mech-chassis-art-baseline-tests.log`. The desktop
build passed in `mech-chassis-art-runtime-build.log`. The later source-hash change
only changes the generated header's comment; its mesh tables are unchanged.

`tools/dockable_mech_blender.py` imports the exact triangulation into a separate
Blender scene. `mech-chassis-art/preview.png` was inspected along with runtime
fight and mixed Arwing/mech captures. `mech-chassis-art/runtime/receipt.json`
passes all 12 hidden/silent software/GPU, 60/120/240 FPS, saved continuation,
retry, pause/stall and sub-tick capture cases. `save-compatibility.json` confirms
all 12 saves are byte-identical to the prior art. The boss still clears at tick
58 with 120 damage per pilot and final state `216cc1b5b2262241`.

This is a first original model pass, not full vehicle-art acceptance. Leg and
weapon articulation, damage geometry, tighter visual socket support/alignment
(the existing training socket leaves a visible vertical gap above the cradle),
scene art, mobile performance/readability and human review remain open. Side pods
are visual geometry; they do not yet originate shots. Small integer-scaled
bodies and intersecting polygons retain native/painter rendering limitations.


## Kestrel bay alignment and real-flight redocking

New editor Starting pair layouts and `arena_example.py --mechs` now use a socket
at (0, -112, 0) with capture half extent 48, seating the Arwing at the model's
cradle. Body collision bounds, entry positions and egress (0, -224, 0) are
unchanged. The existing world adapter checks the approach before permitting the
final bay segment; the occupied core may intersect its own hull box only in that
authored socket. No visual offset or teleporting test endpoint is used.

Generated mech campaigns now use project revision 2. Existing project files,
legacy `training_pair()` geometry (socket -152, capture 16), standalone prototype
layouts and their save bytes remain explicit and unchanged. Applying the new
preset is an editor transaction with save/reopen/undo coverage. Legacy layouts
can retain their older visual gap; they are not silently migrated.

`mech-cradle-tests.log` passes all 34 baseline suites. The targeted encoded-save
continuation/redock test passes in `mech-cradle-flight-tests.log`; the final
editor suite passes 46 tests. Each pilot flies a 163-tick return circuit with
ordinary yaw/pitch/brake/Transform controls. Bodies remain parked and no health
is restored. The added `starfox_campaign_arena_check --redock-mechs` option
records the same actions through GameSimulation with actual user-bundle tables.

`mech-cradle-campaign/redock-check.log` proves P1 redock at arena tick 165 and P2
at 329 while the sentry remains active. Both keep 100 core HP; P2 retains hull
HP 52. They then each deal 120 boss damage, clear at global tick 1034 and complete
the route at 1035. A whole-game checkpoint during P1's flight matches all 358
remaining continuation ticks and rejects changed body definitions.
`mech-cradle-campaign/redock-runtime/receipt.json` selects revision 2 through the
library and replays both return flights and the clear in hidden, silent
software/GPU windows. All 11 gameplay checkpoints match; final state is
`b22add0fca7af73d`. The mixed flight/occupied-body capture was inspected.

The simpler direct-dock route also passes both window backends at tick 705,
state `68bf9349dec8b8ac` (`mech-cradle-campaign/runtime/receipt.json`), and its
seated-core capture was inspected. Campaign arena geometry is still software in
either backend. This closes the new-preset visual alignment and actual-flight
redock slice; articulated limbs, broader layout/terrain playability, production
stages, tank/submarine routes and mobile/human acceptance remain open.


## Tank source-controller foundation

`include/starfox/simulation/dockable_tank.hpp` adds a tank-specific source-tick
controller over the existing persistent body registry and swept world adapter.
It is not selected by the combat host or campaign packs yet. The new controller
accepts tank bodies only; it does not silently reuse walker handling or change
existing mech saves.

Tank controls separate throttle, hull steering, turret azimuth and gun elevation.
The hull accelerates by one world unit/tick toward 16 forward or 8 reverse;
boost raises the forward target to 24 and consumes a bounded reserve. Releasing
throttle coasts toward zero by half a unit/tick; braking slows by four. Steering
supports pivot turns, with a lower rate at speed. Turret heading is independent
and persists in world space while the hull turns. Gun pitch is bounded from
-45 to +22.5 degrees. Separate left/right track phases use resolved movement
and pivot rotation; a blocked forward proposal cannot spin the tracks forward.
These are first tuning values, not accepted final vehicle balance.

The tank uses an upright central socket/egress and a square conservative
horizontal collision envelope. Future tank meshes must fit its rotation envelope;
this is not oriented-box collision. Ground support covers the complete footprint,
including terrain grid peaks inside it, rather than only the center. The chassis
stays level at the highest support point and rejects climbs/drops over eight
world units in a source tick. Chassis pitch/roll, suspension and continuous
terrain-following presentation remain for the host integration.

Docking/ejection, ownership arbitration, persistent body/core damage and swept
solid collision use DockableWorld. Disconnect stops movement; reconnect-held
Transform cannot eject. Manual/emergency exits remain collision checked, parked
bodies retain turret state and damage, and a wreck cannot replenish a core.
The separate version-1 tank save has a type marker and binds the body layout,
terrain, bounds, drive state, track phases and input edges; failed restore is
atomic. All truncated prefixes and mismatched layouts reject.

`tests/dockable_tank_tests.cpp` covers two independent tanks, pivot/aim separation,
inertia/brake/reverse/boost, pause cadence, encoded saved continuation, occupied
and parked state, redock without healing, death/respawn, wall blocking, raised
interior terrain vertices, steep-ramp limits and a roof-blocked emergency exit.
`tank-controls-targeted.log` passes; `tank-controls-tests.log` passes all 35
baseline suites. No desktop gameplay or phone/TV tank deployment is claimed.

Next integration must preserve one shared world/ownership registry for mixed
mech/tank/core play, connect turret aim to combat/cameras and real device controls,
add original tank art and typed campaign layout support, then clear an appropriate
authored tank stage and boss. Separate worlds per vehicle type would not satisfy
cross-type collision, damage, ownership or the user's mixed-vehicle co-op goal.


## Shared mech/tank world controller

`DockableGroundVehicles` in `dockable_ground.hpp` now owns one DockableWorld for
both mech and tank sites. A pilot's occupied body selects its movement policy;
body kind is not attached to the pilot. Both proposals resolve through the same
P1-then-P2 swept collision/ownership transaction, so a tank cannot drive through
a mech, occupy its body ID twice or avoid a damaged body by changing adapters.
Damage, empty/wrecked geometry, input edges, disconnects and checked exits share
that same registry. This is source integration, not yet a selectable combat mode.

`GroundControls` carries ordinary flight/mech movement controls plus independent
turret/elevation axes. Tanks interpret negative movement pitch as forward
throttle. Mechs reuse `advance_ground_controls`, retaining the established yaw,
weapon pitch, acceleration, braking and boost policy; their turret heading
matches their hull and their track phases remain zero. Tank handling and complete
footprint support stay unchanged. Parked headings, aim and health belong to the
body when pilots swap from mech to tank or back.

`DockableTanks` is now a compatibility facade over this implementation. Its
existing controls and version-1 bytes are preserved. Mixed/mech ground saves use
a separate GRD1 type marker, version 1, with the same explicit layout/state
binding. The existing DockableMechs controller and legacy arena saves are not
migrated or changed. The combat adapter described below explicitly selects the correct controller
and retains old save compatibility.

`ground-tank-compatibility.json` compares a captured pre-refactor tank scenario
with the same post-refactor run: all 445 save bytes match. The new mixed suite
covers both pilot/type assignments, independent handling, cross-type blocking,
simultaneous competition, cross-type redocking, parked damage/aim persistence,
controls after swapping, emergency ejection, all truncated save prefixes,
changed-kind rejection and paused/resumed continuation. An 80-tick comparison
matches the established mech world's bytes and drive values exactly.
`ground-targeted.log` passes; `ground-tests.log` passes all 36 source-only suites.

Following the combat/save integration below, the required integrations are
shared rendering with separate hull/turret orientation, device controls and
typed campaign packs.
Then validate an authored mixed-vehicle stage/boss and mobile behavior. No tank
runtime build, hardware deployment or production-content acceptance is claimed
by this controller milestone.


### Mixed ground combat and checkpoint integration

ArenaCombat now uses ArenaGroundController: mech-only layouts retain the exact
DockableMechs path, while any tank selects one shared DockableGroundVehicles
world for both pilots. Tank turret yaw/elevation drive the pilot's weapon aim
independently of its hull heading. Existing body-targeted sentry shots, hull
health, emergency ejection and core lifecycle operate through that shared world.
Optional explicit entry positions allow safe low tank capture bays without
changing the historical default mech spawns or ordinary free-flight respawns.

Standalone arena checkpoints with tanks use version 11; mech-only saves remain
version 10. Both retain explicit sites, initial entries and controller bytes;
decode rejects version/type mismatches and invalid controller layout binding.
Historical state member names containing `mech` are retained for compatibility.

The new source fixture docks one player into a mech and the other into a tank,
aims the tank upward and clears the sentry with 120 damage from each pilot.
It checks paused and resumed continuation, independent hull/turret headings,
shot direction, chassis damage/ejection, truncated saves and changed body kinds.
This is a simulation checkpoint: renderer interpolation, tank geometry, desktop
and mobile input bindings, typed campaign packs and playable mixed-stage runtime
acceptance remain required. No new tank build is deployed by this milestone.

Validation receipts: `ground-combat-tests.log` passes all 37 source suites;
`ground-combat-compatibility.log` confirms the existing desktop mech fight save
re-encodes byte-for-byte (4,212 bytes), alongside the mixed boss checks.


### Mixed ground presentation history

ArenaPresentation reconstructs the same controller selection as combat. Display
poses now expose hull yaw, independent aim yaw and gun pitch. Stable attached
cores use the displayed aim while remaining at the displayed socket. Wrapped
angles use the short arc. Layout, occupancy, life-state and collision changes
retain the existing conservative snap rules; presentation never writes back to
simulation or saves. Tank height samples use the full footprint support query,
including terrain peaks inside the footprint, rather than centre height alone.

This history adapter is required before connecting tank geometry to ArenaScene.
The scene geometry integration below follows this history adapter. Host controls
and typed campaign pack integration remain pending.

`ground-presentation-tests.log` passes all 37 source suites. The targeted receipt
`ground-presentation-targeted.log` also passes independent midpoint aiming,
60 presentation samples over a terrain peak, unchanged authoritative state and
the 4,212-byte historical mech save roundtrip. These source checks do not replace
rendered tank screenshots or device gameplay acceptance.


### Tank scene geometry

`dockable_tank_model.hpp` authors the original Kestrel Tracked Dock directly as
native triangles: twin track pods, side tread plates, an open core cradle and
an independently rotating turret with an elevating barrel. Player ownership,
empty and wreck states use distinct palette accents. The Arwing remains its
own actor; no protected ship geometry is copied into the chassis. Tracks are
currently static geometry; suspension, animated tread travel and final art
review remain open.

The model stays inside a conservative 48/32/48 reference envelope across turret
rotation and gun elevation. Horizontal scaling uses the smaller authored hull
extent, retaining clearance at every hull heading. ArenaScene dispatches by body
kind, uses separate interpolated hull/aim headings, sorts native triangles per
camera, and labels the tank HUD correctly. Desktop save diagnostics accept the
shared ground controller. Retry preserves authored initial core positions.

`all_range_view_tests --tank OUTPUT.bmp` produces a four-view source-rendered
contact sheet. `dockable_ground_combat_tests --export NEW.sfe MANIFEST` exports
a local mixed occupied checkpoint for `tools/fork-ground-render.py`, which runs
hidden silent software 60/240 FPS and GPU 60 FPS checks and compares final saves.
These are renderer/checkpoint checks, not complete tank controls or campaign
acceptance. The playable control and muzzle integration below completes the next desktop
step. Typed campaign packs, touch aim bindings and mobile deployment
remain pending.

Validation: `tank-scene-build.log` records the successful desktop rebuild;
`tank-scene-tests.log` passes all 37 source suites. `tank-model.bmp` was visually
inspected. `tank-scene-runtime/receipt.json` records three hidden silent runs
with identical saves and captures (state `a7e37fdae6ab8294`); the inspected scene
shows separate occupied mech and tank bodies and the correct per-player HUD.
No Android build was deployed.

`tank-scene-mech-regression/receipt.json` passes all 12 existing desktop mech
cases, including interpolation, saved continuation and retry. Its
`legacy-comparison.json` confirms all 12 final saves match the earlier chassis
art runtime fixtures exactly; the cleared state remains `216cc1b5b2262241`.


### Playable desktop ground-pair controls and barrel shots

`starfox_pc --arena ASSETS.BIN --boss --ground-pair` starts a fresh flat arena
with a mech for P1 and tank for P2, each with a safe authored entry/capture bay.
Transform docks/ejects as before. Left stick/D-pad drives and steers the hull;
right stick aims the tank turret independently (the same 8000 axis dead zone).
Keyboard movement/fire/boost/brake mappings stay unchanged. Aim uses J/L and
I/K for P1, keypad 4/6 and 8/2 for P2; opposing directions cancel. The tank HUD
shows the aim controls. Right-stick axes are sampled held input, not repeat
edges, so pause and reconnect cannot accumulate turret movement.

Four arena-only low input-mask bits record aim left/right/up/down. Mixed tank
replays use `ALL_RANGE_BOSS_V1_GROUND_V1`; pure mech replay identities and their
existing mask interpretation remain unchanged. `fork-mech-runtime.py --ground`
records both pilots docking, independently steering/aiming, clearing the sentry
and ejecting. Live physical-controller acceptance remains pending; virtual SDL
controller tests verify axis routing and dead zones.

Tank shots originate at the articulated barrel tip, using fixed-point trig and
body-scaled offsets matching the displayed model. The owner's outward shot may
leave the conservative hull envelope; returning shots, other bodies and walls
still collide. Tank-containing arenas also collide shots with flat ground, so
depressed guns cannot fire through it. Pure legacy mech/flight behavior is kept.
Lock-on uses the same barrel origin. Tests compare emitted muzzle position to
the articulated mesh, check an intervening wall and returning owner shot, and
verify depressed shots hit the flat floor. Campaign packs, touch aim controls,
mobile deployment and production vehicle content remain open.

Validation receipts: `tank-controls-final-tests.log` passes all 37 source suites.
`tank-controls-input-tests.log` passes virtual-controller aim routing/dead zones
and the existing hotplug/pause/hybrid checks. `tank-controls-final-desktop-build.log`
records the successful build. `tank-controls-runtime/receipt.json` passes all 12
hidden silent desktop cases; both pilots clear at tick 62 with 130/110 damage,
core health 100/100 and final state `1f8108efa96f3c76`. Software/GPU, cadence,
pause/stall, save/resume, retry and fixed interpolation capture comparisons
pass. The fight screenshot was inspected for the turret/body pose and aim HUD.

`tank-controls-legacy/receipt.json` passes all 12 legacy mech desktop cases.
Its `legacy-comparison.json` verifies every saved result matches the previous
scene-rendering build byte-for-byte. No Android update is included.


### Authored mixed ground missions and editor

Campaign envelope SFECPK18 wraps the pre-chassis pack (versions 1–16) and records
sorted per-mission body IDs, explicit mech/tank kinds, health, geometry, capture
volume and optional two-player core entries. JSON retains the historical `mechs`
field; each site may now specify `kind: mech|tank`. `ground_entry` holds two XYZ
world-unit positions. Binary entry coordinates are exact Q8 integers, bound into
the route identity. Tank missions require explicit entries and the
`dockable-ground` capability. Existing untyped mech projects still compile to
SFECPK17, with their historical spawn policy and identical bytes.

Validation requires supported arena-only body kinds, non-overlapping grounded
hulls, safe entry height/world bounds, separate core starts, no entry overlap
with solids/hulls, and clearance from the sentry, patrol and weak-point paths.
Tank grounding uses the complete footprint, including interior terrain peaks.
Whole-game restore binds chassis sites and authored entries to the mission.
Campaign arena simulation consumes the same recorded turret bits as the
standalone host. Desktop input samples those bits only for campaign arenas;
Original/native controls keep their existing mappings and input words.

The Routes ground-body editor provides a mech/tank selector, a mixed-pair preset,
two entry-coordinate rows and atomic draft updates. Existing body geometry stays
explicit; changing a type does not silently resize it. Save/reopen, bulk route
edits, removal and undo preserve the paired layout/entry data. The hidden real-Tk
widget test exercises legacy updates and mixed preset/type/health edits without
showing windows. `arena_example.py --ground-pair` authors a native rail mission
followed by a mixed-body sentry encounter. This is a content slice, not the
finished enhanced campaign; mobile/touch aiming and broader vehicle stages
remain open.

Validation: `ground-pack-final-tests.log` passes all 37 source suites, including
14 route and 47 editor transaction tests. `ground-editor-widget-tests.log` passes
the withdrawn-widget workflow. `ground-campaign/legacy-pack-comparison.json`
confirms the earlier mech pack's 1,114 bytes are unchanged. The mixed authored
pack is 1,160 bytes. `ground-campaign/route-check.log` completes both missions
at tick 709 with 130/110 boss damage, 32 matching whole-game continuation ticks
and rejection of changed chassis/entry definitions. `input-check.log` passes
the desktop input suite, including campaign aim routing and native-input isolation.

`ground-campaign/runtime/receipt.json` launches through the library and matches
eight software/GPU gameplay checkpoints, final `3857ac20f8483cab`. The captured
arena frame was inspected. `ground-campaign/legacy-runtime/receipt.json` matches
the prior mech campaign's complete reference trace and final `68bf9349dec8b8ac`.
The build receipt is `ground-campaign-build.log`. No mobile deployment or full
campaign-content completion is claimed.


### Real-flight mixed redocking acceptance slice

`check_campaign_arena --redock-ground` now derives return heights and capture
checks from authored sockets and capture extents, and reconstructs the shared
ground controller. It uses ordinary yaw, pitch, brake and Transform input to
eject and fly each pilot around a return circuit before firing at the sentry.
No pilot pose writes, teleports or synthetic movement endpoints are used.

`ground-campaign/redock-check.log` proves P1 mech redocking at arena tick 165
(163 flight ticks) and P2 tank redocking at tick 331 (165 flight ticks). Both
cores retain 100 health and both reserves; the tank returns with 52 hull health.
Assertions check parked position, no healing and unchanged partner occupancy.
A mid-flight whole-game restore matches 364 continuation ticks. Both players
then clear the boss with 130/110 damage; the route completes at global tick 1041.

`ground-campaign/redock-runtime/receipt.json` matches all 11 software/GPU
checkpoints, final `4528b706659ae6d0`. The inspected frame at presentation 2700
shows P2's free Arwing and the parked tank while P1 remains docked in the mech.
The existing `--redock-mechs` alias remains supported; the earlier mech-only
recording is byte-identical (`legacy-redock-comparison.json`). Mobile touch aim,
physical-controller handling acceptance and production stage content remain open.


### Tank touch aiming

While docked in a tank, hold the fire control and drag from the initial contact
point to turn the turret or raise/lower the barrel. The other thumb can steer
independently. The campaign overlay labels the active button FIRE / DRAG and
honors swapped A/B controls and saved layout sizing. The standalone two-player
arena labels each occupied tank's control AIM/FIRE, retaining per-player finger
ownership. Mech and free-flight controls retain their normal hit testing.

Aim uses the same recorded fixed-tick mask bits as keyboard/gamepad aiming.
Release, canceled contact, focus loss, hidden window, resize and a change of
vehicle context cancel the gesture; motion alone cannot revive a canceled
contact. The campaign gesture uses the current action-button scale for its dead
zone. No new touch-layout file format or saved configuration is required.

The source-only batch in `tank-touch-tests.log` passes all 37 suites, including
body-kind lookup and native touch behavior. `tank-touch-layout-tests.log` adds
portrait/landscape dimensions, safe insets, custom button scaling, dead zone,
independent movement, swapped fire, invalid coordinates and reset coverage.
Android packaging, actual phone touch feel and device acceptance remain open.

The full desktop rebuild passes (`tank-touch-desktop-build.log`). The hidden,
silent seven-case mixed-ground regression (`tank-touch-runtime/receipt.json`)
passes software/GPU, pause/stall, saved continuation and retry comparisons.
Final state remains `1f8108efa96f3c76`, with boss clear at tick 62, damage 130/110
and both cores at 100 health. These are host regression checks; they do not
establish rendered Android overlay or physical touch acceptance.


### Authored sealed-core transfer component

`simulation/water_transfer.hpp` adds `SealedCoreTransfers`, a source-tick
component for the Aquas/Zoness layer adapter. Each stable lane binds a body ID,
progress-segment ID, 2–8 authored points from submerged socket to air arrival,
and a bounded duration. Ascent and reverse descent follow the same Q8 path;
ordinary flight is not enabled during the transfer. Begin requires the exact
source endpoint and matching progress segment, so a request cannot teleport a
core from elsewhere or silently advance mission progress.

Both pilots progress independently. Whole corridor volumes and body IDs remain
reserved until the destination layer accepts the arrival. Conflicting requests
use P1-first arbitration; diagonal corridor boxes are conservative and may
serialize transfers that a more precise corridor test could safely overlap.
Authoring validation checks both the ideal sweep and every actual rounded tick
step against scenery using the core's full 24-unit half extents. Arrival and
submerged endpoints must fully clear the authored water surface. Pause freezes
both new requests and transfer progress.

The explicit component save binds surface, sorted lane definitions and sorted
interior geometry; it rejects changed layouts, conflicting reservations,
invalid progress/flags, truncation and trailing bytes without changing live
state. `water-transfer-final-tests.log` passes all 38 source suites;
`water-transfer-clearance-tests.log` adds rounded-path validation, paused begin
and malformed reservation/progress checks. Every transfer-tick checkpoint
resumes to identical final bytes, with simultaneous ascent/descent, independent
P2 operation, blocked geometry and source-position rejection covered.

This is the transfer component, not playable Aquas/Zoness. The next adapter must
authorize docking/ejection against persistent body ownership, handle wrecks and
core death, preserve heading/health, bind the current stage segment and commit
layer changes before releasing corridor reservations. Submarine movement,
weapons, dynamic-body clearance, moving socket paths, stage/boss recovery when
all subs are lost, pack/editor integration, rendering and device validation
remain open. Ground `DockableWorld` still rejects submarines intentionally.


### Submarine ownership and transfer lifecycle

`simulation/submarine_transfers.hpp` now joins the persistent body registry to
sealed transfers. Descent reserves a live unoccupied submarine; ascent retains
that ownership until a checked air arrival, then releases the same body without
healing it or its core. Each pilot independently reports upper, lower, sealed or
dead state. A sealed transfer continues safely through disconnect; new voluntary
requests do not. The registry advances once per source tick, and pause advances
neither registry nor transfers.

Body destruction during descent reverses the current path coordinate toward air
without a position discontinuity. Destruction after lower arrival requests an
emergency ascent using the stage's current position/segment-matched path, even
if the pilot is disconnected. Missing or invalid recovery geometry produces an
explicit recovery-required result and retains the submerged core; it never
silently enables underwater Arwing flight. Core death releases only that pilot's
occupancy and corridor reservation. No core or body is respawned automatically.

The adapter returns arrival positions for the stage movement state. It does not
authorize arbitrary pose changes: input positions must come from that state,
and ordinary movement must remain disabled while the layer is sealed. The
submarine movement host, moving-body/socket clearance and complete recovery-lane
coverage across every gameplay segment are still required. In particular, the
fixture with both bodies lost does not prove complete Aquas/Zoness boss or exit
reachability.

Composite saves bind both component layouts and cross-check body ownership
against every pending transfer, including wreck/direction consistency. Invalid
requests and malformed restores leave live state unchanged. The full 39-suite
source batch passes in `submarine-transfer-final-tests.log`; the expanded
`submarine-recovery-tests.log` covers P1-only/P2-only/mixed operation, both lower
bodies lost, no healing, competing reservations, disconnects, core death, every
descent-tick destruction/return, saved continuation and every truncated save.
This source component is not yet selected by a campaign pack or deployed to
phone/TV; submarine controls, weapons, rendering and production stages remain
open.


### Submarine movement kernel

`simulation/submarine_motion.hpp` adds one persistent hull's deterministic 20 Hz
movement state: Q8 position, heading, pitch, forward/vertical speeds, boost energy
and source tick. Controls provide throttle, yaw, independent ascend/dive, boost
and brake. Disconnection applies neutral coast/buoyancy rather than stale input.

Initial handling uses forward/reverse limits of 10/4 units per tick, boost 16,
horizontal acceleration 0.25, neutral drag 0.125 and brake deceleration 2. Depth
thrust reaches 6 units per tick with 0.25 acceleration; neutral ballast rises at
0.5, while brake settles vertical speed to zero for depth holding. Heading turns
512 angle units per tick. Forty boost ticks are available; holding an exhausted
boost cannot alternate between recharge and boost every other tick. These are
initial tuning values, pending playable handling review.

A conservative 64/48/64-unit hull envelope stays entirely inside the authored
water volume and uses swept scenery collision with sliding. Surface, seabed and
side bounds cancel blocked velocity, as do scenery contacts; the submarine
cannot simply cross the water surface into flight. Transient motion paths are
available for later presentation interpolation. Saves bind water bounds and
sorted scenery, validate all movement fields, and reject malformed/truncated or
changed-layout data without mutating live state.

`submarine-motion-tests.log` passes all 40 source suites. The new checks cover
independent depth/heading, neutral buoyancy, depth holding, surface/seabed stops,
a thin wall and overhead obstacle with full-hull clearance, boost exhaustion,
disconnect, paused ticks, every-tick saved continuation and invalid-state
rejection. This kernel is not yet joined to the persistent multi-body world or
campaign host: other-body collision, moving recovery sockets, underwater weapons,
rendering, editor packs, runtime cadence checks and phone/TV acceptance remain
open. Original and existing ground simulation paths do not select it.


### Shared submarine fleet

`simulation/submarine_fleet.hpp` joins persistent hull motion to the submarine
ownership/layer adapter. Stable body IDs select the correct occupying pilot's
controls. Empty bodies, wrecks and bodies reserved by sealed transfers remain
parked, retain position/orientation/boost state, and clear stale movement speed.
Only a live lower-layer occupant can drive a hull. Both pilots can independently
steer and change depth in the same source tick.

Full-hull sweeps against every other body operate in Q8 coordinates, including
fractional body centers. Bodies resolve in stable ID order; the nearest contact
along each scenery-resolved motion segment stops the moving hull. Wrecks remain
solid. Scenery motion retains its existing sliding behavior; hull-to-hull
contacts conservatively stop rather than implementing pushing or sliding.
Duplicate/overlapping spawns and mismatched ownership layouts are rejected.

Fleet saves bind sorted body definitions/spawns and each hull's water/scenery
layout, preserve per-body clocks and reject overlapping or inconsistent restores
atomically. `submarine-fleet-tests.log` passes all 41 source suites;
`submarine-fleet-independent-tests.log` additionally exercises P2-only driving
and simultaneous opposite steering/depth. Coverage includes parked/sealed bodies,
wreck collision, core death leaving a parked hull, pause, authoring order,
every-tick continuation and every truncated fleet save.

Moving docking sockets/recovery paths are still required to connect this fleet
to a playable stage. The campaign host must also compose fleet and lifecycle
checkpoints, synchronize core poses with their hulls, handle upper-layer flight,
add underwater weapons and rendering, and provide authored objectives/recovery
coverage. These source tests do not establish full Aquas/Zoness, renderer or
Android acceptance.


### Transfers from moved submarine sockets

Transfer requests now carry a Q8 lower-socket displacement. `SubmarineFleet`
provides the current hull displacement from its authored spawn; the host adds
that same displacement to the authored core socket. Only the submerged endpoint
moves. The segment's remaining waypoints and upper arrival stay authored, so a
moving body cannot drag the upper route or move another pilot's arrival.

Begin freezes this offset and validates the resulting complete path: water
boundary, ascent direction, speed bound, scenery sweeps and every rounded tick
step. A blocked/malformed shifted corridor returns `blocked` without starting
that pilot's transfer. Corridor reservations compare the shifted geometry for
both pilots. Fleet ownership already parks a body throughout its transfer;
emergency reversal preserves the exact current position on the frozen path.
The host must obtain offsets and source positions from authoritative fleet/core
state, and must choose a valid recovery lane for the current progress segment.

Zero-offset transfers retain the version-1 component envelope and field layout.
Version 2 is emitted when a pending transfer contains a moved socket; it stores
each pilot's frozen offset and revalidates it on load. Existing authored layout
binding, atomic restore and version-1 loading remain intact.

`submarine-moving-socket-tests.log` passes all 41 source suites. The joined
fleet/lifecycle test drives a hull, ejects from its moved position, resumes both
components midway through ascent with identical continuation bytes, and descends
back into that same parked body. `submarine-moving-clearance-tests.log` also
covers fractional Q8 offsets, shifted scenery obstruction, shifted two-pilot
reservation conflicts, invalid offsets, emergency reversal and truncated v2
saves. These tests remain source-level: a central stage host must still bind the
components/core poses, enforce dynamic hull/core clearance along transfers, and
supply complete recovery coverage before playable water stages can be accepted.
