# Arena boss authoring integration

The fixed sentry proves shared combat ownership but cannot express authored boss
phases. This work extends the G03/G05/G08 dependency chain with explicit encounter
programs. Original and ordinary EX/native strategy execution remain separate.
The existing sentry remains the exact default whenever no program is selected.

## Program contract

An ArenaBossProgram has 1..8 phases with unique numeric IDs in 1..65535. Each
phase contains a health threshold, windup ticks, recovery ticks, shot speed,
shot count, horizontal fan spacing and a recovery-only vulnerability flag.
Thresholds are strictly decreasing in execution order, in 1..4096. The first
threshold is maximum health. Windup/recovery are each 1..120 source ticks;
shots move 1..128 world units/tick. Fans contain 1, 3 or 5 shots. A single shot
has zero spacing; larger fans use 1..512 world units between target offsets.
The count, bounds and strict thresholds are validated before live state changes.

Runtime stages are ready, windup and recovery. Ready selects the next live pilot,
locks that pilot's current position and starts the full windup. The aim point
does not track subsequent movement. The shot fan fires after the windup, then
recovery starts; after recovery the next live target is selected. Target order
alternates with fallback to the surviving pilot. If neither is active, the boss
waits for a respawn. Already fired shots keep the common 12-damage rule across
phase transitions. Shot-slot capacity and collision rules remain shared.

Player shots always disappear on core contact. Recovery-only phases take damage
only during recovery; other phases remain vulnerable. Crossing a threshold
caps that hit at the next threshold, resets the attack state and absorbs further
core hits in that source tick. The next phase begins on the following tick. This
keeps even adjacent thresholds reachable under clustered co-op fire.
Existing shots remain in flight. Clear/defeat clears dangerous shots and resets
the program stage. Phase IDs survive authoring; execution follows threshold order.
No presentation frame, audio job or renderer result feeds these decisions.

## Prototype integration

The opt-in --boss --pulse-sentry preset uses three recovery-only phases:

| ID | Health threshold | Windup | Recovery | Speed | Shots | Spacing |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 360 | 16 | 20 | 32 | 1 | 0 |
| 2 | 240 | 12 | 16 | 40 | 3 | 128 |
| 3 | 120 | 8 | 12 | 48 | 5 | 128 |

This remains the original stationary crystal at its terrain-relative position,
with the existing 120-unit collision radius. It is an executable phase-program
foundation, not a moving boss, weak-point authoring system or finished SF64 boss.
Terrain/interior clearance and two-player lifecycle rules still apply.

Version-5 arena saves carry program definitions and active phase/stage/locked aim;
older unprogrammed states retain canonical version-1..4 bytes. Input recordings
use a content-derived program identity so a changed program cannot silently
reuse another program's recording. Loading restores the saved program; retry
preserves its definition while resetting runtime state. Fresh preset selection
cannot override a loaded checkpoint. Campaign restores require the exact program
definition owned by the current mission, including phase IDs and thresholds.

## Delivery sequence

### Mission, pack and editor integration (2027-01-01)

Optional `boss_program` mission records require `arena-boss-program`; each phase
uses `id`, `health`, `windup`, `recovery`, `speed`, `spread`, `shots` and boolean
`recovery_only`. Version `SFECPK10` adds a phase count and eight little-endian u32
fields per phase after each mission's terrain/interior records. Feature bit 16
marks program presence. Missions without phases use count zero; packs without
programs retain their previous version and bytes. Saves require the exact
mission program, including stable phase IDs and health thresholds.

Routes provides typed phase controls, a pulse preset, validation, default-sentry
reset and atomic route undo/redo. Bulk editing preserves the program alongside
native records, terrain and interiors. The arena example accepts `--pulse-sentry`
to produce an editable native-stage-to-boss route.

All 132 Python campaign cases and all 21 baseline suites pass. The opt-in hidden
Tk check `python tests/campaign_boss_editor_ui.py` passes selection, duplicate and
invalid input rejection, update, cancel, reset and atomic undo/redo without mapped
windows. The full desktop game and campaign probe build pass. C++ pack tests
cover version-10 bounds, malformed fields, truncation, capabilities and native
mission rejection. Python-generated packs decode through C++ in all four
terrain/interior combinations.

The campaign probe resumes windup, recovery and late-phase snapshots exactly;
rejects changed IDs, thresholds and absent programs under the same route identity;
and resets the encounter when entering an unprogrammed mission. Both players
contribute 180 damage and clear at arena tick 180. The mixed route enters the
arena at global tick 647, clears at 827 and completes at 828. Hidden, silent
software/GPU-window runs match all nine gameplay checkpoints, final state
`fcb451330129368b`, with zero checkpoint or path-dispatch errors. The fight capture
shows both walkers and the phase/core HUD. Campaign arena geometry still runs in
software inside either window backend; this is not new GPU arena or lighting
coverage. Physical-controller and human campaign acceptance remain open.

Evidence under the local C: validation root:
`campaign-boss-build-approved.log`, `campaign-boss-baseline.log`,
`campaign-boss-probe.log`, `campaign-boss-recording.log`,
`campaign-boss-example/{project.json,campaign.sfcp,mixed.inputs,layout-receipt.json}`
and `campaign-boss-desktop/receipt.json`. The initial sandboxed build stopped
before compilation; the approved build log is authoritative. Android installations
remain the previously validated build and do not yet contain this desktop change.

The four completed Android intermediate folders were removed after manual
approval, reclaiming 2,091,474,199 bytes. The owner approved a temporary 1.5 GiB
desktop scratch allowance for shader regeneration, retaining at least 20 GiB free
on C:. This supersedes the former cleanup-policy blocker.

1. Implemented and validated: standalone phases, telegraphs, save continuation,
   both-player clear, retry and legacy equivalence (evidence below).
2. Implemented and validated: optional mission boss records, capability, bounded
   canonical pack encoding and exact mission/program checkpoint ownership.
   Unprogrammed pack encodings remain unchanged.
3. Implemented and validated: typed phase editing, stable IDs, validation,
   undo/redo, bulk export and preservation of native records, terrain and interiors.
4. Implemented selection infrastructure: reviewed default/pulse templates feed
   seeded generation through explicit mission pools and authored cost limits.
   Generated-branch gameplay evidence is recorded below. Broader template variety
   and measured difficulty calibration remain open.
5. Extend encounter types to movement, independent weak points and distinct
   authored geometry/telegraphs. The Corneria branch and full G08 campaign gates
   require content beyond retuning one crystal.

Human handling and complete campaign playtests remain explicit roadmap gates.

## Replay-based difficulty measurements

`tools/fork-boss-benchmark.py --exe GAME --assets LOCAL_BUNDLE --controls ARENA_INPUTS --output NEW_DIRECTORY`
runs all four built-in boss presets with the same movement fixture. Each gets
original two-player firing, P1-only firing (P2 still moves), and a no-fire control.
Windows stay hidden, audio is silent, and no screenshots are generated. Runtime
recording supplies the exact preset replay identity; the benchmark preserves the
chosen controls, records executable/input hashes, and retains logs and receipts.
An uncleared fight is reported as uncleared, not assigned a fictitious clear time.
Results include final health, damage dealt, downs and respawns. Final health must
not be interpreted as cumulative damage received, particularly after respawning.

The first 360-tick comparison uses the existing `arena-shields-final/fight.inputs`
fixture. `boss-benchmark-2/receipt.json` contains all 12 successful runs, with no
downs or respawns. Simulation runs at 20 Hz, with 60 FPS presentation.

| Preset | Both firing: clear tick | P1-only: clear tick | Both firing: final P1/P2 health |
|---|---:|---:|---|
| Default | 84 | 132 | 88 / 88 |
| Pulse | 180 | 296 | 76 / 64 |
| Patrol | 192 | 356 | 76 / 64 |
| Shields | 180 | Uncleared at 360 | 76 / 64 |

P1-only shield firing destroyed one 40-HP part but left the core at 360 HP.
This fixture does not steer P1 to the second part, so the result demonstrates
the fixture's dependence on both pilots, not impossibility with one pilot.
No-fire controls caused no boss damage and no clears. Default's no-fire pilots
finished at 4/4 HP, versus 52/52 for the three programmed presets: even this small
sample shows that clear time and survival pressure are different measurements.
Shield and pulse clear times coincide with both pilots firing despite different
authored costs. Keep costs as explicit author estimates; do not automatically
rank or relabel difficulty from this single movement fixture. Broader movement,
aiming, controller and human-playtest coverage remains required.

## Seeded boss choices and authored budgets

Project `boss_pools` records bind explicit arena mission IDs to at least two
alternatives. Each alternative owns a stable ID, positive author-estimated cost
and either a phase program or null for the default sentry. Validation rejects
duplicate IDs/targets, native targets, invalid programs, missing capabilities and
budgets that cannot fill every target. Selection sorts pool, mission and variant
IDs and reserves the cheapest remaining completion before each seeded draw.
Every target receives a boss; no rejected choice silently omits an encounter.
The cap sums unique target assignments, including alternative branches, and does
not measure cumulative difficulty across repeated visits.

The generator report and editor review additionally show `boss_route_costs`:
minimum and maximum selected boss cost from entry to an ending, charging the
selected cost on every visit. A reachable positive-cost loop makes the maximum
`null` with `unbounded: true`; the editor labels it unbounded. Zero-cost loops
do not inflate the selected boss cost. Unselected arena missions are listed as
unpriced, and native combat is always outside this metric. All declared exits,
including clear fallbacks, contribute to these conservative graph bounds;
actual input-dependent reachability and measured difficulty still need playtests.
This report does not change selection, budget enforcement, project metadata,
compiled packs, or saves.

Validation: 150 Python campaign cases and three hidden Tk workflows pass.
Route-cost tests cover mutually exclusive branches, paid and zero-cost loops,
unpriced encounters, a 256-mission chain, ordering and exhaustive small graphs.
`boss-route-cost-review.json` records 64 generated seeds and exact preservation
of the existing generated shield campaign project. These are authoring checks,
not new gameplay or difficulty-calibration evidence.

Generator metadata version 7 preserves seed/options/source digest. Boss draws
use their own key space, independent of placement, waits and other choices.
Older generator outputs are unchanged when the option is absent. The default
campaign recipe's source, project, pack and report were compared against the
prior implementation and remain identical. The optional `--arena-finale` recipe
uses default (cost 1) and pulse (cost 3) templates; `--boss-budget 1` forces the
default, while 3 permits either. These estimates require human calibration.

Boss pools has validated JSON editing and atomic undo. Seeded variation displays
the named choices and cost used/maximum, invalidating the review on a settings
change. Mission renames carry pool targets with them; deletion of a bound mission
and stale pool/route drafts reject. Generated phases remain editable through the
typed phase controls. All 139 Python campaign cases and both hidden Tk workflows
pass; the 21-suite baseline passes in `generated-boss-baseline.log`.

The new recipe uses an input-controlled opening exit, since a player-count check
would leave only one outcome available in a two-player-only campaign. CONT0 is
the high controller byte: holding only Y/fire selects native-11; release selects
native-12. Native controls, damage, boss death and transition services execute
normally. Both alternatives of the same seed-1 pack reach the pulse finale:
city entry 647, arena 1286, clear 1466, complete 1467; return-flight entry 647,
arena 1281, clear 1461, complete 1462. Both pilots deal 180 damage in each finale.
The earlier cost-1 generated route clears the default boss with 110/130 damage
and completes at 1332. The mixed probe now advances host presentation phases to
match the production intermission clock.

Final desktop receipts in `generated-boss-branches/{city-desktop,return-desktop}`
show the same pack reaching both routes: city software/GPU matches all 15
checkpoints and final `feb3bc352acdb481` at 1467; return-flight software ends at
1462 with `2895a985d1f08b50`. All runs have zero checkpoint/path-dispatch errors.
The city fight capture is byte-identical between backends and was inspected.
The current input-controlled recipe with seed 1 and cost limit 1 is independently
verified in `generated-boss-budget-final/probe-verified.log`: city branch,
110/130 arena damage, complete at 1337. Thus the same seed can select the cheaper
boss without removing the finale or altering its route links. These checks reuse
the already built game; only the probe needed an incremental rebuild.

Receipts are under `generated-boss-default`, `generated-boss-pulse`,
`generated-boss-budget-final` and `generated-boss-branches` in the local validation root. Only `probe-verified.log`
and `*-complete.log` are successful native runs. Earlier exhausted recordings
used the obsolete native-boss fixture or incorrect controller timing; they are
retained as diagnostics and do not establish gameplay coverage. Phase snapshots,
program ownership and handoff validation remain covered by the preceding mission
integration. The generator does not establish arbitrary-template balance, new
boss geometry, weak points, the full SF64 demake or human campaign acceptance.


## Runtime validation

The full desktop and native campaign probe build passed in
arena-program-final-build.log. All 21 suites pass in
arena-program-baseline-verified.log, including locked aim during movement,
shielded hits, all fan sizes, unique/ordered phase validation, clustered hits at
adjacent thresholds, live-target fallback, team defeat and natural-death save
continuation. Version-5 checks round-trip every tick through all attack stages,
reject truncated/malformed payloads and retain the largest legal configuration.

arena-program/receipt.json records hidden/silent software at 30/60/120/240 FPS,
including stalls and nine paused frames, plus actual GPU geometry. Both walkers
clear at tick 180 with damage 180/180 and HP 76/64; final 240-tick state is
556f194ea857ae68. Saves and images match, including resume from a locked windup
and retry. Charge at tick 8, open core at tick 20 and final-phase charge at 144
were inspected and match software/GPU. A wireframe cage marks the locked aim
point without covering the pilot; HUD displays phase, target and countdown.

arena-program/options-receipt.json rejects an unprogrammed replay, preset plus
load and preset without combat before opening a window. The save owns the
program and cannot be overridden by a fresh preset flag.
arena-program-legacy/receipt.json retains the prior interior-room final save
and image byte-for-byte. arena-program-campaign-check.log preserves existing
handoff/save tests and rejects an unauthored program inside a campaign archive.
These original receipts cover standalone encounters; the mission/pack/editor
validation above extends them. Broader boss geometry/weak points and complete
campaign acceptance remain open.


## Deterministic patrols

A stationary `boss_program` remains the existing phase list. A moving program
uses `{"phases": [...], "patrol": {"extent": 96, "period": 120}}`.
Extent is 1..512 world units on either side of the center; period is 32..1024
simulation ticks, divisible by four, with speed capped at 32 units/tick.
The triangular patrol starts at center, reaches positive extent after a quarter
cycle, crosses center halfway, then reaches negative extent. Height follows the
terrain at a fixed 256-unit clearance. Position derives from the saved simulation
tick, never the presentation clock. Projectiles and pilot contact use relative
sweeps; render interpolation cannot feed movement back into gameplay.

Routes > Boss phases exposes the patrol checkbox, extent and cycle. Interior
validation rejects the complete swept boss volume crossing any solid, including
all alternatives in generated pools. A patrol requires authored phases; choosing
the empty/default sentry removes movement too. Saves own the exact definition.
Moving saves use version 6; stationary version-5 and older encodings remain
unchanged. Moving campaign packs use SFECPK11; stationary packs retain SFECPK10.

Use `--patrol-sentry` for standalone arenas or the arena example builder.
The branching campaign builder accepts `--arena-finale --patrol-bosses`, adding
a cost-5 patrol alongside default cost 1 and pulse cost 3. The opt-in budget is
1..5 (default 5); recipes without this flag preserve previous seeded choices.
These authored costs are conservative selection weights, not calibrated player
difficulty. Independent weak points and distinct boss geometry remain open.


Patrol validation: `arena-patrol/receipt.json` records software 30/60/120/240 FPS,
paused/stalled presentation, actual GPU geometry, windup resume and retry with
identical images and saves. Both players clear at source tick 192, damage
170/190 and HP 76/64; final 360-tick state is `cf5d734ebb27327e`. The inspected
quarter-cycle capture at tick 30 shows the displaced open core in both views.
`arena-patrol-baseline.log` passes all 21 suites; 142 Python authoring tests and
two hidden Tk workflows also pass. `campaign-patrol-probe.log` verifies exact
campaign continuation and rejects changed patrol ownership. The generated
seed-0 cost-5 recipe in `generated-patrol/probe.log` completes three missions at
tick 1503, including the patrol boss. Device redeployment and broader balance
sampling remain separate gates.

`generated-patrol/desktop/receipt.json` confirms that generated route in software
and GPU window backends: all 16 gameplay checkpoints match, final state
`5bba1e5fda85e70` at tick 1503, no checkpoint/path-dispatch errors. Arena campaign
geometry still uses its software scene within either window backend; standalone
arena validation above exercises actual GPU geometry. The stationary pulse
encounter remains byte-identical to its previous save and image in
`arena-patrol-legacy/receipt.json`. The prior seed-1 branching project and pack
also reproduce unchanged when patrol choices are disabled.


## Independent shield parts

A program object may also contain `weak_points`, with 1..4 entries:
`{"id": 11, "health": 40, "radius": 40, "offset": [-56, -16, -240]}`.
The offset is relative to the core in world units and follows its patrol. IDs
are unique in 1..65535, health 1..1024, radius 16..96, and each offset component
is -512..512. Part spheres must be separated from the 120-unit core and each
other by more than one world unit. Parts are always damageable; all surviving
parts shield the core, which retains its phase-specific vulnerability afterward.
Destroyed parts disappear and no longer collide. Shared attacks continue while
players destroy the shields. Separate part weapons are not yet authored.

Projectile contacts choose the first non-overlapping sphere along their relative
sweep, independent of definition order. Each shot damages one target. Player
credit includes part and core damage, with exact aggregate accounting checked
on restore. Contact with a live part damages pilots. Pausing, patrols, interior
collision clipping, reserve lives and respawn use the existing shared clock.

Routes > Boss phases > Weak points opens typed ID/health/radius/XYZ fields with
add/update/delete and local cancel. Store parts, then store the boss, then apply
the route for the enclosing undo transaction. Shield sentry supplies two front
parts; Pulse sentry resets to the stationary phase-only preset; Default sentry
removes the authored program. Validation checks part separation, interior sweeps
and terrain clearance before committing the boss. Terrain clearance uses the
clipped triangle vertices and diagonal crossings over each swept part bounding
box, so a peak between sample points cannot be missed. This conservatively
reserves the full swept box, rather than allowing the sphere to graze terrain.
Pool validation checks all alternatives, including choices a particular seed would not select.

Weak-point saves use version 7 and store each part's definition and remaining
health. Program-only and patrol-only saves keep versions 5 and 6 byte-for-byte.
Packs containing parts use SFECPK12, with a count and bounded ID/health/radius/XYZ
records after each mission's patrol words; prior layouts remain unchanged.
Campaign checkpoints must match the exact owning program, including part IDs.
`--shield-sentry` selects the standalone or arena-example encounter.
`--arena-finale --shield-bosses` adds the cost-6 variant to generated campaigns;
`--patrol-bosses` may also be enabled. Budgets reserve enough cost to fill all
targets. Cost 6 is an authoring estimate, not a measured difficulty guarantee.


Weak-point validation: `arena-shields-final/receipt.json` passes 16 hidden/silent
runtime cases: software 30/60/120/240 FPS, pause/stalls, actual GPU geometry,
windup and partially damaged-part resumes, and retry. Both pilots contribute
220 damage and survive with HP 76/64; clear tick 180, final 360-tick diagnostic
state `92afc53d5767c04c`. The inspected tick-45 capture shows both parts at 20 HP
and the core still shielded. Diagnostic state now includes patrol settings and
part definitions/health; legacy patrol diagnostic hashes therefore change,
while `weakpoints-legacy/receipt.json` proves old pulse/patrol saves and images
remain byte-identical to their preceding milestones.

`arena-weakpoints-baseline-final.log` passes all 21 suites, including first-hit
ordering, per-player part credit, blocked cores, malformed saves/packs, resume,
terrain peaks and definition ownership. All 144 Python authoring tests and three
hidden Tk workflows pass. `weakpoints-original-ex/receipt.json` retains finite
Original/EX startup checks. `campaign-shields-probe-final.log` checks campaign
windup/recovery/part ownership and transitions. `generated-shields/probe-verified.log`
completes a generated cost-6 seed-1 route at tick 1467; its desktop receipt has
15 matching software/GPU checkpoints, final `e396374faeca84a5`, with no checkpoint
or path-dispatch errors. `desktop-final/receipt.json` repeats software after the
clearance fix and matches that trace. The earlier `probe.log` used an obsolete
branch input recording and is superseded by `probe-verified.log`.

This adds shield parts to the shared boss templates. Part-specific attacks,
more varied body models, measured difficulty calibration, broader seed coverage
and complete-campaign human acceptance remain open.

## Whole-route boss budgets

The variation generator accepts optional `boss_route_budget` (integer 1–256000)
with `boss_choices: true`. CLI authors can add `--boss-choices --boss-route-budget 10`;
the variation editor exposes **Boss cost per route**, blank by default. Review
shows the selected route range and cap, and changing it invalidates the saved
review. The setting is recorded in generator metadata version 8. Omitting it
retains the existing version and seed output.

Selection runs after optional route construction/permutation. It starts with the
cheapest cost for every target across every pool. Before each seeded choice it
reserves that complete assignment, filters alternatives against both the pool
budget and the maximum declared route cost, then commits the selected cost.
Mutually exclusive branches are alternatives, not a sum of all installed bosses.
Every arena mission must have a pool; a positive-cost repeatable boss route is
rejected as unbounded. An impossible cheapest assignment is rejected before any
output is written. No bosses are omitted or retried to satisfy the cap.

These remain authored estimates: native combat is unpriced, declared fallback
exits are included, and neither measured difficulty nor player reachability is
certified. Cost caps complement playtests rather than replacing them.

Validation: all 165 campaign tests pass in `route-budget-all-tests.log`, including
branch-versus-total costs, cross-pool reservation, constructed routes, order and
seed reproducibility, source preservation, unpriced/repeatable encounters and
invalid/impossible caps. `route-budget-editor.log` passes the hidden editor
review/save/stale-review/invalid-entry workflow. `route-budget-relay-receipt.json`
records two compiled Sentry Relay examples: cap 9 selects route cost 9; cap 10
selects cost 10 and produces the byte-identical previously runtime-verified seed-0
pack (SHA-256 `04c7713008e7ef14741f3105ca3cd9844c45c4c63207232a04092c645c9a4fda`).
The cap-9 pack is compile-validated, not newly gameplay-accepted. No Android
rebuild is needed for this offline authoring change.

### Budgeted relay gameplay

The cap-9 Sentry Relay now clears both branches in the native campaign verifier.
The main branch completes five missions at tick 1898; the alternate completes at
1869. Both pilots damage each boss: room 130/110, ridge 180/180, final patrol
170/190. The verifier also checks authored terrain/interior state and programmed
arena checkpoint restoration. Local evidence is
`route-budget-relay-9/probe.log` and `alternate-probe.log`, with their newly
recorded input streams.

The first desktop attempt used the old `sentry-relay-0/complete.inputs`, which
ends at 1467 and is not the verified original relay fixture. Its failure is
retained in `route-budget-relay-9/runtime`; it provides no campaign-clear evidence.
The new recording is `route-budget-relay-9/verified.inputs`. Use the separate
`verified-runtime` receipt for the final desktop comparison.

The final hidden/silent desktop software and GPU-window runs both clear at tick
1898, matching all 19 checkpoints and final state `c88ffff3c71ff17e`, with no
checkpoint or native-dispatch errors (`verified-runtime/receipt.json`). Arena
geometry remains software-rendered inside either window backend. The cheaper
cost-9 route takes 12 more logic ticks than the verified cost-10 shield route
under these fixture controls: authored cost is not a monotonic clear-time rating.
Human handling and broader balance calibration remain open.

## Relay boss-combination coverage

`tools/fork-relay-matrix.py` selects one seed for each of the eight boss
combinations found among seeds 0-31, then executes both declared native branches.
The native simulation verifier checks five mission clears, the intended branch,
both pilots damaging each of three arena bosses, authored geometry and in-fight
arena snapshot restoration. It records source/checker/input/pack hashes and
retains complete route recordings. All 16 cases pass in
`relay-boss-matrix/receipt.json`. Tests use no windows or audio.

| Seed | Room | Ridge | Final | Cost | City branch ticks | Return-flight ticks |
| --- | --- | --- | --- | --- | --- | --- |
| 25 | default | patrol | patrol | 11 | 1906 | 1877 |
| 3 | pulse | patrol | patrol | 13 | 1986 | 1957 |
| 11 | default | pulse | patrol | 9 | 1898 | 1869 |
| 6 | pulse | pulse | patrol | 11 | 1978 | 1949 |
| 1 | default | patrol | shields | 12 | 1894 | 1865 |
| 15 | pulse | patrol | shields | 14 | 1974 | 1945 |
| 0 | default | pulse | shields | 10 | 1886 | 1857 |
| 9 | pulse | pulse | shields | 12 | 1966 | 1937 |

The branch fixture joins verified opening controls at tick 647 to controls for
the generated destination environment. It does not assume a seed keeps exit
names attached to the same branch. Every case independently checks the actual
second mission visited. This is one representative per boss combination, not
exhaustive seed coverage or human-controller acceptance. The tick totals include
native missions and use fixed test controls; they are not difficulty ratings.

The cost-14 combination (seed 15: pulse room, patrol ridge, shield final) also
passes hidden/silent desktop software and GPU-window replay on its return-flight
branch. All 20 checkpoints match, with final state `bbe5ea980b0f2f11` at tick
1945 and no checkpoint or native-dispatch errors. Evidence is
`relay-boss-matrix/high-cost-runtime/receipt.json`; the source recording is
`seed-15/native-11-verified.inputs`. Arena geometry is software inside either
window backend. This adds a second renderer-checked combination alongside the
cheapest and original relay evidence; the other combinations have native-only
checks in this matrix.
