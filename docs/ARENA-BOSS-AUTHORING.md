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
4. Feed reviewed program templates into campaign generation and explicit boss
   selection/budgets. Validate branch conditions and objective reachability.
5. Extend encounter types to movement, independent weak points and distinct
   authored geometry/telegraphs. The Corneria branch and full G08 campaign gates
   require content beyond retuning one crystal.

Human handling and complete campaign playtests remain explicit roadmap gates.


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
