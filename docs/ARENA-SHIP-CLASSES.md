# Arena ship handling classes

Production vehicle requirements now use a detachable Arwing docking into separate
mech, tank and submarine bodies; see [Dockable vehicles](DOCKABLE-VEHICLES-DESIGN.md).
The transformation behavior documented below is the existing legacy prototype.

Three original handling profiles extend the opt-in two-player arena. They are not
imports of SF2 code or exact SF2 tuning. Each pilot owns its selected class for
flight, transformation, walker movement, respawn, retry and saved continuation.
Weapons, health, collision dimensions and the existing ship/walker meshes are
shared. Balanced retains the historical behavior.

| Profile | Flight min / cruise / boost | Flight turn | Flight acceleration | Boost cost | Walker forward / sprint | Walker turn |
|---|---|---|---|---|---|---|
| Balanced | 12 / 24 / 40 | 512 | 2 | 2 | 8 / 16 | 1024 |
| Interceptor | 16 / 30 / 48 | 640 | 3 | 3 | 6 / 12 | 768 |
| Sentinel | 8 / 20 / 32 | 384 | 2 | 2 | 10 / 20 | 1280 |

Speeds and acceleration are world units per fixed simulation tick; turns use
65536 units per revolution. Gameplay remains 20 Hz. Flight pitch steps are
256/320/192 for Balanced/Interceptor/Sentinel. Walker reverse speed equals its
normal forward speed. Walker aiming and sprint energy rules remain shared.
Takeoff resumes at the selected class's minimum flight speed.

Select with `--arena ASSETS.BIN --p1-ship interceptor --p2-ship sentinel`, optionally
with `--boss`, terrain, interiors or a programmed sentry. Non-default class names
appear beside each pilot's boost gauge. Saved sessions own their choices; class
options cannot be combined with `--load`. Arena retry retains both choices.
Authored interception scenarios can also declare the two fleet classes, selected
in their editor and retained by library launches and Continue. Native linear
campaign class selection and touch menus remain separate integration work. Shared
strategic travel still uses the scenario's fleet speed; classes affect each pilot's
encounter movement.

## Persistence and replay contract

Balanced states retain their historical version-1 through version-7 encoding and
replay identities. A non-default pilot uses version/rules 8 with three prefix
bytes before the previous payload: underlying layout version, P1 class, P2 class.
Class IDs are 0 Balanced, 1 Interceptor, 2 Sentinel. The existing manifest, bounded
length, mode, checksum and state validation still apply. Unknown classes, invalid
underlying layouts and a redundant all-Balanced version-8 envelope are rejected.
Class-specific speed bounds are checked before restoring live state.

Non-default replay identities append `_SHIPS_V1_P1_P2` to the existing flight or
boss identity, using numeric class IDs. Missing or different class selections
therefore cannot silently play the recording under different movement rules.
Diagnostic state hashes include non-default classes, while historical Balanced
hashes stay unchanged. Presentation uses each class's walker turn/takeoff values;
changing classes between snapshots prevents pilot interpolation across that change.

## Validation

The source checks exercise independent cruise/turn/boost costs, walker speeds and
turns, takeoff, invalid-state atomicity, cadence equivalence, version-8 flight and
all boss-program layouts, checkpoint continuation and class-preserving respawn.
Runtime verification uses the existing hidden/silent arena, walker and stationary
turn batches with `--ship-classes`. Physical handling and class balance still need
playtesting; no exact SF2 balance or complete campaign support is claimed.

The complete desktop build passed (`ship-classes-runtime-build.log` and final
bounds-check rebuild `ship-classes-runtime-final-build.log`). All 25 baseline
suites passed; a final walker-model bounds correction also passed the view suite.
The initial save-test variable-name collision was corrected before these checks.

Local hidden/silent runtime receipts:

- `ship-classes-flight/receipt.json`: mixed-class flight at 30/60/120 FPS,
  pause/stalls, record/replay and wrong-class rejection; state `bffbef938e8a773c`.
- `ship-classes-walkers/receipt.json`: both pilots clear at tick 80 with 120 damage
  each and 88 HP; 30/60/120/240 FPS, GPU geometry, tick-30 saved continuation and
  takeoff pass. Final state `3ab61c9b0c42da2f`. `retry-receipt.json` confirms retry
  retains classes and reproduces the fresh encounter save exactly.
- `ship-classes-turn/receipt.json`: different stationary turn rates, independent
  stopping, software/GPU output, four presentation rates, pause/stalls and saved
  continuation match. Tick-18 state `fb173f1f8451e493`; positions stay fixed.
- `ship-classes-legacy/receipt.json`: the Balanced authored interception demo's
  final save remains byte-identical; overriding classes on load is rejected;
  Original and EX pass hidden 120-frame campaign-menu startup checks.

Class HUD and walker captures were inspected. The walker batch initially read
version 8 as though every payload contained vehicle fields, mislabeling a valid
flight-only takeoff save. The reader now follows the embedded layout version;
all eight already-completed runtime outputs were revalidated without repeating
those runs. This was a test-reader error, not a takeoff failure.

## Authored fleet ownership

Interception JSON accepts optional `ship_classes`, a pair of lowercase class
names in P1/P2 order. Omitted or all-Balanced choices retain `SFEINT01`; non-default
choices use `SFEINT02`, with two class-ID bytes immediately after the magic and
before the existing strategic data. The encounter bank remains unchanged.
The graphical Scenario tab exposes both choices and commits them with the other
form edits. Invalid names/counts are rejected before saving or compiling.

Classes belong to the strategic definition, so every intercepted encounter uses
the same pair. Combined checkpoint version/rules 2 prefixes those IDs to the
existing payload; Balanced retains version/rules 1 byte-for-byte. Active combat
uses the arena version-8 codec, while encounter-bank definitions stay canonical
and independent of the fleet choice. Restore rejects changed fleet definitions
or active pilots whose classes disagree with that definition before changing
live state. Redundant all-Balanced version-2 packs/checkpoints are rejected.

The full desktop build and all 25 baseline suites pass. Hidden editor output
matches CLI compilation (474 bytes). `fleet-classes/runtime/receipt.json` records
two boss clears with Interceptor/Sentinel at tick 600, home health 70 and state
`5c3f9f6948ec2462`; 30/60/120 FPS and fresh-process midfight continuation produce
the same final save. The inspected encounter capture shows each pilot's class.
`fleet-classes/rejection/receipt.json` rejects 23 malformed packs, including
unknown and redundant class declarations. Library New Game and Continue match
direct launch, and changed-definition Continue preserves the existing save.
Original/EX menu startup checks pass. `fleet-classes/legacy/receipt.json` confirms
the old Balanced scenario still produces its byte-identical historical save.
These checks are desktop software-window coverage, not mobile or human balance
acceptance.
