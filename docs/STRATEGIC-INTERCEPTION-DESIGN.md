# Strategic interception mode

This is an original SF2-inspired mode for G04, separate from Original and the
existing linear/branching campaign routes. The first implementation is the
asset-free C++ simulation in `simulation/interception.hpp` and `.cpp`. It is
not yet selectable or playable in the game. No SF2 code, assets or exact tuning
are imported.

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
state. This is an in-memory checkpoint contract, not a new serialized save format.

`starfox_fork_interception_tests` compiles the production simulation directly in
the small baseline build. Tests cover travel/contact, delayed launches, concurrent
home damage during fights, pause, successful encounters, defeat/retreat, victory,
home loss during combat, simultaneous contact/impact priority, definition-order
independence, checkpoint continuation and rejected restores without mutation.
The complete baseline is now 22 passing suites. No graphical or Android runtime
integration is claimed by these tests.

## Remaining integration

1. Add bounded scenario authoring and validated encounter references to packs.
2. Add a shared two-player map UI with threat selection and visible time pressure.
3. Connect strategic time to the same fixed clock while a campaign encounter runs;
   route its real clear/defeat result back exactly once, and abort on home loss.
4. Serialize scenario-owned strategy and encounter state together; test mid-travel,
   mid-fight, retreat, victory and home-loss continuation through the actual game.
5. Author and playtest interception choices, encounter duration, damage budgets,
   controller ownership and multiplayer recovery. Then cover desktop/mobile UI.

The roadmap item remains open until those paths work together in a playable mode.
