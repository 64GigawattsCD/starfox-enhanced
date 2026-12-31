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
cannot override a loaded checkpoint. Campaign restores currently reject programs
until mission records can validate ownership.

## Delivery sequence

1. Implemented and validated: standalone phases, telegraphs, save continuation,
   both-player clear, retry and legacy equivalence (evidence below).
2. Add optional mission boss records, a required capability, bounded canonical
   pack encoding and exact mission/program checkpoint validation. Keep the
   unprogrammed pack encodings unchanged.
3. Add typed phase editing, stable IDs, useful validation, undo/redo, bulk export
   and lossless preservation of native records, terrain and interiors.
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
This is standalone encounter infrastructure. Mission/pack/editor authoring is
still the next delivery step; broader boss geometry/weak points and complete
campaign acceptance remain open.
