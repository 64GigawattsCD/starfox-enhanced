# SF64 Corneria demake slice

Current integration: SFECPK15 carries gate plans into GameSimulation, including
source-tick updates and whole-game checkpoint restoration. The historical
sections below describe earlier milestones; the session-integration section at
the end gives current evidence and remaining work. Visible arches, rescue
tracking, the rescue-and-gates conjunction and the actual Corneria content remain unfinished.
Generic gate-completion routing is available as described below.

## Reference and acceptance scope

Nintendo's [Star Fox 64 3D Corneria guide](https://www.guiasnintendo.com/0a_NINTENDO_3DS/star_fox_64_3d/star_fox_64_3d_sp/corneria.html)
identifies the normal Granga/Meteo exit and the alternate Attack Carrier/Sector Y
exit. The alternate requires rescuing Falco and passing seven lake arches before
the waterfall. Granga is an all-range ground robot with vulnerable legs/back;
the carrier has three destructible openings before its final body attack.
This reference was checked on 2027-01-02. It supplies behavioral targets, not an
already implemented stage or an imported content pack.

The fork's existing native city rendering, authored encounters, routes,
all-range movement, multipart bosses and library are reusable foundations.
Sentry Relay remains a different original campaign. Renaming it Corneria or
using its button-selected route would not satisfy this slice.

## Required implementation sequence

| Requirement | Planned implementation | Acceptance evidence still required |
| --- | --- | --- |
| City and lake approach | Author a distinct native rail timeline and SNES-style scenery using the existing content tools | Complete playable approach, appropriate pacing and inspected captures |
| Falco rescue | Named pursuer objective with a bounded rescue window and an explicit saved/failed latch | Success, missed deadline, partial clear and ally-loss cases; being alive alone must not count as rescue |
| Seven arches | Ordered swept flight gates tied to source-tick rail distance and actual active pilot positions | Both pilots individually and cooperatively; every missed-arch case; no respawn/teleport credit |
| Waterfall branch | Rescue latch AND all seven gates choose the alternate exit | Both conditions, each condition missing and neither condition; no button/debug substitute |
| Normal boss | Ground robot encounter with leg damage, knockdown/back vulnerability and all-range movement | Both players can contribute; clear, defeat, retry, checkpoint and renderer parity |
| Alternate boss | Three opening targets, then exposed body and charge behavior | Independent targets, ordered phase transition, two-player clear and checkpoint parity |
| Campaign handoff | Separate Meteo and Sector Y destination nodes with isolated progression | Both complete exits, correct next mission and save/resume |
| Presentation | Distinct low-poly scenery/boss bodies, readable objectives and opt-in briefings | Visual review and physical control/handling acceptance |

The source tick must own every objective and branch decision. Presentation FPS,
lighting and input-device reconnection must not alter the result. Preserve
Original mode and keep this content in its own ID/revision pack.

## Ordered gate component

`include/starfox/simulation/flight_gates.hpp` adds the first deterministic
component. It accepts 1-64 strictly ordered rectangular openings. Corneria will
use seven; the reusable component is not limited to that stage. A source-tick
advance supplies monotonic rail distance and two pilots' lateral positions,
activity and incarnation IDs. At least one continuously active pilot must cross
each opening. Pilots may alternate contributions; both are recorded if both fit.
A missed gate permanently fails this attempt. An ally-rescue boolean is also
required by the alternate-route predicate.

Intersection uses bounded integer rational comparisons at the gate plane, so a
large distance step cannot tunnel through an opening and division cannot round
an outside position into it. Respawn or discontinuous relocation must change the
pilot incarnation. Starting observation after the first gate fails rather than
inventing a crossing. Invalid coordinates or regressing distance are rejected
before modifying state. Initialization must occur before the first gate.

`starfox_fork_flight_gates_tests` passes in `flight-gates-tests.log`: seven gates,
P1/P2/both/alternating ownership, rescue conjunction, misses, exact boundaries,
fractional intersections, maximal coordinate spans, absent/newly appearing pilots,
incarnation changes, invalid input and copied-state continuation. This is the
29th configured baseline suite; only the new targeted suite was run for this
component addition.

The component is not yet called by the game. Native coordinate/distance binding,
rescue tracking, authored pack/editor records, gate geometry, HUD feedback and
serialized checkpoint integration remain necessary. Copying the C++ object in
a unit test is not proof of save-file restoration. No new playable Corneria
pack or Android update is claimed here.

## Native coordinate binding investigation

The headless EX checker now accepts `--trace-flight`. Each `flight` CSV row
contains source tick, scene revision, unsigned native LASTPLAYZ, then each
pilot's handle, full 64-bit allocation generation, allocation-active flag,
world X/Y/Z and health, followed by PLAYERTWOACTIVATED, PSHIPFLAGS, MAPMODE, PLAYERFLYMODE
and the native map cursor. Allocation-active is
not a claim that a ship is alive or under player control. The observation
reads existing state and never changes the game.

`flight-native-binding-receipt.json` records 400 identical source samples at
60 FPS and 120 FPS with rendering stalls. An otherwise identical run without
the observer produces the same final summary and state `dee91569b60d4268`.
These are native LEVEL1_1 launch/early-flight observations, not a stage clear
or a playable arch objective. All runs were headless and silent.

The trace rejects a tempting but incorrect binding: at tick 186 LASTPLAYZ
moves backward by 12,922 units while scene revision and P1 allocation generation
both remain 1. P2 first activates at this boundary. The launch sequence also
contains small backwards movements. Therefore unwrapping LASTPLAYZ from scene
creation and treating every difference as forward flight would invent gate
crossings. The production adapter must identify a stable rail-gameplay boundary
and explicitly handle native coordinate rebasing, loss of control and retries;
scene revision or allocation generation alone is insufficient.

GatePilot now preserves the native pool's complete 64-bit generation instead
of narrowing it to 32 bits. The targeted suite also verifies that generations
1 and 2^32+1 cannot earn a swept crossing together. This closes a component
identity bug without claiming that allocation generation detects every native
teleport. No gate records are activated in the runtime yet.

## Rail adapter and native diagnostic

`RailFlightGates` starts at the first sample supplied by its owner, which must
be an explicit authored rail origin. It unwraps native 16-bit Z, accepts zero
movement, and permanently fails an unfinished attempt on backward motion,
an excessive source step or exhausted bounded distance. Its configured step
limit must be 1..32767. Completed objectives remain latched across later
scene changes. The default game does not instantiate this adapter.

The checker option `--check-flight-gates-at TICK` is a diagnostic with an
explicit fixture tick, seven gates spaced 500 units apart, 1024-unit half
apertures and a 512-unit maximum step. It samples native LASTPLAYZ and live
pilot X/Y, health, activation and full allocation generation. LEVEL1_1 origin
313 passes at 60 FPS and 120 FPS with stalls: distance 3501, seven clears,
contributors `3333333`. Origin 179 deliberately fails at the launch reset:
distance 441, zero clears, failed. All three game checksums remain
`dee91569b60d4268`; the observer does not affect gameplay. Receipts are
`flight-adapter-60.log`, `flight-adapter-120.log` and
`flight-adapter-launch-negative.log` under the local validation root.

The expanded component suite covers forward wrap, zero movement, bounded
steps, backward reset, irreversible failure, completion latching and copied
adapter continuation. This does not prove serialized saves.

Control flags are not an origin marker: PSHIPFLAGS clears at tick 179, returns
to disabled at 186 and clears again at 313. No production code hardcodes these
ticks. Remaining native binding work includes an authored marker, sampling
positions at the same native phase as consumed map distance, and per-pilot
depth offsets (P2 can be ahead of P1). The current diagnostic evaluates lateral
openings at a shared rail plane; it is not proof of either ship physically
passing visible arch geometry. Pack/editor/save integration is still open.

## Per-pilot depth and aligned samples

The current gate component accepts each pilot's signed depth relative to the
rail reference (-32768..32767). It sweeps that pilot's own longitudinal motion
against each plane, including movement while the shared reference is still.
Each pilot gets one attempt per plane. If the ahead pilot misses, the trailing
pilot may still satisfy the gate. Failure occurs when neither pilot succeeds
and both opportunities have passed. Starting ahead, respawning across a plane,
or backing up after a missed crossing cannot earn credit. Completion still
requires the contiguous ordered set of gates. Crossings of later gates are
retained while a trailing pilot still has an opportunity at an earlier gate.

The native diagnostic now uses P1's post-tick world Z as its reference and
computes P2's signed wrapped Z offset. X, Y and Z therefore come from the same
post-strategy snapshot; the older LASTPLAYZ reference was sampled at an earlier
native phase. This supersedes the shared-plane diagnostic described above.
It does not add a production origin marker or activate gates in a campaign.

`flight-depth-receipt.json` records matching 60/120 FPS (with stalls) results:
seven gates complete at reference distance 3391, contributor masks `3333332`.
P2 crosses the final plane ahead of P1 and completes the objective; the adapter
then latches completion rather than waiting for P1. Both pilots contributed to
the earlier six planes. The deliberately early origin fails on the launch
reset at distance 378. All three game states remain `dee91569b60d4268`.
The expanded component suite passes delayed trailing-pilot rescue, depth-only
crossing, interpolation at the actual pilot plane, respawn rejection, no retry
after a missed crossing, depth bounds and continuation from a pending gate.

Visible arch geometry, authored origin markers, pack/editor records, serialized
save state and actual Corneria gameplay remain outstanding. These diagnostic
apertures are intentionally wide and do not prove visual/control alignment.

## Serialized component checkpoints

Both gate classes now expose `save_state()` and transactional `load_state()`.
The explicit little-endian component format retains each pilot's full 64-bit
incarnation, position/depth, consumed attempts, contributors and pending gate
prefix. The rail wrapper additionally retains its previous native Z and step
limit, so restoration across a 16-bit wrap continues correctly. Gate definitions
are embedded and must match the destination exactly; changed aperture geometry,
count, format version or step limit is rejected before replacement.

The reader bounds input (2048 bytes for ordered gates, 4096 for the wrapper),
validates booleans, coordinates, depth, masks, consumed-plane order and the
clear prefix, and rejects trailing fields. Initial, failed and completed states
round-trip. Every truncated prefix of the test checkpoints is rejected without
mutating the destination. This is a component format for the existing outer
save envelope; it does not include independent integrity protection or claim
authenticated state. It is not yet wired into GameSimulation's save schema.

The native diagnostic reconstructs a fresh adapter from serialized bytes after
each observed tick. `flight-checkpoint-receipt.json` records 57 successful
restorations on each 60/120 FPS run, followed by the same seven-gate result
(distance 3391, contributors `3333332`) as uninterrupted observation. The early
origin preserves its failed attempt across 222 restorations. All native game
checksums remain `dee91569b60d4268`. These checks advance the component from
copy-only continuation to actual byte decoding, but do not prove a disk save,
whole-game reload or campaign checkpoint integration.

## Authored origin contract

`tools/campaign/flight_gates.py` now validates a version-1 descriptor containing
`origin_record`, `maximum_step` and 1-64 ordered `gates`. Each gate has `distance`,
`x`, `y`, `half_width` and `half_height`, with bounds matching the C++ component.
The descriptor names an imported native `wait-distance` record, not a source
tick or an inferred control flag. Binding produces the CPU cursor immediately
after that record.

The binder consumes a validated mission, its local base image, all compiled
patches and authored-program ownership spans. It requires the exact imported
record identity and unchanged three-byte opcode-18 wait. The positive wait must
be strictly longer than the maximum source step, so ordinary one-tick map
overshoot cannot consume the entire observation window. It rejects edited
fields, overlapping patches/programs, ambiguous origins and ROM-bank crossings.
The native runtime consumer still needs to recognize that cursor and start the
adapter once, including correct restart/save behavior. An author must choose a
reachable gameplay marker; structural binding alone cannot establish that.

`python tests/campaign_flight_gates_tests.py` passes five asset-free cases
covering valid binding/owned copies, geometry and strict types, changed or
ambiguous origins, program overlap and image/bank boundaries. The read-only
local asset check binds 28 imported LEVEL1_1 wait records in
`flight-origin-binding.json`; it does not claim those markers are reachable in
the tested route. No ROM was extracted or modified.

This descriptor is deliberately not yet an accepted campaign-project field or
pack extension. Existing project validation rejects unknown fields, avoiding a
pack that advertises gates but silently omits them. Remaining work is to carry
the descriptor through the pack format, runtime activation and GameSimulation
save schema together, then expose it in the editor and author visible arches.

## Authored activation lifecycle

`AuthoredFlightGates` wraps the rail adapter with the bound origin cursor and
wait duration. It remains pending until the map interpreter reports that exact
cursor with a countdown in the declared wait window. Once active, cursor
changes and repeated visits to the same marker cannot restart the attempt.
The enclosing mission owner must create a fresh instance for a new attempt.
Pending, active, failed and completed states use transactional byte restoration;
changed origins or wait durations are rejected. The Python binder now includes
`origin_wait` in its descriptor.

The targeted C++ suite covers unrelated/invalid cursor observations, activation,
revisited markers, pending/active/failed restoration, coordinate wrap and
truncated checkpoints. The five Python origin-binding test groups also pass.
The new headless `starfox_flight_gate_origin_check` target executes a synthetic
opcode-18 wait through the real MapVm, observes cursor `018203`, clears seven
gates, and compares 21 subsequent MapVm and gate checkpoints after restoration.
`flight-activation-native.log` records the pass. This uses synthetic map bytes
and supplied pilot samples, with no ROM companion, renderer, audio or device.
It verifies map-interpreter integration, not native EX player handling.

A separate read-only 1600-tick LEVEL1_1 survey did not observe an eligible
unchanged wait marker after the launch boundary. That is not a proof that no
marker exists elsewhere. New authored approaches should be able to emit their
own marker; the current imported-record binder is only one origin source.
Normal campaign packs, GameSimulation ownership/retry/save wiring and editor
support remain unfinished. No production gate activation is claimed yet.

## Origins emitted by authored encounters

A descriptor may now use `origin_program` and `origin_command` instead of
`origin_record`. The named program must belong to the same native mission,
and the command must be an explicit `wait-distance` longer than the maximum
source step. Spawn delays and internal polling waits are not implicitly valid
origins. `bind_authored` obtains the cursor from the encounter assembler itself;
it does not duplicate instruction sizes or infer an address from gameplay time.
Inserting earlier commands automatically relocates the marker.

The assembler's optional `wait_markers` output does not alter emitted bytes.
It publishes metadata only after successful assembly and slot-size validation,
so an error cannot leave a partially populated marker table. Normal full-pack
ownership checks still apply to these programs. The imported unchanged-record
binding remains available as the other mutually exclusive origin form.

All 175 Python campaign tests pass in `flight-authored-origin-tests.log`.
`flight-authored-origin-binding.json` verifies the real local relay's two
3000-unit radio-spacing waits at CPU cursors `068c44` and `0682bb`. Recompiling
the relay still produces SHA-256
`c915d11a19e3ed04de6c89de7664cb69cd7998338329046fc150936308891328`.
This proves binding and byte compatibility, not active gate gameplay. The gate
descriptors still need a pack representation and normal GameSimulation wiring.

## Campaign pack and game-session integration

`mission.flight_gates` is now accepted with `native-route` and
`native-flight-gates` capabilities, on EX native missions only. The compiler
binds imported or authored origins and emits an SFECPK15 envelope. The decoder
retains briefings and legacy gameplay data, validates definitions, and uses the
outer checksum as the route identity. Packs without gate plans keep their
existing binary format and bytes.

GameSimulation validates the actual ROM wait instruction before accepting the
route. It owns the gate attempt, samples both local pilots after native source
strategies, filters dead/inactive ships and stale P2 pointers, and updates at
source cadence only. Native mission launch and explicit map restart create a
fresh attempt; transitions to ungated or arena missions release it. P2 credit
requires two local pilots and a supported native P2 ship shape. Missing P1
reference while active fails the attempt instead of freezing a stale crossing.

Gate state is now part of the enclosing whole-game save when the route uses
gates. Restore checks mission ownership and all serialized gate definitions;
changed geometry is rejected even with the same route identity. Older routes
without gates retain their previous save layout. Progress is accessible through
`campaign_flight_gates()`; no HUD or physical arch geometry is rendered yet.
Gates currently track the objective but do not select a route exit or combine
with the still-unimplemented Falco rescue latch.

The local `flight-session/campaign.sfcp` is a 3841-byte test-only derivative of
Sentry Relay, with broad diagnostic gates on its two authored native approaches.
Python compilation -> C++ decoding passes. All 176 Python campaign tests and
the C++ pack/gate suites pass, including malformed/truncated envelopes and
legacy-byte preservation. The default branch clears at tick 1886 and the
alternate at 1857 with both pilots damaging every arena boss. Gate ownership
is `3333332` at completion: P2 reaches the last plane first. Whole-game saves
restore during each visited gate approach; subsequent source timing, native
object state, gate state, mission progression and arena state match an
uninterrupted game for all 1886/1857 ticks. The alternate branch also proves
fresh gate ownership on the next native mission and cleanup on arena entry.
Changing gate geometry is rejected during whole-game restore.

Receipts are `flight-session/receipt.json`, `flight-session/final-default.log`,
`flight-session/final-alternate.log`,
`flight-session/input-parity.json`, `flight-session-python-tests.log` and the
`flight-session-*-build.log` files. The default completed input recording is
byte-identical to the prior relay recording (SHA-256
`3dc4a7d3a82a4c71abcfcb2452c4a79e18b91368237aa5cb4e02347ed0d3a9ed`).
The first probe's startup assertion compared entire archive bytes and failed;
startup restoration is not byte-canonical. The final checks compare exact gate
bytes and continued gameplay against an independent unresumed instance instead.
No desktop rendering or Android update has been built for this milestone yet.
Editor controls, rendered arches/HUD, full retry acceptance, rescue/boss/content
work and physical playtests remain open.

## Flight gate editor

Routes now exposes **Edit flight gates** for EX native missions. The dialog
selects either an imported wait record or an encounter and explicit wait
command, edits the maximum source step, and provides a scrollable table of
gate distance, X/Y and half apertures. Add/update validate integer bounds and
unique increasing distances; remove-all is explicit. Unapplied row changes
must be added or updated before switching rows or storing the plan. Cancel
leaves the route draft unchanged.

Store gates updates only the enclosing route draft. Validate and apply commits
it with required capabilities as one undoable document edit. Saved/reopened
projects retain the plan; mission renaming and bulk route editing preserve it.
Bulk JSON route export now includes gate plans instead of dropping them.
Project validation checks origin references, so deleting an encounter or wait
that a mission still references is rejected transactionally.

All 177 Python campaign tests pass (`flight-editor-tests.log`). Three hidden
Tk gate workflows pass: imported-origin add/update/delete, pending/invalid edit
handling, apply/reopen/remove/undo, cancel, authored wait selection and referenced
program deletion protection. The six existing hidden boss/mission editor tests
also pass. No visible windows, game audio or device launches were used.
Rendered gate geometry, objective HUD, game preview acceptance, rescue tracking
and route consequences remain outstanding; these editor controls do not claim
completion of the whole level-tool roadmap.

## Gate progress HUD

The desktop presentation now reads gate state through a presentation-only
formatter: `GATES READY 0/N`, `GATES X/N`, `GATES CLEAR N/N`, or
`GATES MISSED X/N`. The shared host overlay draws outlined white text beneath
the top margin, independent of scene palette and lighting. FPS remains available
on the right side of the same top row. Gate status is hidden in setup and HUD editing; ungated routes
use the unchanged overlay path. The formatter does not advance objectives or
modify checkpoint state. The targeted gate suite covers all four labels and
verifies state remains unchanged when formatting.

This is progress feedback, not rendered arch geometry or a route-branch rule.

The rebuilt desktop passed the full relay replay on software and GPU with and
without FPS enabled: 19 matching checkpoints, clear at source tick 1886, state
`5bf9e69729f4e36a`, no checkpoint or dispatch errors. Receipts are
`flight-hud-runtime/receipt.json` and `flight-hud-final/receipt.json` in the
local validation directory. Both final frame-1240 captures were inspected:
`GATES 5/7` and FPS occupy opposite ends of the top row, above the shield bars.
Android has not yet been rebuilt for pack v15 or this HUD.

## Gate-completion route rule

Optional `completion_exit` selects an existing mission exit after all authored
flight gates clear. It is evaluated at the normal successful mission handoff,
using source-owned state; it does not end the stage early or simulate a native
exit command. Pending/missed gates retain native routing. Packs without the
field keep their v15 bytes; plans with it use v16. The gate editor offers the
mission's declared exits and rejects removal of an exit still used by a rule.
This gate-only rule is not the required Corneria rescue conjunction.

Native validation in `gate-route/receipt.json` uses identical two-player inputs
through the first handoff at tick 647. Cleared gates override the recorded
return-flight request and enter city-return (mission 2); missed gates retain
return-flight (mission 1). Both routes clear all three bosses with both pilots
contributing damage, at ticks 1886 and 1857 respectively. An active gate save
and two failed gate saves restore into fresh whole-game sessions; independent
uninterrupted sessions match all 1886/1857 subsequent source-tick comparisons.
The original v15 pack recompiles byte-identically. `missed.log` records a test
harness coordinate-boundary mistake; `missed-final.log` supersedes it.

All 29 baseline C++ suites and 177 campaign Python tests pass. Four hidden Tk
workflows include completion-exit persistence and rejected referenced-exit
removal. Unit tests also cover pending, completed/restored and failed selection,
missing/forbidden exit references, truncated v16 payloads and legacy routing.
The rebuilt desktop passed both outcomes in software and GPU: cleared route
19/19 matching checkpoints, final tick 1886 state `d8e736a6d6129c22`; missed route
19/19 matching checkpoints, final tick 1857 state `48e19e5883b0cb8a`. No checkpoint
or dispatch errors occurred. Both frame-1420 captures per outcome were inspected:
`GATES CLEAR 7/7` and `GATES MISSED 0/7` are readable above the shields with FPS
on the right. Receipts are `gate-route/cleared-runtime/receipt.json` and
`gate-route/missed-runtime/receipt.json`. Android v25 remains without v15/v16
support; its next build and hardware acceptance are still pending.
