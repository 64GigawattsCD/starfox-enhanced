# Native pickup adapter audit

This audit narrows G06 pickup work using the existing local companion and the
previously pinned EX source. The bomb fixture below establishes P1 collection
and exposes a P2 collection failure. No pickup randomizer option is enabled.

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

The first three are spawn candidates, not yet approved pickup templates.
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
  `Expected bomb collection was not observed`. A recorded-input replay repeats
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

Start with the directly bound bomb pickup. Use authored placement and ordinary
controller inputs to collect it with P1 and P2 separately; observe both resource
counts before/after, native caps, missed pickups and object removal. Collection
must be evidenced by the resource effect, not disappearance alone. Record and
replay the successful two-player stage with software/GPU agreement and a saved
state around collection. Then establish laser/wireframe policies before adding
typed pickup choices, independent options and resource-budget constraints.
