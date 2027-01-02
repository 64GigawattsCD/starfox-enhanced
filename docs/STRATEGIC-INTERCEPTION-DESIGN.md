# Strategic interception mode

This is an original SF2-inspired mode for G04, separate from Original and the
existing linear/branching campaign routes. The first implementation is the
asset-free C++ simulation in `simulation/interception.hpp` and `.cpp`. It is
not yet selectable or playable in the game. No SF2 code, assets or exact tuning
are imported.

`InterceptionSession` now joins the strategy core to the production two-player
`ArenaCombat` simulation. Its bounded mission table owns terrain, interiors and
optional boss programs. Every threat reference must resolve to a validated
mission before the session starts. A contact instantiates a fresh encounter;
combat begins on the following fixed tick. Each subsequent tick advances strategy
first, then combat. Home loss takes priority and freezes the current encounter.
Actual arena clear destroys the threat and returns to the map; actual team defeat
releases it with the strategy retreat cooldown. Both pilots retain normal arena
weapons, health, respawn and damage ownership during each fight. New encounters
start with fresh arena resources, matching the current authored arena adapter.

The adapter emits one clear/defeat/home-loss event with threat/mission IDs,
encounter time, per-pilot damage and final health. Terminal ticks emit no duplicate
events. Snapshots own the exact mission table, strategic state and active combat
state together; restored events are not replayed. Restore validates layout,
program and engagement ownership before replacing live state. A missing arena,
changed mission bank or already-terminal arena cannot masquerade as an active
encounter checkpoint. This remains a simulation integration, not a graphical
mode or a native-stage encounter adapter.

## Shared strategic rules

Both co-op pilots travel as one fleet and enter the same encounter. A threat has
a stable nonzero ID, a nonzero encounter/mission reference, origin, launch tick,
speed and home damage. A scenario contains 1–64 threats, home/fleet positions,
home health, fleet speed and contact radius. Mission references are opaque at
this layer; the eventual campaign adapter must resolve and validate them.

The host calls `tick` once per fixed 20 Hz simulation tick on the map and during
encounters. Presentation and audio do not advance strategy. A paused tick does
nothing. Threats launch at their declared time (tick zero launches on the first
update), move toward home, and damage it on arrival. Selecting an approaching
threat moves the fleet toward it; ID zero cancels travel. Future and resolved
threats cannot be selected. Contact locks that threat in place and exposes its
encounter reference while all other threats continue moving.

Encounter victory destroys the locked threat. Defeat releases it and imposes a
30-tick travel/contact cooldown, preventing an immediate retry loop. The fleet
keeps its position. The host must report each outcome once; repeated outcomes
and redirection during combat are rejected. Home health reaching zero ends the
run even if an encounter is still active. With health remaining, resolving all
threats, including later launches, wins. Impacts count as resolved threats, so
surviving some damage is allowed. Terminal states reject commands and stop time.

Coordinates are signed integer map units within ±4096. Motion uses the largest
axis distance with integer proportional steps and an exact arrival clamp; contact
uses the same square-distance metric. This intentionally simple deterministic
prototype is not a claim of SF2 motion fidelity. Speeds are 1–64 units/tick and
contact radius 1–128. Update order is launch/move threats, move/contact fleet,
apply all unengaged impacts, evaluate outcome. Thus successful contact takes
priority over a same-tick home impact. Threat IDs are sorted canonically.

## State and evidence

Snapshots include the exact immutable scenario definition, current contact
statuses/positions, fleet, clock, selection/engagement, home health, retreat and
outcome. Restore checks scenario ownership, IDs, launch/status rules, home damage
against impacted threats, terminal consistency and bounds before changing live
state. The in-memory checkpoint contract is also encoded by the versioned
`interception_save` codec described below.

`starfox_fork_interception_tests` compiles the production simulation directly in
the small baseline build. Tests cover travel/contact, delayed launches, concurrent
home damage during fights, pause, successful encounters, defeat/retreat, victory,
home loss during combat, simultaneous contact/impact priority, definition-order
independence, checkpoint continuation and rejected restores without mutation.
The separate session tests run the production arena through two boss clears with
both pilots contributing, while another threat damages home. They restore a
mid-fight session and a partially damaged shield encounter, test natural team
defeat after all respawns, and verify home loss during combat or on the exact
contact tick. Pausing freezes both clocks; failed restores preserve live state.
The complete baseline is now 23 passing suites. No graphical or Android runtime
integration is claimed by these tests.

## Checkpoint encoding

`encode_interception_save` / `decode_interception_save` use `SFEINTCP`, version 1,
rules 1, the asset manifest and an explicit payload size. All integers are
little-endian; signed coordinates use fixed-width two's-complement encoding.
An eight-byte accidental-corruption checksum covers the header and payload.
This is not authenticated storage. Total input is bounded to 1 MiB before parsing.

The payload owns the strategic definition, sorted mission table and strategic
state. Each mission's terrain/interior/program is carried by a length-delimited
canonical initial arena save; live state in a definition block is rejected.
An optional separate arena save carries the active encounter. Every nested arena
block retains its existing version, manifest and validation rules and is bounded
to 8192 bytes. Existing arena and native save encodings are unchanged.

Decode rejects wrong version/rules/manifest, invalid lengths/counts/flags,
truncation, trailing data, corrupt checksums and invalid session ownership before
returning a replacement. Callers must still restore into the expected scenario,
which rejects changed definitions. Tests round-trip initial, selected travel,
combat, partial shields, retreat, victory and home-loss state; resumed simulation
matches the uninterrupted run. All truncated prefixes, malformed counts/lengths,
trailing payload and unsupported headers are covered. Runtime file persistence,
save-slot controls and graphical continuation remain integration work.

## Remaining integration

1. Add bounded scenario authoring and validated encounter references to packs.
2. Add a shared two-player map UI with threat selection and visible time pressure.
3. Connect the shared-clock arena session to the actual runtime/map UI. The
   simulation now routes real arena clear/defeat exactly once and freezes on home
   loss; native-stage encounters and graphical transitions remain pending.
4. Connect the versioned combined checkpoint codec to runtime save slots and test
   travel, combat, retreat, victory and home-loss continuation through the UI.
5. Author and playtest interception choices, encounter duration, damage budgets,
   controller ownership and multiplayer recovery. Then cover desktop/mobile UI.

The roadmap item remains open until those paths work together in a playable mode.
