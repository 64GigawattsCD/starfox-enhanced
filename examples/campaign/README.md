# Campaign authoring examples

Add `--briefs` to `tools/campaign/campaign_example.py` to include editable mission
objectives and tactics alongside the generated graph. The Routes mission editor
can review and change them. They remain author notes, not runtime dialogue or
new objective logic; enabling them leaves the compiled gameplay pack unchanged.

Build a complete editable example from your existing local asset companion:

```text
python tools/campaign/example.py PATH/TO/Starfox-Assets.BIN NEW-LOCAL-DIRECTORY
python tools/campaign/editor.py NEW-LOCAL-DIRECTORY/project.json
```

Use a new directory under local validation storage. The command refuses to
overwrite an existing directory. It writes project.json, campaign.sfcp and
report.json; keep these generated files local, outside the tracked examples.
No ROM, companion or soundtrack is copied into the output.

Recipe version 14 combines authored actor placement, a radio line and trigger,
the two-phase path boss, native defeat objective, HUD meter and explicit route
outcomes in one EX stage. It uses the reviewed companion layout (manifest
4133128257, EX CRC32 3852125214) and rejects other layouts. The report records
template hashes, pack hash and conservative-import warnings. Unknown source
records stay in the editable project unchanged.

Open the project, edit an actor coordinate, a path wait or the radio text, then
Compile pack / Preview. Edit steps and Program metadata provide typed commands
and bindings; Routes → Mission editor provides exits. The example supports
one or two players. Both native-11 and native-12 end this demonstration; it is
not an Enhanced Original campaign or a full generated campaign. The default
single-boss output remains byte-identical to recipe version 1.

Add `--boss paired --id ex-paired-boss` to create two independently damageable
components with 80 and 120 HP, individual attack phases and a shared 200-HP
meter. Both must be defeated to complete the stage. Typed path metadata exposes
component slot 0/1; encounter controls expose both spawns and the paired objective.
This is a two-actor prototype, not a parented boss model or a general weak-point
system. It replaces PATH_MINICASTANETLR and PATH_MINICASTANET for this pack.
Use `--boss paired-series --id ex-serial-components` for two consecutive pairs.
The second pair starts immediately after the first objective, exercising fresh
health and death signals while the old actor's death animation may still exist.
The native probe can require the full series with `--observe-boss-components
BOSS_A_1,BOSS_A_1 --component-groups 2 --require-clear`.
The reusable JSON fragments below are also available independently.

To make a reproducible placement/timing variation of an authored project:

Use the editor's **Seeded variation** button, review the before/after table and
save a separate copy, or use the equivalent command below:

```text
python tools/campaign/variation.py SOURCE/project.json NEW-VARIATION --id ex-seed-42 --seed 42 --placement-radius 64 --wait-percent 25
python tools/campaign/editor.py NEW-VARIATION/project.json
```

The original remains unchanged. The generated project records its seed, generator
version, options and source digest; report.json lists the edits. Add --route-exits
to permute existing named route outcomes without changing graph reachability.
Review and preview the generated content before distributing a compiled pack.

### Generated arena bosses

Build a branching campaign with an editable, budget-selected arena finale:

```text
python tools/campaign/campaign_example.py PATH/TO/Starfox-Assets.BIN NEW-LOCAL-DIRECTORY --arena-finale --boss-budget 3 --seed 1 --id ex-generated-pulse
```

The reviewed choices are the default sentry (cost 1) and three-phase pulse sentry
(cost 3). Budget 1 forces the default; budget 3 allows either, selected by seed.
These costs are author estimates, not measured difficulty. The default recipe
without `--arena-finale` remains unchanged. Generated arena campaigns require
two players. Existing native branches lead to the selected arena finale.
At the first boss clear, P1 holds only Y/fire (without B, directions, Start or
Select) for native-11, or releases fire for native-12. The seed assigns the destinations;
both can be reached with the same two-player campaign. The old player-count
branch remains unchanged in the original native-only recipe.

The source project contains `boss_pools`. **Boss pools** edits the JSON array
with validation and undo; **Seeded variation → Choose bosses within authored
cost limits** reviews each selection and used/maximum cost. For CLI generation:

```text
python tools/campaign/variation.py SOURCE/source.json NEW-VARIATION --id ex-boss-seed-42 --seed 42 --boss-choices
```

Each pool has `id`, `targets` (arena mission IDs), `max_cost`, and `variants`.
Each variant has `id`, positive `cost`, and `program`: null means default sentry;
otherwise it is the phase array described in [boss authoring](../../docs/ARENA-BOSS-AUTHORING.md).
The budget sums assignments across all target missions, including alternative
branches; it does not count repeated visits to a mission. Every target receives
a valid boss: selection reserves the cheapest completion for remaining targets.
An impossible budget rejects before generation. IDs, targets and variants are
sorted for selection, so input ordering does not change the chosen bosses.
Renaming a mission through Routes updates its pool targets atomically.

Generation version 7 records the seed, options and source digest. Boss choices
are independent of placement, path timing and other choice groups. Generated
phase records remain editable in Routes; the actual mission program, not a pool
name, owns runtime and checkpoint state. Structural checks do not establish
balance or playability for arbitrary new programs. Preview every authored option.

Add `--enemy-pools` when building the example to include explicit interceptor
direction and patrol-type choices from enemy-pools.json. In the editor, **Enemy
pools** loads/edits that array with validation and undo. Enable **Choose enemies
from authored pools** in Seeded variation, or pass `--enemy-choices` to variation.py.
The report and review table identify every selected variant, even when it matches
the original actor. Boss objectives are excluded from ordinary enemy pools.

Load enemy-pools-budgeted.json to add per-pool cost limits. The example patrol cap
forces both light patrols; the review displays used / maximum cost. Adjust costs
and limits in Enemy pools, then regenerate from the original authoring project.
These estimates constrain selection; gameplay still needs difficulty review.

`--bomb-pickup --id ex-bomb-collection` adds the isolated bomb regression fixture.
P1 collection and shared rewards pass; P2 collection currently fails despite
reaching the item in unmodified EX. Add `--repair-bomb-collector` to opt the pack
into the checked native lookup repair; P1 and P2 then pass collection and the
boss clear. See the [pickup audit](../../docs/PICKUP-ADAPTER-AUDIT.md) for commands,
evidence and remaining cap/miss/alternate-ship cases. These options are separate
from pickup randomization, which remains unavailable.

Use `--supply bomb --id ex-bomb-collector-repair` for the typed supply command.
It selects the reviewed bomb bindings and enables the EX collector adapter.
`--supply none --id ex-bomb-supply-none` keeps the supply slot and delay in the
editable project but emits no pickup. Do not combine --supply with --bomb-pickup;
the latter retains the raw regression fixture. In Edit steps, choose spawn-pickup
and set kind to bomb or none. Seeded placement handles its X/Y coordinates.
Add `--supply-pools` alongside --supply to include the example's 0–1 bomb limit.
In the editor, **Supply pools** loads/edits count limits and slot references.
Enable **Choose bomb supplies within authored count limits** in Seeded variation,
or use `--supply-choices` with variation.py. Seed 42 enables the example slot;
seed 2 disables it. The review shows every slot and the placed count against its
limits. Budgets count authored supply opportunities, not guaranteed inventory gains.

These JSON files contain newly authored commands, not game assets. Load one with
the editor's Authored paths / Load program file, then validate and apply. Compile
against the existing companion to check native symbols and available slot space.

- escort-patrol.program.json replaces EX PATH_FROG1_1 with a player-relative lateral
  patrol, disabling its actor's collision and behind-player removal. This deliberately
  replaces that wingman's prior scripted behavior in the selected pack. The full
  EX first-stage co-op replay passed with this program.
- two-phase-boss.program.json is a tested native path boss prototype. It selects
  a relative slow laser, starts at 120 HP, and switches from 15-tick to 8-tick
  windup/recovery waits at 80 HP. Rotation telegraphs attacks. The native death
  trigger emits its completion signal. The current example includes a 120-HP native HUD meter and occupies 74 bytes
  of PATH_MINICASTANETLR.
  Pair it with authored-path-boss.encounter.json, native-path-program,
  native-map-program and native-route. The mission must have clear, native-11
  and native-12 exits (null ends the test). Import MAP1_1B including record-0313b8.
  The encounter uses the existing BOSS_A_1 turret shape with new path behavior;
  it is not a complete bespoke boss model or multipart weak-point system.
  Native and software/GPU two-player runs clear at tick 596.


Programs replace the selected path entry for all native callers in that pack.
The compiler does not relocate callers into the middle of an old path. Choose a
binding deliberately and test the affected mission. It refuses to overwrite the
next exported path entry or conflict with existing native-field edits.

opening-patrol.encounter.json is a map_programs entry for an EX project importing
MAP1_1B and its record-031362 continuation. Load it through Encounters, or place
it in the map_programs array and add native-map-program to required_mechanics.
It places four actors and resumes the existing Corneria boss. The full encounter
and boss clear with two players in matching software/GPU replays at tick 1752.
It replaces the opening prefix, rather than adding a complete standalone route.

native-boss-objective.encounter.json extends that encounter with an explicit
BOSS7 spawn and wait-native-boss objective, then resumes record-0313b8. Native
and desktop two-player validation clears at tick 1752. This reuses the native
boss behavior; it is not a newly generated boss or a general death callback.

radio-check.dialogue.json provides an original authored radio line bound to EX
MESSAGES slot 1. Load it through Dialogue, then add a say encounter command
referring to wingmate-check with channel 1 or 2. The slot inspector reports
capacity and the preserved native speaker/sound/colour before editing.

radio-patrol.encounter.json supplies a complete encounter prefix with the radio
trigger, four actors, native BOSS7 and its defeat objective. Load the dialogue
entry first, then this encounter into a project importing MAP1_1B. Its native
continuation is record-0313b8. This is a single mission example. Route outcomes and path-boss objectives are
covered by the newer adapters in the format guide.

For isolated upgrade regression work, `--upgrade-pickup laser|wireframe` inserts
one native upgrade instead of the bomb/typed supply. Add
`--repair-upgrade-collector` to select its pinned EX collector repair. These
fixtures reproduce the P2 collection fixes and wireframe model fix documented in
[the pickup audit](../../docs/PICKUP-ADAPTER-AUDIT.md). For normal authoring, use --supply laser or --supply wireframe; these typed
choices automatically select ex-player-pickups. Add --supply-pools to create a
single-kind pool, or edit its kinds array for mixed bomb/laser/wireframe choices.

Use `--player-pickups` for the shape-independent active-P2 collector. It repairs
bomb, laser, wireframe and P2 wire model lookups and takes precedence over older
collector declarations. `--pickup-after-wireframe` with `--bomb-pickup` or
`--upgrade-pickup laser` inserts a repaired wireframe pickup first, then the
selected pickup 3000 native distance units later. Add `--player-pickups` for the
passing transformed-P2 fixture; omitting it reproduces the shape-lookup limitation.
The native probe uses `--pickup-after-wireframe --pickup-player 2` with matching
`--upgrade-pickup laser` for the laser sequence. See the audit for full commands.

`--upgrade-pickup laser --laser-progression --player-pickups` creates three
laser pickups spaced 3000 native distance units apart: double, beam, then a
maximum-tier pickup. It can follow the wireframe setup above. The probe's matching
`--laser-progression` requires all three collections and checks both players'
default-weapon projectiles in isolated saved-state branches at every tier.


Add --laser-wing-repair to the laser progression recipe for a preceding repair
pod with longer spacing. The native probe additionally needs
--laser-wing-repair-at 500 on both recording and replay runs: this deliberately
faults P1's wing health after selecting the standard starting beam tier. Native
repair is verified separately from the three later upgrades. See the pickup
audit for commands, results and the limits of this fault-based test.


For a repaired wireframe fixture, --check-wireframe-shields on the native probe
adds isolated native collision-response branches after collection. They check
shield protection, independent expiry, damaging contacts after expiry and native
pickup restoration. These synthetic contacts do not alter the main replay and
do not substitute for natural collision-detection playtests.


--upgrade-pickup wireframe --wireframe-repeat --player-pickups adds two wireframe
supplies. Use --wireframe-repeat on the native probe to require both collections.
For single laser/wireframe fixtures, --pickup-outcome miss verifies that both
players avoid the item and retain their native upgrade state. Miss runs reject
progression, repair and repeated-pickup setup options.

Load [mixed-supply-pools.json](mixed-supply-pools.json) in Supply pools for a bounded bomb/laser/wireframe choice at the example supply slot. The editor adds the required identity adapter in the same undo transaction.


[campaign-layers.json](campaign-layers.json) demonstrates a four-mission catalog
with stage, return-flight, city-return and finale IDs. It is a layout example,
not a standalone mission catalog. Use --campaign-layers with variation.py after
authoring/importing those missions, or enter stage / return-flight,city-return /
finale in Seeded variation. Construction preserves encounter and boss content,
connects every authored mission, and rejects insufficient exit coverage.


## Reproducible branching campaign

Build an authored multi-mission campaign directly from the local companion:

~~~text
python tools/campaign/campaign_example.py PATH/TO/Starfox-Assets.BIN NEW-CAMPAIGN --id ex-generated-campaign --seed 0
~~~

The new output directory contains source.json (editable catalog), project.json
(seeded route), campaign.sfcp and report.json. Open source.json to author another
seed; open project.json to edit or preview that generated campaign. Existing
output directories are rejected. The companion is read only.

The recipe imports and deduplicates 2976 source records, retains unknown source
bytes, and rejects conflicting or partially overlapping imports. It uses the
reviewed EX layout and the authored two-phase boss/encounter templates above.
There are four route nodes, three visits per path, two native environments and
one shared boss template. Seed 0 takes return-flight; seed 1 takes city-return.
Both converge on finale. Revisited environments share their native encounter
patches; this is a reusable campaign-production starting point, not three unique
new levels or the completed campaign-synthesis goal.

~~~text
starfox_ex_coop_check PATH/TO/Starfox-Assets.BIN LEVEL1_1 12000 60 --campaign NEW-CAMPAIGN/campaign.sfcp --observe-path-boss BOSS_A_1 --require-clear --record CAMPAIGN.inputs
~~~

The observer resets boss identity, damage/death and state-restoration evidence at
each mission handoff. Every visited mission must independently prove its boss
fight and living, independently controlled players. Unvisited branches do not
count as tested; run another seed or exit outcome to cover them.

### Authored terrain arena

Add --terrain to the native-to-arena recipe to create editable hills in the
sentry mission:

```powershell
python tools/campaign/arena_example.py "E:/NativePorts/StarFoxSNES/game/Starfox-Assets.BIN" NEW_OUTPUT --id ex-terrain-route --terrain
```

Open its project.json in the campaign editor, choose Routes, select sentry-arena
and use Edit terrain heights. Store the grid, then Validate and apply. The
compiled version-8 pack carries the grid through launch, combat and checkpoints.
The source bundle stays external; generated project/pack files belong in local
scratch or the chosen authoring output. See the campaign format guide for bounds
and the remaining sentry-adapter limitations.


### Generated shield bosses

Add `--arena-finale --shield-bosses --boss-budget 6` to the branching campaign
builder to include the original two-part shield encounter in its boss pool.
The authored costs are default 1, pulse 3 and shields 6; `--patrol-bosses` also
adds patrol cost 5. Smaller budgets exclude choices that cannot fit while still
reserving a boss for every target. The report records selected variants and
used/maximum cost. These values are authoring estimates awaiting broader balance
calibration. Existing recipes without these flags retain their previous output.

For a single native-to-arena route, use `arena_example.py ... --shield-sentry`.
Open Routes > Boss phases > Weak points to edit the parts. Store the part draft,
store the boss and apply the route to commit with undo. See
[the boss contract and validation receipts](../../docs/ARENA-BOSS-AUTHORING.md).

### Sentry Relay

In the campaign editor, choose **New campaign → Sentry Relay (2 players)**.
Select the existing local asset companion, enter a new campaign ID and seed,
then choose a parent folder. The editor creates a new subfolder named after the
ID, writes `source.json`, `project.json`, `report.json` and `campaign.sfcp`, and
opens the generated project. Existing output folders are refused. Cancelled or
failed creation keeps the current document. Unsaved edits use the editor's
existing discard confirmation. To generate another seed, use a new campaign ID
or a different parent folder; the saved source is retained for further variation.

The equivalent command-line recipe is:

```powershell
python tools/campaign/relay_example.py "E:/NativePorts/StarFoxSNES/game/Starfox-Assets.BIN" NEW_OUTPUT --id ex-sentry-relay --seed 0
```

This opt-in two-player campaign has six mission nodes and five visits per route:
the authored opening, one of the two native branches, a two-door walker room,
a raised-terrain arena and a final flat arena. Open `project.json` in the editor
to change the route, terrain, room or boss programs. Load `campaign.sfcp` through
the existing desktop campaign library. The supplied game bundle remains external.

Three independent pools select room default/pulse (cost cap 3), ridge pulse/patrol
(cap 5) and final patrol/shields (cap 6). Seed 0 chooses default, pulse and shields.
The source, generated project and report remain editable; the report includes
selected boss costs per route. Changing the seed also changes branch wiring, so
replay fixtures must match the actual generated route.

Seed 0's two branches finish at ticks 1886 and 1857 in native simulation, with
both players damaging all three arena bosses. The first route's hidden, silent
software/GPU-window checks match all 19 checkpoints and final state
`652bb5ff4b50eee5`. Receipts are in local validation `sentry-relay-0`. The
alternate route also passes software execution with 19 checkpoints and final
state `a6543b32e3b1fde5`. All 151 campaign tests pass, including 32 seeds covering
all eight relay boss combinations. Its initial
`probe.log` used the wrong branch fixture and is superseded by
`probe-verified.log` and `alternate-probe.log`. Arena geometry remains software
inside either window backend. This is a playable short encounter relay using
existing geometry, not the complete new-campaign or SF64-demake goal. Human
handling, full campaign art, dialogue and balance acceptance remain open.

Relay checkpoint continuation is also verified inside the final shield encounter.
`checkpoint-capture/receipt.json` records a normal slot save at presentation frame
5250 without changing the full reference trace. Fresh software and GPU-window
processes resume the captured runtime state at logic tick 1750 and match both
remaining checkpoints through tick 1886 (`checkpoint-resume/receipt.json`), with
no checkpoint or native-dispatch errors. Test saves/settings stay in isolated
validation directories. This checks in-fight continuation, not just completed
mission checkpoints; it does not add autosaving during fights.

The runtime harness accepts `--save-at-frame N` to retain a normal slot-0 save
for continuation testing. It requires a fresh slot directory and treats a missing
or failed save as a failed check. The receipt lists the saved file. The existing
`--resume --reference TRACE` path checks a separately provisioned campaign
checkpoint against the uninterrupted trace after its restored tick.

The optional whole-route budget now has a playable cap-9 relay validation.
Both branches complete in native simulation (1898/1869 ticks), with each pilot
damaging all three bosses. The main branch matches all 19 checkpoints in hidden
software/GPU-window runs, final state `c88ffff3c71ff17e`. See
[budgeted relay evidence](../../docs/ARENA-BOSS-AUTHORING.md#budgeted-relay-gameplay).
This complements the original seed-0 cap-10-equivalent recipe; costs remain
explicit author estimates and are not calibrated difficulty ratings.

Sentry Relay creation also accepts an optional **Boss cost cap per route**.
Enter 9-14, or leave the editor prompt at 0 to preserve the original recipe.
Cancel keeps the current document; values 1-8 are rejected before creation.
The CLI equivalent is `relay_example.py ... --boss-route-budget 9`; omit the
flag for the original output. The cap applies across the room, ridge and final
boss pools, and is an authored estimate rather than a measured difficulty level.
Capped builds record recipe version 2 and generator metadata version 8; uncapped
builds retain recipe version 1 and their existing seed output.

`relay-budget-create-receipt.json` confirms actual CLI creation produces the exact
previously runtime-verified packs for uncapped seed 0 and cap-9 seed 0. The hidden
creation UI's four tests pass (`relay-budget-create-editor.log`), including budget
forwarding, cancellation, invalid input and existing-folder preservation. All
165 campaign tests pass (`relay-budget-create-tests.log`). An invalid CLI cap
creates no output directory (`relay-budget-invalid.log`). No additional game
replay is needed for these byte-identical packs.

All eight relay boss combinations now have both-branch native gameplay checks:
16 successful five-mission runs, with both pilots damaging all three bosses in
each run. The reusable `tools/fork-relay-matrix.py` chooses representative seeds,
respects their generated branch wiring and retains complete replay recordings.
See [the coverage table](../../docs/ARENA-BOSS-AUTHORING.md#relay-boss-combination-coverage).
This extends template-combination coverage; it does not certify all seeds or
replace human handling and balance review.

### Player mission briefings

Sentry Relay creation now asks whether to include player briefings (default No;
Cancel leaves the current document untouched). The CLI equivalent is
`relay_example.py ... --briefings`, which can be combined with the route-budget
option. This opt-in recipe version 3 adds six original, editable objectives:
Relay Break, Outer Approach, City Circuit, Relay Chamber, Ridge Guard and Relay
Core. Each explains the relevant encounter or traversal, including the opening
branch control and conditional guidance for patrol/shield variants. Edit them in
Routes > Mission > Player briefing. The library's MISSION BRIEFINGS action shows
them before launch; they are not automatic transition screens or generated speech.

Omitting the option keeps existing recipe output. Across seeds 0-31 plus a
cap-9 case, the briefing envelope embeds byte-identical gameplay packs and retains
the same boss choices and route graphs (`relay-player-briefings/payload-parity.json`).
All 167 campaign tests and five hidden creation-dialog checks pass
(`relay-briefings-tests.log`, `relay-briefings-editor-ui.log`). The actual compiled
pack passes seven hidden library navigation cases, with all six pages visually
inspected (`relay-player-briefings/library/receipt.json`). No saves or campaign
files were changed by viewing. These packs require the updated desktop build;
installed Android version 24 does not support them yet.


### Native stage into dockable mechs

`python tools/campaign/arena_example.py ASSETS.BIN NEW_DIRECTORY --mechs`
produces an editable native rail-stage → two-player mech/sentry route using the
existing local asset companion. The example starts two tall persistent bodies
below the normal Arwing entry points. Transform docks into a nearby bay; the
same action ejects a docked core. Health and boost belong separately to each
body and core, and empty bodies remain where they were left.

The starting-pair recipe uses flat open ground; author other geometry in Routes
> Edit dockable mech bodies. It may be combined with an authored boss preset or
lock-on. This route exercises campaign handoff/checkpoint integration; it is not
a completed SF2-derived production rail stage. It requires SFECPK17 support.


The mech recipe now emits revision 2 with Kestrel-aligned bays. The generated
layout supports each pilot ejecting, flying a return circuit and redocking
before the sentry is defeated. Existing revision-1 project geometry is retained;
apply the new Starting pair explicitly in Routes if desired. The validation
probe's `--redock-mechs` flag records both real-flight return circuits and checks
saved continuation before the two-player boss clear.
