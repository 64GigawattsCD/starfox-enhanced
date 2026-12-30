# Native pickup adapter audit

This audit narrows G06 pickup work using the existing local companion and the
previously pinned EX source. The bomb fixture establishes P1 collection and
exposes a P2 collection failure in unmodified EX; the opt-in repair below now
passes both collectors. Seeded supply pools now select reviewed bomb/none slots
within authored opportunity counts. Laser/wireframe now have opt-in collector
repairs and runtime coverage below. Typed laser/wireframe supplies and mixed
supply pools are now available with the reviewed native policies.

## Checked inputs

- EX manifest 4133128257, image CRC32 3852125214.
- Local GASTRATS.ASM from the EX pin recorded in
  [the co-op audit](EX-COOP-AUDIT.md): b5e2d837a15a72a532cd019bfe332b7a4b660924.
- The real campaign compiler, using the combined authored-stage source and one
  inserted ordinary native spawn at X=0, Y=-200, Z=2000, delay=0.

Reproduce the binding inventory without copying assets:

```text
python tools/campaign/pickup_audit.py PATH/TO/Starfox-Assets.BIN
```

The tool checks exported symbols against all 256 entries of SHAPES and ISTRATS,
including multiple exported values for a name. Symbol existence alone does not
establish native map spawn support. It prints metadata/table slots only and
explicitly marks collection as untested.

## Native map spawn boundary

| Candidate | Shape / strategy | Table slots (shape / initializer) | Real compiler result |
|---|---|---|---|
| Bomb | ITEM_5 / ITEM5_ISTRAT | 148 / 172 | Compiles, 827-byte fixture |
| Wireframe power-up | ITEM_6 / ITEM6_ISTRAT | 149 / 173 | Compiles, 832-byte fixture |
| Laser / wing repair | ITEM_7 / ITEM7_ISTRAT | 150 / 174 | Compiles, 843-byte fixture |
| Standalone repair | ITEM_4 / ITEM4_ISTRAT | Neither bound | Rejects shape outside native map table |
| Small health | ITEM_3 / ITEM3_ISTRAT | Shape absent; initializer unbound | Rejects missing shape binding |
| Extra life | MYSHIP_4 / ITEM0_ISTRAT | 2 / unbound | Rejects initializer outside native table |

Bomb now has a reviewed typed template and collection coverage below. Wireframe
and laser/wing repair remain spawn candidates, not approved pickup templates.
The unsupported entries need a different native/host adapter; bypassing the
compiler's table checks would not make them ordinary native map spawns.
Local receipts: pickup-binding-audit.json and pickup-compile-check.json in the
existing validation directory. The compiler check exercised all six candidates;
no game was launched or private asset bundle copied for these checks.

## Source-level co-op observations

GASTRATS.ASM collection paths differ; do not assume one collector/reward policy:

- ITEM5 checks P1 and the activated P2 ship. Its reward block updates P1's bomb
  count and also the P2 count when two-player mode is active, with native caps
  and god-mode conditions. Test whether the actual port preserves this shared
  reward behavior and whether either player can collect independently.
- ITEM6 checks both players and changes wireframe/shield state through P1 and
  P2 fields. Verify ship transformation, later restoration and P2-dead cases.
- ITEM7 checks both players, but its repair/laser block primarily uses P1 wing
  and ship flags. The host may derive P2 upgrades from shared state; this audit
  does not prove collector-specific or shared rewards in the running game.
- ITEM0 checks both players but increments LIVES in the inspected source. No
  LIVESTWO increment appears in that reward block. Verify host/native behavior
  before deciding whether an Enhanced-only ownership adjustment is needed.
- ITEM3 checks P1 and adds health to the P1 body object in the inspected routine;
  it is not an established co-op healing adapter.

These initial observations alone do not establish runtime behavior. Preserve
Original and existing EX behavior until an explicit campaign adapter defines any
changed reward policy.

## Bomb collection regression

Recipe version 5 adds `--bomb-pickup`, inserting ITEM_5 / ITEM5_ISTRAT at
X=0, Y=-150, Z=1600 before the single-boss approach. The 834-byte fixture uses
campaign ID ex-bomb-collection. It changes authored content, not native pickup
code. Reproduce it against the checked companion:

```text
python tools/campaign/example.py PATH/TO/Starfox-Assets.BIN NEW-DIRECTORY --id ex-bomb-collection --bomb-pickup
starfox_ex_coop_check PATH/TO/Starfox-Assets.BIN LEVEL1_1 3500 60 --campaign NEW-DIRECTORY/campaign.sfcp --bomb-pickup-player 1 --input-at 450:1:128 --input-at 360:2:128 --observe-path-boss BOSS_A_1 --require-clear --record P1.inputs
```

The two timed A presses spend one bomb per player after native initialization.
The pilot steers the chosen collector toward the item and the other player away.
It writes controller input only. The observer requires both resource counts to
increase by one while the same item changes strategy or is removed, with only
the intended collector in its pre-collection contact neighborhood. That
neighborhood includes observed one-tick motion; the collection flash's relocated
position is never used as evidence. Post-collection save/restore must be exact.

- P1 collects at tick 560: both counts rise from 4 to 5. State restoration
  passes, then both players defeat the boss and clear at 647. Native final state
  is 694c33b7c3198620, with 462 both-alive and 252 independent-input ticks.
  A 120-FPS replay with presentation stalls produces the same state and passes.
- Software/GPU desktop replays agree at all seven checkpoints and clear at 647,
  final state b2d761b40cb79798, without checkpoint or path-dispatch errors.
- Changing the collector to 2 reproduces a failure: at tick 560 P2's item delta
  is (19,-4,4), while P1's is (347,9,124); both bomb counts remain 4. The stage
  still clears at 649, but `--require-clear` correctly fails with
  `Expected bomb outcome was not observed: collect`. A recorded-input replay repeats
  the failure. This is not a passing P2 pickup test.

The pinned ITEM5_STRAT performs consecutive searches for playertwo1 and
player2shparwing. find_object_l advances the search cursor after a match.
This appears to require both shapes instead of accepting either shape and is
the next repair candidate; the precise compiled path still needs confirmation
before changing game behavior. No native fix is included in this milestone.

Local receipts: bomb-contact-player-{1,2}.log, bomb-refined-player-{1,2}.inputs,
and bomb-desktop-player-1/receipt.json. Tests ran hidden and silent. Initial
attempts with full inventories or a bomb press before initialization are not
collection passes; the short fixture also cannot satisfy the probe's later
pause scenario. Cap, missed-item, P2-dead and restoration-before-collection cases
remain open, alongside the P2 repair.

## Implementation gate

The directly bound bomb pickup now has the coverage recorded below: isolated
P1/P2 collection with resource effects, caps, misses, lifecycle cases, state
restoration and replay. The ordinary two-player collection also matches across
software/GPU rendering. Disappearance alone never proves collection. Typed
spawn-pickup commands now expose bomb/none supply slots in the editor and compiler;
see the [project format](CAMPAIGN-PROJECT-FORMAT.md). Supply pools now provide
seeded bomb/none choices and bounds on enabled slots. Laser/wireframe policies still need separate validation before
those types can join the choices. This is not approval of arbitrary native items.

## Opt-in EX bomb collector repair

Projects can declare `ex-bomb-collector` in required_mechanics. This replaces
only the 50-byte non-multitap P2 lookup in ITEM5_STRAT, within the selected pack.
It first searches for the normal P2 ship; on failure it resets the list cursor
and searches for the alternate P2 ship. Either result proceeds to the existing
native distance checks. Missing both still branches to the native no-item path.
Native resource caps, shared rewards, god-mode handling, sound and flash remain
in control. This applies to all native bomb pickups in that pack, not just the
authored example. Original and packs without the option receive no repair.

The adapter checks the pinned manifest/CRC, exported routine and list bindings,
both shape bindings and all original instruction bytes. It preserves instruction
span length and restores A8 at the joined result check. Conflicting authored
edits and unsupported layouts fail compilation. It does not require a new pack
format or a runtime executable change.

```text
python tools/campaign/example.py PATH/TO/Starfox-Assets.BIN NEW-DIRECTORY --id ex-bomb-collector-repair --bomb-pickup --repair-bomb-collector
```

Use the probe command above with this pack and `--bomb-pickup-player 2`.
The 948-byte recipe 6 output reproduces the tested pack exactly:

- P2 collects at 559: counts 4,4 to 5,5, exact state restoration, then boss/stage
  clear at 648. Both players remain alive for 463 ticks, with 255 independent-input
  ticks. Native final state c4f3578d1b2e38bb also matches a 120-FPS/stalled replay.
- P1 still collects at 560 and clears at 647, with exact state restoration;
  native final state 51c60c3362405b7b.
- P2 software/GPU runs match seven checkpoints and clear at 648, final state
  8014b1b75077d366, without checkpoint or path-dispatch errors.
- All 16 baseline tests pass, including rejection of unsupported Original use,
  missing companion compilation, changed instructions and bad symbol bindings.
  A real-companion check rejects an overlapping field edit. Default and
  unrepaired recipe outputs remain byte-identical to their prior fixtures.

Receipts: bomb-repair-player-{1,2}.log, bomb-repair-replay.log,
bomb-repair-desktop/receipt.json and bomb-repair-baseline.log. Tests ran hidden
and silent. The extensions below add cap/miss, alternate-ship and temporary-death
coverage. The removal section completes the current bomb fixture's lifecycle
matrix; typed pickup randomization remains to be implemented.

## Caps, misses and resource policy

The native probe accepts `--bomb-outcome collect|capped|miss`, defaulting to
collect. Capped collection requires the same live item to enter FLASHPLAYER_STRAT,
an isolated intended collector, at least one inventory already at five, and each
result equal to min(5, previous+1). Disappearance alone cannot pass this check.
Miss steers both players away and requires the live item to travel from ahead
of both ships to more than 200 units behind both, with neither resource count
changing and no collection flash. The normal stage/boss-clear gate still applies.

Every pickup run now also saves/restores when the live item is first observed,
at tick 525 in this fixture, before either collection or passage. Restoration
must preserve the serialized state exactly; subsequent gameplay uses the restored
instance. Collection still checks a second restoration after the reward.

Using the repaired pack, the following controller-driven cases pass:

| Case | Collector | Timed A presses | Counts before / after | Event / stage clear | Native final state |
|---|---|---|---|---|---|
| Both capped | P2 | None | 5,5 / 5,5 | 559 / 650 | 7f23ac2861834bbb |
| P1 capped | P2 | 360:2:128 | 5,4 / 5,5 | 559 / 648 | a0f7fee8569ba89a |
| P2 capped | P1 | 450:1:128 | 4,5 / 5,5 | 560 / 647 | eaa2056f8dfcdec3 |
| Capped P1 collects | P1 | 360:2:128 | 5,4 / 5,5 | 560 / 647 | 1826e00e62a2b7cf |
| Capped P2 collects | P2 | 450:1:128 | 4,5 / 5,5 | 559 / 650 | 254fd61c07114036 |
| Miss | Neither | 450:1:128 and 360:2:128 | 4,4 / 4,4 | 569 / 660 | b1be1efcae528606 |

Both-capped and miss recordings reproduce their exact final states at 120 FPS
with presentation stalls. The prior normal P2 collection recording also matches
c4f3578d1b2e38bb with the new pre-collection restoration. Asking that normal
4,4-to-5,5 recording to prove a capped outcome correctly exits 1 despite clearing
the stage. The probe does not credit a merely successful stage as cap coverage.

Receipts: bomb-outcome-{both-capped,p1-capped,p2-capped,miss}.log and .inputs;
bomb-outcome-{p1-capped-collector,p2-capped-collector}.log and .inputs;
bomb-outcome-replay-{collect,capped,miss,wrong-capped}.log. The probe target rebuilt
successfully; these hidden, silent native tests change no runtime or pack bytes.
Renderer coverage remains the prior repaired P2 software/GPU replay, not a claim
that every new outcome was separately replayed on both renderers.

For the upcoming pickup randomizer, this establishes one native bomb pickup as
a shared resource opportunity: with both players alive, each receives up to one bomb,
independently capped at five. A capped collector does not prevent the other
player receiving a bomb, and a fully capped team still consumes the pickup.
Authoring budgets should count placed supply opportunities, while difficulty
estimates account for zero to two actual inventory increments and missed items.
Do not assume guaranteed supply from a placement or make collector-owned rewards
the default. The lifecycle checks below extend this policy to a temporarily dead
or permanently removed P2.

## Alternate ship and temporary native death

`--bomb-alternate-ship` sets the native SHPMODE preference before gameplay starts.
It does not replace an object shape directly. The probe requires EX to spawn
P2's PLAYER2SHPARWING shape (0xcbc0) before accepting collection evidence, thereby
exercising the repair's alternate lookup after the normal shape is not found.
With P2 collecting, counts rise 4,4 to 5,5 at 559 and the stage clears at 648.
Both players are alive for 463 ticks, with 255 independent-input ticks. The
120-FPS/stalled replay matches native state 52753e917c292d2c. Receipts:
bomb-lifecycle-alternate.log/.inputs and bomb-lifecycle-alternate-replay.log.

`--bomb-p2-knockout-at 500` is an explicit test fault, separate from the normal
controller-only pickup tests. It changes P2's health to zero once, then leaves
death handling, lives, resource counts, respawn delay and revival to native EX.
It requires P1 as collector, observed native death, zero HP and PTWODEAD at the
collection event, followed by an observed native revival before the final check.
It does not synthesize a death flag, edit lives or inject a reward.

The repaired fixture enters native death at 501. P1 collects at 560 while P2
has zero HP and PTWODEAD is set; both bomb counts rise from 4 to 5. P2 revives,
with the native death flag cleared at 562, and the stage/boss clears at 653.
There are 408 both-alive ticks and 272 independent-input ticks. The 120-FPS/stalled
replay matches native state b4c9a72e2a1aab57. Receipts:
bomb-knockout-original-repair.log/.inputs and bomb-knockout-replay.log.
This establishes that a living P1 can collect while P2 waits to respawn, with
the existing shared reward applied to P2's inventory during that delay.

Run either scenario with the repaired pack and the usual A presses
450:1:128 and 360:2:128. Add the same alternate-ship or knockout flag when replaying;
the input recording does not encode test setup flags. The alternate-ship preference
and injected knockout were tested natively, not through a desktop replay.

The pinned source also contains a left+A+Start P2 death shortcut, but one-tick
and three-tick attempts did not trigger death in this runtime. Those diagnostic
runs are not death coverage. No conclusion about the shortcut's cause is claimed.
The removal case below extends this coverage. Other selectable EX ship models
and wireframe/laser pickup policies remain separate work. These tests do not enable
pickup randomization or close whole-campaign acceptance.

## Exhausted and removed P2

The knockout option is repeatable, with up to 16 distinct ascending ticks.
`--bomb-p2-removed` requires native life exhaustion and retirement of the actual
P2 object generation before the pickup. Each injected zero-HP fault must consume
exactly one native life. The check counts every native death and revival, requires
the whole schedule to execute, and rejects a changed player pointer while the
original object remains alive. It never writes life counts or removes the object.
P2 identity in this fixture includes its generation, so a reused slot cannot
become a player merely because PLAYPTTWO still points there.

Use the repaired bomb fixture, P1 as collector, `--input-at 450:1:128`, and:

```text
--bomb-p2-removed --bomb-p2-knockout-at 200 --bomb-p2-knockout-at 300 --bomb-p2-knockout-at 400 --bomb-p2-knockout-at 500
```

EX consumes lives 4 to 3 to 2 to 1 to 0 at ticks 201, 301, 401 and 501.
The first three deaths revive at 262, 362 and 462; the last removes P2 at 501.
P1 collects at 560 and finishes the boss/stage at 701. There are 315 both-active
and 135 both-alive ticks before removal, with 136 independent-input ticks.
The recorded-input replay at 120 FPS with stalls matches b317c8c37450f999.
At 579 the retired slot is reused by shape 0x8fc8, correctly excluded from
player movement, health, collection proximity and revival evidence.

The native collection block leaves PLAYERTWOACTIVATED set after this removal.
Consequently the pickup changes bomb counters from 4,0 to 5,1, even though P2
has no lives or live object. This does not revive P2. Supply estimates must not
treat that unused counter increment as an award to a living teammate. The
opt-in adapter retains this native reward behavior; it repairs lookup only.

Omitting the last knockout leaves P2 alive with one life. A fresh capped-outcome
run still reaches a valid isolated P1 collection, then correctly rejects the
claimed removal with `Pickup occurred before native P2 exhaustion and removal`.
The prior temporary-death recording also passes the strengthened per-death
life checks and retains its exact final state.

Receipts: bomb-removal-exhausted.log/.inputs, bomb-removal-replay.log,
bomb-removal-missing-final-death.log and bomb-removal-temporary-replay.log.
The native probe rebuilt successfully. These are hidden, silent, explicitly
fault-injected lifecycle tests; no new desktop renderer claim is made and no
runtime or campaign-pack bytes changed. The tested bomb matrix now supports
implementing its typed supply option; it does not establish policies for other
pickup types, ship models or whole campaign resource balance.

## Laser and wireframe collector repairs

The next native fixtures replace only the bomb spawn with ITEM_7/ITEM7_ISTRAT
or ITEM_6/ITEM6_ISTRAT, at the same (0,-150,1600) position. Both unrepaired
P2 runs reach a close item delta (26,-4,4) at 560 while P1 stays (349,9,124)
away, then lose the item at 572 without reward. Both stages still clear at 649;
the collection assertion correctly fails. P1 collects both at 560. Laser changes
PSHIPFLAGS2 from 0 to 1. Wireframe changes both players' wire flags to 2, both
shield fields to 1 and CURR_SHIP from 0 to 1, but leaves P2's model at 0xb3c4.
The final probe rejects that incomplete wireframe outcome despite its flags.

Two separate, explicit EX capabilities repair the pinned instructions:

| Mechanic | Native sites, 50 bytes each | Scope |
|---|---|---|
| ex-laser-collector | 0x13cc92 | ITEM7 P2 collection lookup |
| ex-wireframe-collector | 0x13c102, 0x13c26c | ITEM6 P2 collection and model-change lookups |

Each accepts the normal P2 shape, otherwise restarts the native search for the
alternate Arwing shape. Expected bytes, strategy addresses, search symbols,
manifest and CRC are checked before compilation. Conflicting patches reject.
Original rejects these capabilities. Native proximity checks, weapon/wing-repair
selection, shield behavior, sound and item removal remain in control. Existing
bomb repair bytes and its recorded gameplay trace remain unchanged.

Reproduce with recipe 9 (omit --repair-upgrade-collector for the negative fixture):

```text
python tools/campaign/example.py ASSETS.BIN NEW-LASER --id ex-upgrade-laser --upgrade-pickup laser --repair-upgrade-collector
python tools/campaign/example.py ASSETS.BIN NEW-WIREFRAME --id ex-upgrade-wireframe --upgrade-pickup wireframe --repair-upgrade-collector
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-LASER/campaign.sfcp --upgrade-pickup laser --pickup-player 2 --observe-path-boss BOSS_A_1 --require-clear --record P2.inputs
```

Use wireframe in both paths/options for its run, and --pickup-player 1 for P1.
The probe steers with controller input only, checks isolated contact before the
item moves/removes, requires the native reward transition, and restores saved
state exactly before and after collection. Wireframe additionally requires P2's
actual WIREPLAYERTWO model (0x9f08). It is not a shield-damage or projectile test.

| Repaired case | Collection / clear tick | Native final state |
|---|---|---|
| Laser P1 | 560 / 647 | cc14ab0f5dead7f1 |
| Laser P2 | 559 / 645 | eb5d87342d80ed24 |
| Wireframe P1 | 560 / 647 | 3d63aa1eff033a66 |
| Wireframe P2 | 559 / 650 | f46271ada0f913a2 |

Both P2 recordings reproduce at 120 FPS with stalls. Software/GPU traces agree
at seven checkpoints each, with no checkpoint/path errors: laser final
2bf0cbf7ad9b1f40 and wireframe b9e3b3a5fbcc5ae1. The recipes exactly reproduce
the tested 940-byte laser and 1052-byte wireframe packs (unrepaired 832/836).
All 16 baseline suites pass, including Original/source-only rejection and
changed-instruction/binding guards. Receipts in the existing validation tree:
upgrade-{laser,wireframe}/{player-1.log,player-2.log,repaired-player-1.log,
repaired-player-2.log,repaired-replay.log,desktop/receipt.json},
upgrade-wireframe/unrepaired-model-replay.log, upgrade-bomb-regression.log and
upgrade-baseline.log. upgrade-compile-receipt.json also verifies all adapters
compile together and every upgrade repair site rejects a conflicting field edit.
The earlier wireframe P1 log checked flags only; the
unrepaired-model replay is the authoritative negative for the final observer.
All runs were hidden and silent.

Laser ownership needs care: GASTRATS passes P2's WEAPONNUMBERPTWO into the shared
DOFIREPLEASE routine; GSTRATS's normal-weapon branch reads P1's double/beam flags.
That supports a shared default-weapon interpretation, not independent laser
levels. Runtime projectile behavior, beam progression, wing damage, nondefault
weapons, repeated/missed upgrades, dead/removed P2 and shield exhaustion/restoration
still need coverage. The lookup repair accepts only the two reviewed Arwing
shapes; a P2 already transformed to wireframe or another ship needs a broader
collector policy before mixed pickup randomization. These fixtures do not close
whole-campaign upgrade balance or expose new typed supply kinds.

## Active-player identity collector

The explicit ex-player-pickups capability replaces all four reviewed lookup sites
with a 50-byte active-list scan. It preserves the pickup's X register, finds the
object whose pointer equals PLAYPTTWO, and requires its full 24-bit
TWOPLAYER_STRAT address. Successful Y is that object regardless of shape; failure
clears Y and takes the original native failure branch. Accumulator width returns
to 8 bits, index width remains 16 bits, and stack pushes/pops balance. A stale
pointer, an object removed from the active list or a reused slot running another
strategy cannot become the collector. No actor positions or resource values are
written by the lookup. It relies on the native active list's normal integrity.

Manifest, CRC, original instruction bytes and all list/pointer/strategy bindings
are pinned and checked. When selected together with older collector capabilities,
this adapter replaces their regions once; it does not layer overlapping patches.
Typed bomb/none supplies accept it as their dependency. Original rejects it, and
projects without the capability retain their previous compiled bytes. Native
proximity and reward rules remain in control. The strategy check intentionally
identifies the active native P2 strategy, not arbitrary future walker/vehicle
strategies; those need an explicit adapter update when implemented.

The probe's --check-pickup-identity mode executes the actual emitted bytes in the
65C816 core with synthetic WRAM and stops before native proximity/reward code.
Across all four sites, 36 cases cover empty lists, null/missing pointers, reused
objects, both halves of a 24-bit strategy mismatch, and first/middle/last list
positions with wireframe and arbitrary shapes. They verify found/missing Y,
preserved X/data bank, accumulator/index widths and stack balance. This is CPU
execution evidence, not just a byte-pattern comparison. Receipt:
pickup-identity-cpu.log.

Recipe 10 adds controller-driven wireframe-to-bomb and wireframe-to-laser stages.
Both require P2 to collect wireframe first and remain the actual WIREPLAYERTWO
model when approaching the second pickup. No ship, health or reward fault is
injected. With the older shape repairs, wireframe collects at 559 but the second
pickup is missed and the final collection assertion fails. With identity lookup,
wireframe collects at 559 and the second pickup at 609, with isolated contact
and exact saved-state restoration before/after each collection.

~~~text
python tools/campaign/example.py ASSETS.BIN NEW-BOMB --id ex-wireframe-then-bomb --bomb-pickup --repair-bomb-collector --pickup-after-wireframe --player-pickups
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-BOMB/campaign.sfcp --pickup-player 2 --pickup-after-wireframe --input-at 450:1:128 --input-at 360:2:128 --observe-path-boss BOSS_A_1 --require-clear --record BOMB.inputs
python tools/campaign/example.py ASSETS.BIN NEW-LASER --id ex-wireframe-then-laser --upgrade-pickup laser --repair-upgrade-collector --pickup-after-wireframe --player-pickups
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-LASER/campaign.sfcp --upgrade-pickup laser --pickup-player 2 --pickup-after-wireframe --observe-path-boss BOSS_A_1 --require-clear --record LASER.inputs
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-BOMB/campaign.sfcp --check-pickup-identity
~~~

Bomb counts change 4,4 to 5,5 while P2 stays wireframe. Laser changes PSHIPFLAGS2
from 2 to 3, retaining the wire bit while adding double laser. Native
FLASHPLAYER_ISTRAT removes the item immediately when CURR_SHIP is nonzero, so
the observer accepts that documented transformed-ship removal only with an
actual reward transition and isolated contact. The first laser run exposed this
flash assertion issue; it was not an adapter failure. The corrected 60-FPS replay
is pickup-identity-laser-final.log, not the earlier diagnostic native.log.

| Identity sequence | Pack bytes | Clear | Native final state | Desktop final state |
|---|---|---|---|---|
| Wireframe then bomb | 1306 | 704 | 3eb64c3160b960ba | 42de6bf55eb655d2 |
| Wireframe then laser | 1307 | 693 | 0e6a40e39b103a54 | 15b428d5c6f7c691 |

Both recorded inputs reproduce at 120 FPS with stalls. Hidden/silent software
and GPU traces agree at all eight bomb and seven laser checkpoints, with zero
checkpoint/path errors. Both players remain independently controlled and the
boss clears. A separate native alternate-Arwing bomb case collects at 559 and
clears at 648 (3619db9a60e2eea2). Receipts: wireframe-then-{bomb,laser}-{shapes,identity}
projects/reports/native logs; identity directories' replay.log and desktop/receipt.json;
pickup-identity-alternate.log. No new alternate-ship desktop claim is made.

All 16 baseline suites pass, including identity binding guards and typed supply
import/draft/undo compatibility. pickup-identity-compile-receipt.json verifies
all four overlap rejections, no duplicate patches with legacy declarations,
identity-only typed supply compilation and exact previous bomb/laser/wireframe
packs. This resolves the transformed-P2 lookup dependency for the tested sequence.
Beam progression, wing repair, projectile effects, shield exhaustion/restoration,
repeated upgrades and broader lifecycle/campaign balance remain separate gates
before adding more typed randomizer kinds.

## Laser tiers, maximum level and shared default firing

Recipe 11 --upgrade-pickup laser --laser-progression --player-pickups places
three laser pickups with 3000 native distance units between them. Add
--pickup-after-wireframe for the transformed-P2 case. The matching probe option
requires the tier sequence single -> double -> beam -> capped beam, three
independent collection transitions with isolated contact, and exact state
restoration before/after every pickup. A one-pickup pack still clears its boss
but fails this progression check, so a stage clear alone cannot satisfy it.

At the initial, double and beam tiers, the probe restores separate saved-state
branches for each shooter. It releases both controllers, holds only the selected
player's fire button for a bounded 12 simulation ticks, and observes newly born
projectiles through object generations and native shooter ownership. It requires
the expected player projectile strategy, maximum same-tick birth count and
initialized native attack power. The main simulation's serialized state must
remain exactly unchanged after these branches. These are real native firing
paths driven by input, not writes to weapon flags or projectile objects.

| Shared tier | Owned projectiles per firing burst, each player | Native strategy | Attack power |
|---|---|---|---|
| Initial | 1 | PELASER_STRAT | 2 |
| Double | 2 | PELASER_STRAT | 2 |
| Beam | 2 | PBEAM_STRAT | 3 |

Both WEAPONNUMBERPONE and WEAPONNUMBERPTWO must be zero for these checks. This
confirms shared default-weapon progression even when the other player collects
the pickup. It does not claim every selectable EX weapon follows those flags.
The logged initialized count is repeated observations of initialized projectiles,
not a count of unique shots. Attack power is the native projectile field; the
probe does not infer every target's collision/damage rule from that field.

P1 collects at 560, 609 and 658, then both players clear at 764 (579 both-alive
and 302 independent-input ticks), native final f52c44a943e643ea. The 1338-byte
fixture verifies all six firing branches and the maximum-tier pickup. P2 first
collects wireframe at 559, then lasers at 609, 658 and 707; the actual wire model
remains required at each approach. Both clear at 806 (621 both-alive and 335
independent-input ticks), native final c5890488f406fa3f, in the 1381-byte fixture.

~~~text
python tools/campaign/example.py ASSETS.BIN NEW-STAGE --id ex-laser-progression --upgrade-pickup laser --player-pickups --laser-progression
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-STAGE/campaign.sfcp --upgrade-pickup laser --pickup-player 1 --laser-progression --observe-path-boss BOSS_A_1 --require-clear --record LASER.inputs
~~~

For transformed P2 use a distinct campaign ID, add --pickup-after-wireframe to
both commands and select --pickup-player 2. Both recordings reproduce at 120 FPS
with presentation stalls. The transformed sequence also matches software/GPU at
all nine checkpoints, final 1f4b17c65d36c5cd, without checkpoint/path errors.
No new desktop claim is made for the plain P1 progression. All tests ran hidden
and silent. All 16 baseline suites pass; prior bomb/laser/wireframe example packs
remain byte-identical when the new recipe option is omitted.

Receipts: laser-progression/{final.log,final.inputs,replay.log},
laser-progression-wire/{final.log,final.inputs,replay.log,desktop/receipt.json},
laser-progression-missing-pickups.log and laser-progression-baseline.log. Initial
diagnostic runs used the enemy ELASER_STRAT instead of the observed player
PELASER_STRAT; those failed probes are not gameplay regressions or acceptance
receipts. The final logs above contain the corrected ownership/type checks.

The third pickup consumes the item while preserving maximum weapon flags; other
native side effects such as score remain native. Wing-damage repair still needs
a separate test: ITEM7 prioritizes P1's broken-wing flags over a laser upgrade,
and PSTRATS clears shared double/beam flags when P1 has a broken wing. Shield
exhaustion/restoration and broader lifecycle coverage also remain open before
exposing typed laser/wireframe randomizer options.


## Wing damage, repair precedence and laser recovery

Recipe 12 adds --laser-wing-repair: a repair supply before the three upgrade
pods, with 4500 native distance units before the next pod. The probe's separate
--laser-wing-repair-at 500 option selects the standard starting beam preference
and injects zero health into P1's left wing at tick 500. This is an explicit
fault test, not evidence of natural enemy collision. Native code sets the broken
wing flag and removes the shared double/beam tier at 501; the probe does not
write those flags or repair health.

Either collector triggers a new native RIPAIR strategy without advancing the
laser tier. Native repair must clear the broken flags and restore both wing
objects to PLAYERW_HP. A state round-trip and each player's owned tier-zero
projectiles are checked after completion. Subsequent pods must restore double,
beam and maximum-tier collection, with both players' firing checks at each tier.

| Collector | Repair collected / completed | Laser collections | Clear tick | Final state |
| --- | --- | --- | --- | --- |
| P1 | 559 / 605 | 632, 681, 730 | 832 | 94058d73f6640bbf |
| P2 | 558 / 604 | 632, 682, 731 | 830 | cfb700faf46a6552 |

P2 reproduces exactly at 120 FPS with stalls. Removing only the final maximum-tier
pod retains successful repair, two upgrades and boss completion but fails the
required upgrade count. Prior transformed-P2 progression still matches
c5890488f406fa3f. All 16 baseline suites pass, and prior example packs remain
byte-identical. Tests ran hidden and silent.

~~~text
python tools/campaign/example.py ASSETS.BIN NEW-STAGE --id ex-laser-wing-repair --upgrade-pickup laser --player-pickups --laser-progression --laser-wing-repair
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-STAGE/campaign.sfcp --upgrade-pickup laser --pickup-player 2 --laser-progression --laser-wing-repair-at 500 --observe-path-boss BOSS_A_1 --require-clear --record WING.inputs
~~~

Replay must repeat --laser-wing-repair-at 500: input recordings do not encode
fault injection or the starting weapon preference. This checkpoint adds native
probe evidence only, not a new production desktop/renderer replay claim.
Receipts under the validation root: laser-wing-repair/player-{1,2}-final.log,
laser-wing-repair/player-{1,2}.inputs, laser-wing-repair/player-2-stalls.log,
wing-repair-missing-maximum.log, wing-repair-prior-progression.log and
wing-repair-baseline.log. Initial player logs missed the post-repair tier-zero
firing assertion; corrected final replays use the same complete recordings.
The earlier short-spacing negative is diagnostic only; the missing-maximum
fixture preserves repair spacing and is the count-gate acceptance receipt.

This covers P1 wing repair through either collector and shared default-weapon
recovery. Natural damage sources, nondefault weapons, shield exhaustion/restoration
and broader lifecycle cases remain separate coverage.


## Wireframe protection, independent expiry and restoration

The native probe option --check-wireframe-shields branches from the verified
wireframe collection state. Each player's branch creates a synthetic AP-8 contact
object and invokes native collision callbacks three times. P1 additionally uses
the native body callback; the contact damage cadence is explicitly initialized.
Neither shield flags nor hit counters nor player health are assigned by the probe.
This tests native collision response, not spatial collision detection or natural
enemy-contact frequency. Branches are discarded without changing the main run.

Both players retain health for all three contacts, increment only their own
hit counter and independently return to the normal ship. In the tested state P1
expires after one native tick and P2 after two. The source's 50-tick flash value
does not establish a 50-tick protection period: its normal-model path also clears
the wire flag. The probe checks observed completion within 60 ticks rather than
assuming a particular flash duration.

A positive control applies the same AP-8 contact after expiry and requires damage:
P1 body health changes 100 to 92; P2 changes 98 to 90. A synthetic ITEM6 is then
placed at the branch's collector and executed through its native pickup strategy.
Both counters reset to zero, both shield indicators return to one, P1 selects its
wire ship and P2 returns to WIREPLAYERTWO. The resulting state round-trips exactly.

~~~text
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign REPAIRED-WIREFRAME.sfcp --upgrade-pickup wireframe --pickup-player 2 --check-wireframe-shields --observe-path-boss BOSS_A_1 --require-clear --replay WIREFRAME.inputs
~~~

The existing repaired wireframe stage clears at tick 650 with the unchanged main
checksum f46271ada0f913a2. All branch observations and the main checksum reproduce
at 120 FPS with stalls. All 16 baseline suites pass. Receipts: shield-damage-native.log,
shield-damage-stalls.log, shield-damage-build.log and shield-baseline.log under the
validation root. Earlier shield-contact/restoration logs precede the positive
damage control and are diagnostic receipts only. Tests ran hidden and silent;
this probe-only checkpoint makes no additional desktop/renderer claim.

Remaining pickup gates include natural contact/damage variation, upgrade misses,
repeated wireframe pickups, P2 death/removal during upgrades and nondefault weapons.
Typed laser/wireframe supply choices are still disabled until those policies are
reviewed. The source retains different collision behavior for hard objects and
wing contacts; the AP-8 soft-contact result must not be generalized to all damage.


## Repeated wireframe collection and deliberate upgrade misses

Recipe 13 --upgrade-pickup wireframe --wireframe-repeat --player-pickups places
two wireframe supplies 3000 native distance units apart. Both pickups use the
active-player identity adapter. The matching probe option requires two isolated
collections, both wire flags and shield indicators, zero native hit counters,
the real P2 wireframe model and exact post-pickup state restoration. The second
pickup is accepted while the first pickup's shield flags are still present.
The existing optional collision-response branches run once after the first pickup.

| Case | Pickup ticks | Boss clear | Final state |
| --- | --- | --- | --- |
| Repeat, P1 collector | 560, 609 | 707 | cb190ff394e83f20 |
| Repeat, P2 collector | 559, 609 | 703 | 9bda46a5e4105b3e |
| Laser missed by both players | passes at 569 | 659 | 51e2eef40c477535 |
| Wireframe missed by both players | passes at 569 | 659 | d0b72242391ce7a1 |

The new --pickup-outcome miss alias also accepts laser/wireframe fixtures.
Both players steer away using independent controller input. The probe requires
the same item to move from ahead of both players to behind both, without a
collection flash or a change in the recorded native upgrade flags, shield
indicators or selected P1 ship. It rejects collection-only setup options in a
miss run. The prior --bomb-outcome spelling remains supported.

~~~text
python tools/campaign/example.py ASSETS.BIN NEW-REPEAT --id ex-wireframe-repeat --upgrade-pickup wireframe --wireframe-repeat --player-pickups
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign NEW-REPEAT/campaign.sfcp --upgrade-pickup wireframe --pickup-player 2 --wireframe-repeat --observe-path-boss BOSS_A_1 --require-clear --record REPEAT.inputs
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign REPAIRED-LASER.sfcp --upgrade-pickup laser --pickup-player 2 --pickup-outcome miss --observe-path-boss BOSS_A_1 --require-clear --record MISS.inputs
~~~

P2 repeated collection and both miss recordings reproduce exactly at 120 FPS
with stalls. A single-pickup stage with --wireframe-repeat fails after clearing
because the second collection never occurs. All 16 baseline suites pass, and
prior bomb/laser/wireframe recipe packs remain byte-identical. No new desktop
claim is made; all native tests ran hidden and silent.

Receipts under the validation root: wireframe-repeat/{native.log,native.inputs,
player-1.log,player-1.inputs,stalls.log,missing-second.log},
upgrade-{laser,wireframe}/{miss.log,miss.inputs,miss-stalls.log},
upgrade-outcomes-batch.log, upgrade-outcomes-baseline.log and
upgrade-compile-receipt.json. The repeated fixture is 1303 bytes with 16 patches.
P2 death/removal during upgrade collection remains the next lifecycle case;
nondefault weapons and damage-source variation remain separate policy limits.


## Upgrade collection during P2 death and removal

The native probe accepts --p2-knockout-at TICK and --p2-removed aliases for the
existing bomb lifecycle setup. Laser/wireframe lifecycle runs require P1 and one
ordinary collection, without progression, repair or shield-response branches.
The setup explicitly zeros P2 health; native code owns life consumption, death
delay, revival and final removal. No reward or lifecycle flag is injected.

P1 collects at tick 560 in all four cases. Laser changes the shared default laser
tier. Wireframe changes P1's shield/model while preserving the dead P2's flags,
shield indicator, hit count and model. ITEM6 explicitly skips its P2 grant when
PTWODEAD is one. The probe requires the death delay to remain intact, or the
retired P2 generation to stay absent with zero lives. Save/restore is exact.

| Pickup | P2 setup | Clear tick | Final state |
| --- | --- | --- | --- |
| Laser | Health fault at 500; native revival at 562 | 648 | 73b31e8d86af10f4 |
| Wireframe | Health fault at 500; native revival at 562 | 648 | 7ea77b582677233e |
| Laser | Faults at 200/300/400/500; removal at 501 | 701 | da983079c27cb040 |
| Wireframe | Faults at 200/300/400/500; removal at 501 | 701 | 7311cdd29678a779 |

All four recordings reproduce at 120 FPS with stalls. The removed laser case
also reuses P2's old slot for a different native object at tick 575; the generation
guard excludes it from P2 metrics. Removed cases finish solo after previously
recording independent two-player movement. All 16 baseline suites pass.

~~~text
starfox_ex_coop_check ASSETS.BIN LEVEL1_1 3500 60 --campaign REPAIRED-LASER.sfcp --upgrade-pickup laser --pickup-player 1 --p2-knockout-at 500 --observe-path-boss BOSS_A_1 --require-clear --record DEAD.inputs
~~~

For exhaustion, use four --p2-knockout-at arguments (200, 300, 400, 500) and add
--p2-removed. Repeat setup options during replay; input files do not encode faults.
Use the repaired wireframe pack and --upgrade-pickup wireframe for that policy.

The initial removal runs missed vertically after the native solo-control
transition. The probe's pickup steering now reverses its vertical approach for
P1 after verified removal; this changes only generated test inputs. Native game
controls and rewards are unchanged. Those initial failures are diagnostic, not
acceptance evidence or a reported pickup defect.

Receipts: upgrade-{laser,wireframe}/p2-dead{,-stalls}.log and
p2-removed-steering{,-stalls}.log, their input recordings,
upgrade-removed-batch.log and upgrade-lifecycle-baseline.log. All tests were hidden
and silent; no new desktop coverage is claimed.

### Policy for typed upgrade supplies

Expose laser and wireframe as native EX supplies with ex-player-pickups required.
Laser means ITEM7: repair of P1's broken wings takes precedence, otherwise shared
default-laser progression is capped at beam. Wireframe means ITEM6: it refreshes
P1 and a living P2, with independent hit depletion and native normal-model return.
A dead or removed P2 receives no new wireframe grant. Repeated pickups consume the
item under native rules; misses preserve upgrade state. Do not promise independent
laser inventories, guaranteed healing, protection against every damage source or
nondefault-weapon upgrades. These are documented native semantics, not new gates
requiring an exhaustive combination matrix before the typed feature can ship.
Use stable typed slots and bounded authored opportunities; randomizer counts are
not a guarantee of player inventory or balanced campaign difficulty.


## Typed upgrades and mixed supply pools

Typed laser and wireframe now compile through the reviewed native bindings and
require ex-player-pickups. Both editors add that dependency atomically, including
inspector changes, step drafts, bulk imports and supply pool edits. Undo restores
the previous document and mechanics. Original still rejects EX capabilities.
Recipe 14 exposes --supply laser|wireframe; previous bomb/none packs are unchanged.

Pools optionally specify kinds (nonempty unique bomb/laser/wireframe values).
Enabled target selection and count bounds keep their existing choice keys;
a separate per-target draw selects a canonical sorted kind. Kinds and target
reordering cannot change selections. Mixed pools require the identity adapter
even when their current slots are none. Explicit-kind generation uses metadata
version 5; omitted kinds preserves version-4 behavior and prior output bytes.

All 16 suites pass, including typed/native compilation parity, missing dependency
rejection, atomic editor undo and bounded mixed choices across 32 seeds. A hidden
Tk check exercised both upgrade choices, undo/redo and source-file preservation.
The prior seed-2/42 projects and packs reproduce exactly, as do the previous raw
and repaired bomb/laser/wireframe examples.

Real typed laser/wireframe packs are byte-identical to their same-ID native-spawn
counterparts (1262/1266 bytes). From a mixed one-slot pool, seed 2 selected laser
and seed 0 selected wireframe. P2 collects at tick 559 and clears at 645/650,
checksums c2cffb2972b9238a / 72c6935f11ab3ac9. These new runs establish generated
content execution; prior native replay/renderer coverage remains documented above.
No additional renderer or broad seed-playability claim is made.

Receipts: typed-upgrades/receipt.json, editor-receipt.json, laser.log, wireframe.log,
source/generated project JSON and reports, plus typed-upgrades-check.log and
upgrade-compile-receipt.json under the validation root. Tests ran hidden/silent.
