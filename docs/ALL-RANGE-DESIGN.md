# All-range mechanics integration

Status: experimental movement core; **not a playable arena or an advertised
campaign capability**. Original and EX rail gameplay do not call this core.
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

## Integration order and acceptance

1. Add an opt-in arena configuration and select it only for compatible Enhanced
   packs. Stage transitions initialize/release all arena state explicitly.
2. Provide a stable world coordinate system and actor identities. Disable rail
   distance progression and behind-camera destruction only for arena-owned
   actors. Preserve native rail behavior and lifetime rules elsewhere.
3. Add a chase view per pilot and split-screen local co-op. A shared camera does
   not support independently turning pilots reliably. Validate projection, HUD,
   culling and software/GPU rendering separately for both views; this is a
   design decision, not implemented renderer support.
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
and batched catch-up must yield identical final state. These tests do not prove
camera, collision, combat, renderer, campaign or save-file integration.
