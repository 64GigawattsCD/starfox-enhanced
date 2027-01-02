# Walker interior integration

Production vehicle requirements now use a detachable Arwing docking into separate
mech, tank and submarine bodies; see [Dockable vehicles](DOCKABLE-VEHICLES-DESIGN.md).
The transformation behavior documented below is the existing legacy prototype.

This implements the existing M3 requirement for one co-op walker interior. The
standalone prototype now includes a playable original two-entrance sentry room,
solid collision, camera clearance and versioned flight/combat checkpoints.
Campaign packs and typed editor authoring now carry the same layouts. Human
handling acceptance and broader room designs remain open.
Original and existing empty-interior arena behavior must remain unchanged.

## Geometry contract

ArenaInterior contains at most 32 axis-aligned solid boxes. Each has a stable
numeric ID in 1..65535 and minimum/maximum world coordinates in -8192..8192.
All dimensions must be positive; touching or overlapping boxes are allowed.
Negative Y points up, matching terrain and pilots. Solids represent walls,
ceilings, pillars and doorway lintels, rather than approximating them with hills.
No copyrighted interior layout or new media is required for this prototype.

The sweep API accepts Q8 endpoints within +/-16512 world units and Q8 body
half extents of 0..128 units per axis. It expands each box and intersects the
segment using exact rational slab intervals. Products stay within int64 under
those bounds. The earliest fraction wins; equal-time ties use stable ID, so
editor reordering cannot alter collision selection. Axis normals retain corner
ties within a box. The exact fraction is authoritative; other returned Q8
coordinates round travel toward the starting point.

Touch queries include grazing and endpoints for shots and visibility. Enter
queries require interior penetration: a body may move along or away from a
wall and may arrive exactly at its surface. A body already strictly embedded
is reported at fraction zero with starts_inside; restoration/spawning must
reject or explicitly resolve that condition. The query does not silently
teleport a body out of invalid geometry.

## Integration sequence

1. The simulation now stores an optional interior in AllRangeState, validates
   it during restoration and records transient per-pilot movement paths. Resolve
   player movement against expanded solids, with bounded tangential sliding and
   simultaneous-corner handling. Treat flight, landing, walker and takeoff
   explicitly; a low ceiling must prevent takeoff from placing a pilot inside
   the roof. Preserve independent player control and existing empty-room hashes.
2. Clip both teams' shot sweeps against the earliest terrain or solid contact,
   comparing exact fractions. Preserve legitimate damage before an obstacle.
   Validate initial and respawn positions; neither player may reappear in a wall.
3. Render original box surfaces from the same bounds with stable IDs distinct
   from pilots, shots and terrain. Add chase-camera collision against solids,
   with a small clearance volume. Keep both views readable in narrow entrances;
   painter-order and camera-inside-wall cases need actual captures, not only
   collision tests.
4. Extend arena saves only for nonempty interiors. Keep existing canonical
   version-1/2/3 encodings byte-identical. A proposed version 4 adds a bounded
   count and ID/coordinate records. At 14 bytes per solid, 32 solids plus the
   current 3766-byte terrain-combat state exceed the current 4096-byte limit;
   update the explicit size bound and every reader together. Reject malformed
   IDs, counts, coordinates, embedded active players and mission/layout mismatch.
5. Add opt-in mission interior records, an explicit capability, compiler/pack
   support and typed editor controls with atomic undo/redo. Preserve imported
   records and terrain. Campaign saves must validate layout against the active
   mission just as they now validate its terrain. Numeric IDs survive reorder,
   edit and round-trip; they are not array indices.
6. Author a small original room with two low entrances and a taller central
   sentry chamber. Both pilots land outside, walk through independent entrances,
   aim and defeat the sentry, then continue the route. The entrances must reject
   a flight-height body while admitting a walker with its full clearance volume.
   Existing sentry behavior can establish this interior slice; configurable
   encounter/boss authoring remains a broader, separate requirement.

## Completion evidence

- A compiled editable mission preserves solid IDs/geometry across save/load,
  undo/redo, pack round-trip and preview launch.
- Both independently controlled players enter and clear the room. Walls stop
  players and shots, the camera stays outside solids, and either pilot can die
  and respawn in a valid location while the partner continues.
- Pausing and checkpoint continuation preserve geometry, vehicle modes, combat
  ownership and outcome. Identical input at 30/60/120/240 FPS, plus bounded
  pause/stalls, yields matching gameplay state. Software/GPU capture comparisons
  cover the doorway, corner and boss fight where geometry is actually visible.
- Empty-interior Original/EX/arena regressions retain their existing behavior.
- Human control/readability acceptance remains explicit. A collision-kernel test
  or a rendered empty box does not fulfill the playable-interior gate.

## Current evidence

The source-only arena_interior_tests suite covers a one-unit wall crossed in
one step, reverse and exact-endpoint contacts, grazing versus penetration,
movement away/along a surface, body clearance, embedded starts, corner normals,
ID tie ordering, a two-lane low doorway and its projectile occlusion, bounded
long sweeps and invalid input. An independent dense-occupancy sampler checks
160 sloped paths through a solid. The full game builds and all 21 baseline
suites pass in arena-interior-runtime-build.log and arena-interior-baseline.log.
Pilot movement and flight-save integration are now tested as described below.
Rendering, editor and playable-room integration remain pending.

## Swept movement response

ArenaInterior::move now resolves a desired body endpoint by sweeping to the
first solid and retaining travel tangent to its contact planes. Each pass
removes at least one remaining axis, so at most three collision passes are
needed. The result includes its final position, blocked axes and up to four
contact/final waypoints. The starting point belongs to the caller. Already
embedded bodies are rejected instead of silently relocated. Contact constraints
are local to this call, so moving away from or along a wall remains possible.

Rounding a rational contact to Q8 can alter the entire approach segment, not
just its endpoint. A mirrored regression demonstrated a rounded segment cutting
through an earlier corner while ending outside both boxes. The response now
checks up to eight adjacent Q8 candidates and sweeps each proposed approach. If
none is clear, it stops at the last valid point and reports precision_stop;
callers must preserve that conservative stop. Integer bounds and exact contact
fractions remain unchanged.

The response tests cover wall sliding without losing tangent travel, two-wall
corners, a ceiling plus two wall constraints, equal-time surfaces, independent
doorway lanes, 180 maze paths with every returned segment checked, mirrored
subpixel corner cases and 1000 repeated wall-pressure moves. Storage reordering
produces identical response paths. The full desktop build and all 21 suites
pass in arena-slide-runtime-build-final.log and arena-slide-baseline-final.log.
arena-slide-corner-regression.log retains the reproduced pre-fix failure.

The helper is now connected to AllRangeState and version-4 flight saves;
mission authoring is still pending. Rendering should use the recorded collision path (or equivalent
validated clipping): straight interpolation between a pre-slide and post-slide
position can cut through the corner the actual movement went around.

## Pilot state and flight checkpoint integration

AllRangeFlight now owns the optional layout, canonicalizes solid order by ID,
and resolves each active pilot independently with a 24-unit half-extent box.
The empty-layout branch preserves its existing movement behavior. Interior
pilots retain 24-unit terrain clearance; walkers are corrected to the standing
height at their collision-resolved X/Z. If terrain correction lacks clearance,
the tick keeps the previous valid position. Flight clearance considers the
actual sliding path. These are prototype body dimensions, not a new mesh-based
collision system.

Landing and takeoff check their complete vertical clearance before changing
mode. A denied press is consumed normally, requiring release and another press;
it cannot repeatedly trigger while held. Restoration rejects embedded active
pilots and obstructed in-progress transformations. Paused and inactive pilots
do not move. Last-tick paths are exposed by motions() for later presentation,
reset on restore and reconstructed by subsequent ticks. They are not saved.

Version 4 stores the terrain grid and 1..32 canonical solid records for flight
states; see ARENA-SAVE-FORMAT.md. Existing empty-layout version-1/2/3 encodings
remain unchanged. Readers now share an 8192-byte upper bound. Interior combat
is supported by the simulation/codec as described below. Desktop loads reject
nonempty interiors until walls and cameras can render them correctly. Campaign
restores reject them until authored mission layouts are supported. These guards
are temporary integration boundaries, not completed interior acceptance.

The simulation tests cover a blocked pilot with a freely moving partner,
flat/raised-terrain wall slides and every recorded path segment, pause, invalid
restores, blocked takeoff under a roof and successful takeoff after leaving it.
Four presentation cadences yield identical 200-tick interior state. Codec tests
cover mid-walk continuation, canonical reorder, 32-solid capacity, malformed
counts/IDs/bounds, embedded pilots and truncated payloads.

Validation receipts: interior-pilots-baseline.log (all 21 suites),
interior-pilots-runtime-build.log (full desktop build), and
interior-pilots-regression/receipt.json (three old checkpoint replays preserve
exact saves/images; valid interior preview rejected until rendering is ready).

## Interior combat integration

ArenaCombat accepts an optional layout. The current encounter uses fixed entry
sites at X -48/+48 and respawn sites at -192/+192, all at Z -1400 and 256 units
above local terrain. Layout validation reserves each site with the pilot body
box and reserves a 120-unit half-extent box around the terrain-relative sentry.
Invalid layouts are rejected atomically, even when restored pilots are elsewhere.
This does not yet provide authored spawn points or guarantee route reachability.

Both teams’ shots stop at the earliest exact terrain/solid contact; hits before
the stop retain damage and ownership. Active projectiles embedded in walls are
rejected on restore. Interior enemy-shot collision follows each pilot’s resolved
sliding path instead of its corner-cutting endpoint chord. Within the tick, time
is proportional to segment length measured by its largest axis displacement;
zero-length paths are stationary. This is an explicit prototype collision timing
rule. Sentry body contact also follows the actual segments. Empty layouts retain
the previous collision path and checkpoint bytes.

Version-4 combat checkpoints preserve up to 32 solids (4215 bytes at capacity),
independent health/reserves, shot ownership and mid-fight continuation. The
asset-free tests cover wall shielding in both directions, legitimate preceding
hits, earliest terrain/wall ordering, invalid entry/respawn/sentry layouts,
embedded shots, atomic rejection and either pilot’s death/return with a live
partner. These establish headless combat, not a rendered playable interior.

Combat evidence: interior-combat-baseline-final.log (21 suites, including
independent sampled corner-path hits and four-cadence two-player clears),
interior-combat-runtime-build.log (full desktop), and
interior-combat-regression/receipt.json (three byte-identical legacy save/image
pairs; v4 flight and combat previews reach the intentional rendering guard).
interior-combat-campaign-probe.log additionally validates the campaign boundary
against a valid standalone interior checkpoint and preserves existing handoffs.

## Surface and chase-camera preparation

The shared arena scene now builds six original polygon surfaces per solid,
using the exact collision bounds. Each face has its own centered instance for
painter ordering and a stable ID (2048 + solid ID * 6 + side). Geometry is sorted
by ID before preparation; reordering authored solids does not change identities.
Axis-dependent flat colours distinguish surfaces. This retains the renderer's
existing painter limitations; per-face sorting is not general per-pixel depth.

For nonempty interiors, each independent chase camera retracts toward its pilot
using an eight-unit half-extent clearance box. The whole camera arm must be free
of expanded solids. Terrain checks conservatively bound 32 arm subsegments
using the highest surface and lowest camera altitude in each. A bounded 16-step
Q8 prefix search verifies every accepted endpoint and its approach; it never
trusts a rounded contact point alone. Steep terrain can retract slightly early.
An embedded camera anchor is rejected rather than silently placed across a wall.
Empty layouts preserve the previous camera calculation exactly.

The source tests check wall/ceiling stops, independent opposing views, 128 yaw
angles through a doorway/corner layout, stable reorder, dense terrain clearance,
exact collision/render vertices and surface IDs. Diagnostic captures inspect
front/back, oblique and overhead box views. The desktop preview guard remains:
pilot interpolation must follow safe paths, and actual room gameplay/camera
readability and GPU captures must pass before enabling interiors for players.

Evidence: interior-surfaces-baseline.log (21 suites),
interior-surfaces-capture.log and interior-surfaces-diagnostic-final.bmp
(inspected four-view diagnostic).
Full desktop compilation passes in interior-surfaces-runtime-build.log. The
hidden/silent interior-surfaces-regression/receipt.json retains three existing
save/image pairs byte-for-byte and checks both v4 preview guards.

## Collision-path presentation

ArenaCombat now retains the latest resolved paths after synchronizing its flight
state, exposes them through motions(), preserves them during pause and resets
them to stationary paths on restore. They remain transient and never enter
checkpoint bytes or gameplay hashes. Standalone flight/combat and campaign
presentation pass paths alongside their observed state. Retry retains the layout.

For adjacent interior ticks, ArenaPresentation validates path count, endpoint
and every body-clearance segment before retaining a pilot's path. Invalid or
missing paths snap only that pilot to its current valid state. Interior motion
uses the same largest-axis segment lengths as combat to parameterize progress.
Each interpolated Q8 point checks adjacent rounding candidates and the full
approach after terrain correction. If none is safe, that sample uses the current
pose. Walkers stay on terrain; flight/transform poses retain ground clearance.
Empty layouts keep their previous interpolation. Resource meters remain current
state even at alpha zero; only presentation pose fields interpolate.

All 21 suites pass in interior-paths-baseline-final.log. Tests drive actual
combat wall slides, both pilots, 101 position/camera samples, malformed/missing
paths, pause/restore, all four transformation boundaries and 40 sloped-ground
walking ticks. They distinguish path motion from the old endpoint chord and
check exact position endpoints without requiring gameplay meters to rewind.
The initial build log records a missing combat link dependency in the view-test
target; the initial test log records an overly broad endpoint assertion. Both
are corrected in the final receipts. The playable interior and rendered/GPU
readability gates remain open.

The full desktop build passes in interior-paths-runtime-build.log. Hidden/silent
interior-paths-regression/receipt.json preserves three old final save/image pairs
and software/GPU midpoint save/images exactly, with v4 preview guards intact.

## Standalone training room

--boss --interior-room starts the original flat-ground room defined by
training_interior() in simulation/arena_room.hpp. Nine solids form separate
80-unit entrances centered at X -48/+48, with 70-unit-high openings, a tall
chamber and an unobstructed sentry volume. Flight bodies stop outside; both
walkers enter along independently timed controls. New v4 loads are rendered
without the old desktop guard. The campaign guard remains until authored
mission layout records can validate ownership.

The tested route lands both pilots, walks them well beyond the doorway so the
chase cameras can see the boss, then aims upward and fires. Clear occurs at
tick 213 with damage 130/110 and HP 76/76. The 240-tick final state is
4e2d740a68d541aa. Four software cadences (30/60/120/240), pause/stalls, GPU
geometry, doorway/fight midpoint samples and checkpoint continuation agree.
Doorway, fight and clear captures were inspected. This is the existing original
sentry in a new room, not a new configurable boss-authoring system.

Natural room lifecycle checks record P1 down/return at 470/530 and P2 at
490/550 while the partner remains alive. Death-countdown checkpoint resumes
preserve final saves exactly. Retry recreates the same layout and initial rules.
A lifecycle capture exposed an overlarge own ship when a wall retracted the
camera. For nonempty interiors only, camera arms shorter than 200 units now
hide that camera's own ship/chassis; partner actors remain visible. The tests
cover both identities and unchanged empty-room visibility.

Primary receipts are interior-room/receipt.json, interior-room/retry-receipt.json
and interior-room-lifecycle/receipt.json. The close-camera captures from those
initial lifecycle runs are superseded by the corrected-camera validation.
Human play, authored campaign/editor round trips and broader room designs remain
open. Existing painter ordering still does not provide general per-pixel depth.

interior-room-final/receipt.json verifies the corrected build with short saved
resumes: both pilots' respawns and the room clear have byte-identical software/GPU
images and unchanged gameplay saves. This is the final renderer evidence.


## Authored campaign interiors

Mission interior records, arena-interior capability, canonical SFECPK09 packs and
typed Routes editor controls now complete the content-pipeline step. The same
native validator checks fixed entry/respawn/sentry clearance during route loading
and combat restoration. Python authoring mirrors its terrain-relative volumes.
Terrain edits and solid edits reject invalid candidates before changing a draft.
Save restoration compares canonical mission geometry; reordering IDs is allowed,
changed bounds and unauthored geometry are rejected. The next mission receives
its own layout, including an empty layout.

All 21 baseline suites pass in interior-pack-baseline.log; the full desktop and
native campaign probe build in interior-pack-runtime-build.log. Malformed-pack
coverage includes all truncated prefixes, counts, IDs, ordering, signed bounds,
zero dimensions, flags and obstructed fixed sites. interior-pack-core-check.log
also verifies room save continuation at tick 101, changed-layout rejection,
reordered-layout acceptance and handoff to an empty arena.

interior-pack-editor/receipt.json records hidden Tk checks of the seven numeric
controls, nine-solid preset, add/update/delete, invalid-edit rollback, undo/redo,
JSON round-trip, save/load and exact compilation. Existing flat (832-byte) and
terrain (1166-byte) examples remain byte-identical. The new room pack is 1103 bytes.

interior-pack-route-check.log records native entry at tick 0, room entry at 647,
boss clear at 860 with damage 130/110 and campaign completion at 861.
interior-pack-desktop/receipt.json records matching software/GPU-window gameplay
traces, final state e9110d8d95717633 and no checkpoint/dispatch errors. The fight
capture at arena tick 186 shows both walkers, the sentry and the room surfaces;
software/GPU-window fight images are byte-identical. The final view confirms two
completed missions. interior-pack-resume/receipt.json and image-comparison.json
verify the tick-647 campaign checkpoint continues to the same trace and image.
Campaign arena geometry remains software-rendered in both window backends;
standalone GPU geometry evidence is recorded in the preceding room milestone.
This supersedes the earlier campaign-layout guard and editor-pipeline gaps, not
the human handling gate or the wider M3/SF2 and full-campaign acceptance criteria.
