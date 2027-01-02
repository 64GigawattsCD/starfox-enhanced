# Named wingmen in strategic scenarios

This opt-in G04 extension gives each player a named active pilot and a named
reserve. Ownership is fixed: P1 swaps their first/reserve pilot, and P2 swaps
theirs independently. Switching is allowed on the strategic map, including
travel and retreat, and rejected during an encounter or after the outcome.
V/F or each gamepad's transform button requests one switch on a fresh press.
Encounter health, lives and respawn continue to use the existing encounter rules;
this does not introduce persistent crew damage or shared pilot ownership.

Optional source `crew` contains `pilots`, two uppercase names for the initial
pair, and `reserves`, two objects with `name` and `ship`. Names are unique,
1–12 ASCII uppercase letters/digits/spaces/hyphens, with no outside spaces.
Initial ship classes still come from `ship_classes`; reserve classes are explicit.
Names and choices appear on the map and the active names appear during combat.

`SFEINT04` stores the initial two class bytes, one targeting boolean, four
length-prefixed names (initial P1/P2, reserve P1/P2), two reserve class bytes,
then the old scenario payload. Combined checkpoint version/rules 4 uses that
same definition prefix and adds two selected-reserve booleans after won/lost.
The active arena must match the selected crew's classes and authored targeting
rule. Definition changes or malformed names, classes, flags and ownership are
rejected before restoring live state. Scenarios without crew retain versions 1–3.

The editor exposes a Crew tab with enable/disable, four names and two reserve
classes, committed atomically with its other forms. Seeded variants preserve crew.
Acceptance requires independent map switching, held-button suppression, combat
rejection, class/name HUD agreement, save continuation, legacy byte parity,
hidden editor round-trip and a complete two-player strategic route.

Example source extension:

```json
"crew": {
  "pilots": ["FOX", "FALCO"],
  "reserves": [
    {"name": "PEPPY", "ship": "sentinel"},
    {"name": "SLIPPY", "ship": "interceptor"}
  ]
}
```

Switching changes the next encounter's handling class; it does not advance the
strategic clock or change the partner's pilot. Holding the map swap button through
contact cannot trigger transformation. Release it before requesting a combat
transformation. Input edges are local to the running host and are not restored
from checkpoints.

## Validation

The full desktop build and all 25 baseline suites pass. Twelve project tests and
13 hidden Tk checks cover crew validation, atomic edits, undo, reopening, compiled
output and generated variants. Core checks cover independent ownership, map input
edges, held-button suppression across contact, rejected combat/terminal switching,
active class agreement and exact checkpoint continuation through both boss clears.

Local receipts under `build/validation/starfox-fork/wingmen`:

- `runtime/receipt.json`: eight hidden, silent cases; two co-op clears at tick 600
  with home health 70. Final state `37ddf4aba61b2440` and checkpoint SHA-256
  `658e109728c2bf9a00c7d05cf5fee334d3c4eb80fba7e81dbfc07e16af985209`
  match at 30/60/120 FPS and after fresh-process travel/mid-fight resumes.
- `runtime/map.bmp`, `swapped-map.bmp` and `midfight.bmp`: inspected initial and
  switched crew labels, owned reverse-swap hints and combat class/name agreement.
- `rejections/receipt.json`: 27 malformed scenario cases rejected, including
  invalid crew names, class and targeting flags.
- `library/receipt.json`: New Game and Continue produce the same final checkpoint;
  changed definitions reject Continue without overwriting progress. Original and
  EX each pass a 120-frame silent menu launch.
- `legacy/receipt.json`: historical mixed-class and lock-on scenarios retain
  their exact final checkpoint bytes.

Build logs are `wingmen-game-build.log`, `wingmen-baseline-final.log` and
`wingmen-baseline-tests.log` in the validation root. Physical-controller handling,
Android acceptance of the [shared touch controls](ARENA-TOUCH-CONTROLS.md),
persistent crew damage and a complete strategic campaign remain
outside this milestone.
