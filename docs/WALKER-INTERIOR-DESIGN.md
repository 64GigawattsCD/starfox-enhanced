# Walker interior integration

This implements the existing M3 requirement for one co-op walker interior. The
current checkpoint is a tested solid-collision and movement-response foundation,
not a playable room.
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

1. Add an optional interior to AllRangeState, validated by restoration. Resolve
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
No pilot-state, rendering, save, editor or playable-room integration is claimed yet.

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

This helper still needs connection to AllRangeState and the save/mission
contracts above. Rendering should use the recorded collision path (or equivalent
validated clipping): straight interpolation between a pre-slide and post-slide
position can cut through the corner the actual movement went around.
