# Native pickup adapter audit

This audit narrows G06 pickup work using the existing local companion and the
previously pinned EX source. It does not establish collection or reward behavior
in the desktop runtime. No pickup randomizer option is enabled by this audit.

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

These are source observations, not reports of a confirmed runtime bug. Preserve
Original and existing EX behavior until an explicit campaign adapter defines any
changed reward policy.

## Implementation gate

Start with the directly bound bomb pickup. Use authored placement and ordinary
controller inputs to collect it with P1 and P2 separately; observe both resource
counts before/after, native caps, missed pickups and object removal. Collection
must be evidenced by the resource effect, not disappearance alone. Record and
replay the successful two-player stage with software/GPU agreement and a saved
state around collection. Then establish laser/wireframe policies before adding
typed pickup choices, independent options and resource-budget constraints.
