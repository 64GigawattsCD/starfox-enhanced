# Campaign projects, version 1

The current implementation supports native-map/path editing, authored map/path
programs, dialogue, route graphs and boss templates. EX routes can also contain
the opt-in two-player sentry arena described below. Full campaign-production
and editor acceptance remain open; supported adapters are declared explicitly.

## Tools

### Editable mission briefs

Each mission may include `brief`, a nonblank string of up to 1,000 readable
characters, with newlines and tabs allowed. It is author-facing source metadata:
the compiler validates it but does not put it into runtime dialogue, objectives
or checkpoints. Changing only the brief leaves compiled pack bytes unchanged.
Routes → Mission editor exposes the text, with pending-edit protection, Store,
Revert and transactional apply/undo. Clearing the field removes it. Older bulk
route edits that omit the field preserve the existing brief.

`campaign_example.py --briefs` adds original objectives and tactics to the four
reviewed mission templates before seeded generation, so the source digest covers
the notes and variants retain them. This does not implement speech or an in-game
briefing screen.

### Sentry arena missions and pack version 7

EX projects may declare `arena-sentry` together with `native-route` and
`ex-two-player`. Such missions use `kind: "arena-sentry"`, an empty
`start_symbol`, empty `records`, and exactly one `clear` exit. The project
must declare `players: [2]`. Native missions retain their normal fields and
may omit `kind` or set it to `native`. Walker transformation uses the arena
controls; arbitrary encounter configuration remains separate work. The existing native-map base
capability remains required.

A clear arena waits for a fresh Start press to follow its route exit. Start
pauses during combat or retries after defeat. Every arena entry initializes
a fresh two-pilot sentry encounter. Campaign checkpoints retain arena shots,
health, respawn countdowns and route progress. The main game uses the same
448x192 software scene/HUD as the standalone prototype; GPU campaign geometry,
lighting and other platform presentation remain separate work.

Packs with flat arenas use `SFECPK07`; non-flat terrain uses version 8 and interiors use version 9 below. The version-4 body remains,
except each routed mission stores a u32 kind after its ID and before its start
symbol: 0 native, 1 arena sentry. Only an arena may have a zero-length start
symbol. A trailing u32 feature word accepts 0 (no native boss meter), 1 (boss
meter), or 3 (boss and component meters), followed by the usual CRC32. Version 7
requires an EX route, a two-player-only mask, and at least one arena mission.
The header start symbol is the native entry symbol, or LEVEL1_1 as a bootstrap
when the entry is an arena; the simulation then transfers ownership explicitly.
Native-only projects still emit versions 4/5/6 with unchanged layout.

`python tools/campaign/arena_example.py EXISTING-ASSETS.BIN NEW_DIRECTORY`
creates a local project and checked pack containing one authored native stage
followed by the sentry arena. Imported source data stays local as below. This
is a mixed-adapter example, not the full generated-campaign deliverable.

### Native authoring tools

Use Python 3.10 or newer. The editor uses standard-library Tkinter. No server,
package install, asset download or third-party editor code is required.

~~~powershell
python tools/campaign/native.py EXISTING-ASSETS.BIN LOCAL-PROJECT.json --root MAP1_1B --report LOCAL-REPORT.json
python tools/campaign/native.py EXISTING-ASSETS.BIN LOCAL-PATHS.json --root MAP1_1B --path FALCO_LV1 --path FROG1_1
python tools/campaign/editor.py LOCAL-PROJECT.json
python tools/campaign/project.py LOCAL-PROJECT.json --patches LOCAL-PATCH-PLAN.json
python tools/campaign/compile.py LOCAL-PROJECT.json EXISTING-ASSETS.BIN LOCAL-PACK.sfcp
starfox_pc.exe --campaign LOCAL-PACK.sfcp
~~~

Keep imported projects local: their source inventory includes bytes from the
user's asset companion. The compiled pack contains only changed byte runs and
metadata. No complete ROM or asset companion is written. Do not commit imported
projects or packs containing source material. Authored synthetic fixtures are
used for CI.

The editor exposes every discovered record, including opaque records. Actor X/Y/Z
placement and native delay-distance fields are editable. Rotation controls are
also exposed. Click placement snaps to each native field's precision; one click
is one undo transaction. Invalid edits roll back. Save uses a temporary file and
atomic replacement; an existing recovery file is never overwritten. Open/import
and close ask before discarding unsaved edits. Preview has silent and finite
hidden-test options. Its visible mode is for an explicit user preview action.

## JSON contract

Required root fields (unknown keys are rejected):

| Field | Meaning |
|---|---|
| format_version | Integer 1; other versions fail explicitly |
| id | Stable lowercase campaign ID, 1–64 characters; letters, digits, underscore and hyphen |
| title, revision | Display title, positive 32-bit content revision |
| base | experience (original/ex), manifest, crc32 and size of the selected base image |
| required_mechanics | Implemented dependencies: native-map, native-path, native-path-program, native-map-program; EX additionally supports ex-two-player, native-dialogue, native-route, ex-bomb-collector, ex-laser-collector, ex-wireframe-collector and ex-player-pickups |
| players | Unique supported player counts, 1 and/or 2; 2 requires ex-two-player |
| entry | Existing mission ID |
| missions | Up to 256 missions; stable IDs, start_symbol, exits and records; optional kind defaults to native |

Each mission has named exits whose values are mission IDs or null for a campaign
ending. Every mission must be reachable from entry and have a path to an ending.
Cycles with an escape are legal. Without native-route, the compiler accepts one mission with clear to null and
retains native stage flow. The explicit native-route adapter executes authored
mission links and campaign endings.

Each record has a stable ID, a base-image file offset, lowercase hex source bytes,
and a fields array. Empty fields mean opaque. Fields have stable ID, relative
byte offset, width (1–3), signed flag, positive scale and integer value. Values
are represented as little-endian integers multiplied by scale. Fields cannot
overlap or leave their source record; source records cannot overlap. IDs are
scoped to their containing mission/record.

Native map delay is travel distance, not elapsed time. Future host timeline
adapters will use source logic ticks. Neither is measured in presentation frames.

## Import limits and preservation

The importer validates the existing companion's layout and all CRCs in memory.
It follows known native map calls, jumps, loops and both conditional branches.
Inline CPU blocks stay opaque. The existing runtime's self-identifying
end_65816 fall-through marker permits continuing after a block; it is not a CPU
disassembler and does not discover every CPU-controlled branch. Unknown opcodes
stop that branch. The optional JSON report records these limits.

Unsupported and undiscovered bytes remain in the unchanged base image. A no-op
import compiles to zero patches. Compilation verifies every recorded source span
against the whole-image size/CRC and manifest before emitting changes. It never
reassembles an unsupported instruction or relocates native code.

## Runtime pack

Version 1 uses magic SFECPK01, little-endian 32-bit integers, then:

1. Manifest, base CRC32, base size, experience (0 original / 1 EX), revision.
2. Campaign ID, UTF-8 title and start symbol, each prefixed by its byte length.
3. Patch count; each patch contains offset, byte count, expected bytes and
   replacement bytes of that same count.
4. CRC32 of all preceding pack bytes.

The file is bounded to 1 MiB. Patches must be sorted, disjoint and in bounds.
All expected bytes are checked before any mutation. Only the selected in-memory
base image changes. The existing asset companion and ordinary launch behavior
are retained. A pack cannot override its base/map through positional launch args.

Explicit Windows desktop launches store settings and progression under
campaigns/pack-ID/revision-N relative to their data root. Hidden validation uses
its supplied scratch data root. Legacy-data migration is skipped for pack
launches. Revision-specific storage avoids silently mixing modified content
with a prior revision's state. A full in-game campaign selector and other-platform
storage integration remain open.

## Native path parameters

Optional --path NAME arguments import exported PATH_NAME entries alongside map
records. Decoding uses exported P_* constants, not retail opcode numbers: EX
inserts commands into the dispatch table. Path branch/call targets are followed
statically and kept read-only. Unknown commands, including inline CPU execution,
stop that branch and appear in the import report. Path offsets are 16-bit offsets
from the cartridge's PATHS base, with LoROM bank mapping handled explicitly.

Editable parameters include wait ticks, velocity, relative world/rotation changes,
loop counts, distance/comparison thresholds and supported child-spawn parameters.
These are existing native command parameters, not a new host timeline language.
Arbitrary property writes, dialogue/sound references and native strategy pointers
remain opaque pending their typed adapters. The editor can filter Actors, Paths
or Controls and search record/field names. A path parameter change uses the same
atomic undo and checked patch pipeline as actor placement.

The verified EX sample imports FALCO_LV1 and FROG1_1: 79 path records, including
one explicitly opaque CPU boundary. A FROG1_1 wait edit from 38 to 48 ticks loaded
and cleared the full two-player stage through the desktop runtime. This does not
establish complete path creation, retargeting, arbitrary boss authoring or native
CPU-code round-trip reconstruction; untouched CPU bytes remain in the base image.

## Authored native path programs

Projects may additionally contain a programs array and declare native-path-program
in required_mechanics. Each program has format_version 1, a stable id, an exported
PATH_ target and commands. Every command has a stable id, a typed op and exactly
its supported operands. Branch targets name steps and resolve after instruction
layout. See examples/campaign for source examples and their tested scope.

Operations: wait (ticks); velocity (signed value); move-x/y/z and rotate-x/y/z
(signed delta); jump (target); if-distance-less (distance, target); set-health
(value 1–127); if-health-at-most (value 1–127, target); weapon (name); fire-forward and
fire-at-player; collision, relative-to-player and behind-player removal toggles;
end and remove. Health conditions apply to living objects (1 through threshold);
native death handling owns zero health. Aimed fire retains source targeting.

Programs require unique/reachable steps, valid targets and no fallthrough into
old source after the final command. Every cycle must pass a positive wait.
Assembly resolves exported opcodes/property offsets and confines code to its
slot, bounded by the next exported PATH_ entry. Oversized programs, missing
symbols, overlapping programs and conflicting native-field edits fail. Patches
still carry expected source bytes and apply atomically in memory.

This explicitly replaces a path body. All native callers of that entry use it.
The compiler does not fix arbitrary external jumps into the old body; native
caller analysis and mission playtesting remain necessary. Source outside the
compiled body is preserved. This is separate from lossless no-op importing.

The editor's Authored paths dialog edits the program array, loads source examples,
and applies changes as one undo transaction. Save/load retains authored programs.
Validation works without assets; final compilation requires the companion for
symbols and space bounds. Field-only patch export rejects projects containing
programs rather than silently omitting them.

## Authored encounter prefixes

Projects may contain map_programs and declare native-map-program. Each version 1
program names its id, mission, exported map target, imported resume_record and
commands. The compiler replaces a bounded prefix and rejoins that exact record
in the same map bank. This preserves the selected native boss and outro.

Commands support spawn-native (shape, strategy, x/y/z, delay), spawn-path
(shape, PATH_ path, x/y/z, delay, health, damage), and wait-distance (distance).
Shapes and strategies must resolve through the native tables. Path and health
initialization occurs before the first delay. Delays are travel distance.
Programs must fit before the continuation; conflicting patches are rejected.
Native map jumps encode bank-relative offsets, distinct from CPU addresses.

The Encounters dialog loads or edits program arrays as one undo transaction.
Authored actors also appear in the placement tree for numeric or canvas editing.
All supported encounter operands have direct controls: shape, strategy, path,
health/damage, radio dialogue/channel, boss objective and branch outcomes.
Dialogue and authored-boss paths use project selectors. Boss objectives offer
preceding supported bosses whose completion has not already been consumed.
Branch continuation choices are unique imported records at or after the default
continuation in its native bank; special exits offer declared outcomes other
than the opposite branch. Every edit remains a validated undo transaction.

Shape, strategy and ordinary native path controls suggest symbols already used
in the project and also accept typed names. Project validation checks their
syntax and dependencies; compilation with the asset companion checks actual
native bindings and table membership. These suggestions are not a complete asset
catalog. Select an authored command and choose **Edit steps** to add/remove,
reorder, rename or change its operation. The Encounters JSON dialog remains
available for bulk editing.

### Typed supplies

EX encounters support a stable supply slot with the following command:

```json
{"id":"supply-item","op":"spawn-pickup","kind":"bomb","x":0,"y":-150,"z":1600,"delay":0}
```

Supported kinds are bomb, laser, wireframe and none. Bomb uses ITEM_5 /
ITEM5_ISTRAT, laser uses ITEM_7 / ITEM7_ISTRAT, and wireframe uses ITEM_6 /
ITEM6_ISTRAT. Authors do not pair an arbitrary shape with a pickup strategy. None emits no spawn but preserves the command ID, coordinates and
post-command travel delay. A positive delay still emits the native distance wait;
zero delay adds no wait. Native continuation, boss objectives and other commands
retain their normal compilation rules. Other kinds and extra native-binding
operands are rejected.

Bomb and none require ex-bomb-collector or ex-player-pickups. Laser and wireframe
require ex-player-pickups so transformed P2 remains eligible, including the pinned
layout and checked native lookup repair. This is an EX-only command. The repair applies to native
bomb pickups throughout the selected pack; disabling one typed slot does not
remove that dependency. See the [pickup audit](PICKUP-ADAPTER-AUDIT.md) for shared
reward, cap and lifecycle behavior, including the inactive counter after P2 removal.
Original projects reject this mechanic.

Edit steps offers spawn-pickup and its typed kind/position/delay fields. Applying
a typed supply draft or importing an encounter containing one adds the collector
dependency in the same undo transaction. The property inspector also edits kind.
If ex-player-pickups is already selected, the editor retains that choice without
adding the older adapter. ex-player-pickups replaces the bomb, laser, wireframe
and wireframe P2 model lookups with active-player identity checks, independent of
ship shape. It takes precedence over the three older collector capabilities when
both are declared, emitting each repaired region once. Existing projects without
it retain their previous pack bytes. Choosing laser/wireframe through the inspector,
step editor, encounter import or a supply pool adds this dependency atomically.
Laser follows native shared progression and P1 wing-repair precedence; wireframe
refreshes P1 and a living P2. See the pickup audit for exact native reward policies.
Unknown kinds roll back without changing the document. Edit steps opens on the
selected command. Existing seeded placement varies supply X/Y with stable IDs,
independently of whether its kind is bomb or none. Supply choice pools below add
seeded selection and bounded counts of enabled slots.

### Structured command drafts

Edit steps works with both authored paths and encounter programs. Select an
existing step to edit its ID, operation and typed operands. **New step** starts
a command after the selection; **Store step** puts the form into the draft.
Move up/down stores pending form edits and changes execution order. Delete removes
the selected step. Selecting a different step preserves an unstored form: use
Store step to keep it or **Revert form** to reload the draft values. Revert form
also discards a pending new step without closing the program draft.
Renaming a path step updates local branch targets; renaming an encounter actor
updates its boss-objective references. Native symbols and radio IDs are distinct
references and are not renamed as a side effect.

Drafts may temporarily contain unresolved references or invalid ordering.
**Validate and apply** stores the current form and validates the whole project
before making one undoable change. A rejected draft stays open for repair and
does not modify the document. **Cancel** discards the draft. A draft cannot
overwrite program changes made since it was opened. Native slot capacity and
asset bindings are still checked by Compile pack with the existing companion.

Operation changes reset the operand form to that operation's defaults; review
the values before storing. Path loops still require positive waits, every firing
path needs weapon initialization, and boss waits must follow their matching
spawns. Reordering does not automatically rewrite these gameplay rules. Program
metadata is available through **Program metadata** in the same draft; route
metadata is edited through **Routes → Mission editor**.

### Creating programs and editing their bindings

Use **New program → Authored path / Encounter** to create a program without JSON.
Set its stable ID and native target in Program metadata, then build its commands
with Edit steps. New paths start with an end command; new encounters start with
a one-unit distance wait. These are editable starters, not finished content.
Replace the placeholder target with an exported native slot before compiling.

Path metadata includes an optional native defeat signal and boss meter maximum.
A meter requires the defeat signal and a native-route campaign. Changing an
existing path target retargets authored spawn-path and spawn-path-boss references
in the same atomic transaction. It does not rewrite opaque native callers.
Encounter metadata selects a mission and one of its imported continuation
records. Compilation still verifies that the continuation follows the target in
the same native bank and that the authored commands fit the available prefix.

**Store metadata** changes only the draft. Validate and apply commits metadata,
commands, required path/encounter capability and any actor retargeting together.
Undo restores the previous program and references, including absence of a newly
created category. Conflicting edits made after opening a draft are rejected.
The opening-patrol example introduces four actors, then rejoins the native
Corneria boss. Software and GPU replays clear at tick 1752 with identical traces.
This is bounded encounter authoring; arbitrary objectives, new boss completion,
relocation remain separate work; multi-mission execution uses the route adapter below.

wait-native-boss adds a typed defeat objective referring to a prior spawn-native
actor ID. Its first supported strategy is BOSS7_ISTRAT. Objectives must be
sequential and each completion can be consumed once: the native completion flag
cannot identify overlapping bosses. Assembly uses CHKBOSSDEAD through mapif,
which yields on false and consumes the defeat flag on true. It neither infers
victory from disappearance nor writes a victory flag. The native-boss-objective
example authors the boss spawn and wait, then resumes record-0313b8 for results.
Authored native path bosses now have a separate death-signal adapter below.
Arbitrary native strategies still need their own completion adapter and playtesting.

Authored path steps also appear directly under Paths in the editor. Numeric
operands use validated fields; branch targets use a selector of stable step IDs.
Edits reject invalid bounds, missing targets and non-yielding loops atomically.
Undo/redo restores both values and references after program replacement. This
includes health thresholds and phase waits; adding/reordering operations remains
available through the Authored paths dialog. Hidden UI checks exercised a
two-phase template, numeric edits, undo/redo and branch target selection.

## Native radio dialogue

EX projects may declare native-dialogue and contain a dialogue array. Each line
has a stable id, a MESSAGES or MESSAGES2 table, a 1-based native index (1–255),
and printable ASCII text. The compiler verifies the selected table entry, native
body, terminator and slot capacity. It preserves the speaker, radio sound and
colour header, writes a terminator and clears the remaining text bytes. It does
not relocate native text. All native callers of that slot use the replacement.
Shared/overlapping dialogue bindings and conflicting field edits are rejected.

Inspect a slot and optionally save an editable entry with:

    python tools/campaign/dialogue.py <existing-asset-bundle> MESSAGES 1 --output <local-line.json>

The editor Dialogue dialog loads entries, validates changes and supports undo
and redo. Final compilation reports capacity errors against the existing assets.
An encounter command with id, op=say, dialogue=<line-id>, channel=1 or 2 triggers
that line through the native radio system. Native interruption/timing rules apply.
Custom portrait/audio assignment, relocated long text and authored translations
remain future adapters; this implementation preserves the selected native slot.

Legacy packs with dialogue use SFECPK02. The version-1 header and patches are followed
by a 32-bit dialogue count, then each line's 32-bit image offset (colour byte)
and length-prefixed stable ID, before the final CRC32. Version-1 packs remain
supported. IDs and offsets must be unique and in bounds. The image carries this
metadata to its renderers, which use the authored native text instead of a stale
built-in translation at that address. Unmodified lines retain localization.

Radio lines also appear under the Dialogue filter for direct text editing and
a wrapped text preview. Native font/layout and actual portrait presentation are
verified by launching a pack preview; the editor preview is for text review.

## Authored campaign routes

For a reproducible combined stage with placement, a radio trigger, a two-phase
boss, health meter and route outcomes, run tools/campaign/example.py with the
existing reviewed EX companion and a new local output directory. See
[campaign examples](../examples/campaign/README.md). Its editable project retains
all imported source records, and its report records the recipe/template identity
and conservative importer warnings.

EX projects declaring native-route execute the mission graph. Route metadata
was introduced in SFECPK03; the compiler emits SFECPK04, or SFECPK05 for authored boss meters. Every mission needs clear as its default outcome. Optional native-N keys
select an exact native completion signal (1–7 or 11–16); null ends the campaign.
The first completion signal selects the branch; the late native direct-stage
handoff during results does not replace it. Death/game-over remains native.
Every mission must be reachable and have a path to an ending. Escapable cycles
are allowed. Structural reachability does not prove that an encounter can emit
every declared outcome.

The runtime retains the native tally before normal transitions, then initializes
the selected stage directly. Special exits use their transition fade before the
route handoff. It records campaign clears and score outside the cartridge-sized
percentage array. Mission position and totals are included in game save states
and checked against the exact compiled pack identity on restore. Ordinary v1/v2
packs and non-campaign archives retain their previous behavior. Campaign library selection and checkpoint resume are described below.

Version 3 retains the v2 dialogue section (zero entries is allowed), followed by
entry mission index, mission count, and each mission: length-prefixed ID and
start symbol, exit count, then length-prefixed outcome name and target index.
All counts/indices are 32-bit little-endian; 0xffffffff denotes an ending. The
whole-file CRC remains last. Decoding validates bounds, identities, graph
reachability, termination paths and consistency with the header start symbol.

Routes → Mission editor provides an entry selector, a mission list, native start
fields and destination selectors for clear and all supported native-N exits.
Choose (Campaign end) for an ending. Add mission creates a draft node; connect an
existing exit to it before applying. Add/remove exits and Store mission update
only the draft. Pending form edits must be stored or reverted before selecting
another mission. The exit form scrolls to accommodate every supported outcome.

In EX projects, Add sentry arena creates a typed arena node with the existing
two-pilot sentry encounter. Native start and additional exit controls are
disabled for that node; its clear destination remains editable. Applying a
route containing an arena selects two-player-only support and adds the required
mechanics in the same undo transaction. The dialog explains this change before
apply. Native source records are retained. Removing the last arena does not
silently expand the project's supported player counts or remove dependencies.

Renaming a mission preserves its imported records and updates entry, incoming
links and authored encounter mission bindings together. Delete mission leaves
incoming links for explicit repair and rejects deletion while encounter programs
still belong to the mission. Validate and apply checks the entire graph before
one undo transaction; unreachable nodes, missing destinations, routes with no
ending and stale drafts cannot overwrite the document. Cancel discards the draft.

Routes → JSON editor remains available for bulk editing; it retains source
records by existing mission ID, so use the mission editor for reference-aware
renames. It includes mission kinds and preserves an existing kind if an older
bulk edit omits that field. Explicit arena additions have the same atomic
dependencies/player-mode change as the typed editor. New missions start with
empty record inventories. Native missions share the compiled in-memory image, so
reusing the same native map also reuses its edits. Distinct encounter variants
need distinct native slots or a later per-mission asset adapter.

The host re-arms EX's native P2 creation gate after a routed mission handoff
when two-human mode is selected and P2 still has lives. Native creation and
health rules remain responsible for the new ship; AI and multitap modes are
not converted. Native exit 10 retains game-over/Continue handling. Credits-only
exits 8/9 are outside the authored-route adapter and must not be used as mission
completion signals.

## Mission checkpoints

Routed packs save campaign-checkpoint.sfe after each mission handoff and at
campaign completion, inside their campaign/revision data directory. This is an
atomic full runtime snapshot: simulation, route position/totals, audio and pending
commands. Ordinary direct launches and non-routed packs do not create this checkpoint; built-in campaigns selected through the library checkpoint at native stage results.
A failed write reports an error while play continues; it does not replace a
valid prior file with a partial snapshot. Manual save slots remain available.

Launch with --campaign PACK.sfcp --resume to restore it, or enable Resume
checkpoint before Preview in the editor. Without --resume, the campaign starts
from its entry mission; its next completed mission replaces the checkpoint.
Resuming a completed campaign shows the completion summary. A missing, corrupt
or mismatched checkpoint is an error, never an implicit new game. Changing pack
contents changes its identity and requires starting a new run. There is no
automatic mid-mission save or rewind of failed encounters.

## Player setup and version 4

The current compiler retains the project players declaration in SFECPK04.
After the five existing header integers it writes a 32-bit player-count mask:
bit 0 permits one player and bit 1 permits two. At least one must be set; no
other bits are valid. Original currently permits only one player. After patches
and the dialogue section (zero entries allowed), a 32-bit route-present flag
(0 or 1) precedes the existing route payload, when present. CRC32 remains last.
Versions 1–3 remain readable. Their missing player declaration uses the legacy
adapter defaults: Original permits one, EX permits one or two. Recompiling an
old project changes the pack identity, so old checkpoints belong to the old pack.

Use --campaign PACK.sfcp --players 2 for a new local co-op session. New packs
default to one player when allowed, otherwise two. Unsupported or malformed
choices fail before launch. The editor Players control reflects the project
declaration. Resume uses the saved mode; an explicit --players argument must
match it and cannot convert a running timeline into a different player count.
The production setup uses EX's native human-player spawn gate and preserves its
health/lives rules. Replay tests use this same launch path for new packs.

A pack stays on its declared base experience across runtime restarts. Switching
Original/EX in its settings cannot silently attach its route to different assets.
Ordinary launches retain left/right experience switching. The campaign library
provides explicit New/Continue and player selection as described below.

## Desktop campaign library

Open --campaign-menu, or --campaign-library FOLDER to use a particular pack
folder. Normal desktop startup also opens the library when .sfcp packs are
present in campaigns/packs beside the executable. Direct --campaign launches
remain available for editor previews. Do not combine direct campaign/asset
arguments with library selection. Windows and Linux desktop are supported.

The list includes Original, Star Fox EX and up to 256 pack files. Subfolders
are not scanned. An oversized library must be split into smaller folders; it
does not load an arbitrary subset. Malformed packs appear as unavailable.
Duplicate IDs/revisions are blocked together because they would share saves.
Different revisions have separate progression. Nothing is installed or rewritten
by browsing. Pack/base verification still runs before gameplay begins.

Use arrow keys/D-pad to navigate, Enter or A to select, Escape or B to go back.
Mouse selection and double-click are supported. A campaign's details provide
New Game, Continue and its permitted player modes. Left/right changes players.
Continue keeps the saved player count. A visible checkpoint is validated on
load; a corrupt or mismatched file produces an error and remains untouched.

Library-selected built-ins use campaigns/builtin-original and campaigns/builtin-ex
under the data root. Packs retain campaigns/pack-ID/revision-N, shared with their
direct-launch path. Existing installed saves are not migrated. Built-in New Game
retains the real pre-game/native menus; EX applies the chosen human-player mode
on entering gameplay. Original remains single-player. Native stage results save
a built-in checkpoint; special exits without a tally are not yet a built-in
checkpoint boundary. Routed pack checkpoints remain at handoffs/completion.

Press F4, or A on the setup menu's Campaign row, to return to the library.
Confirming releases the current game/audio/render session before opening the
selector. The last checkpoint is kept; current mid-mission progress is not saved.
Cancel keeps the current run. Raw custom asset launches must restart with the
companion bundle to use this library. Preview/editor sessions do not autosave.

The co-op harness supports --library-selection with --campaign-project to drive
this real UI before replaying. With --resume it selects Continue and verifies
the remaining reference checkpoints. UI scripts are finite test-only controls,
active only with STARFOX_TEST_FRAMES; ordinary input follows the same paths.

## Conditional encounter continuations

An encounter can end with branch-byte to choose between imported native map
continuations. This is a read-only equality test, sampled when the map reaches
the command. For example:

```json
{"id":"wingman-lost","op":"branch-byte","field":"falco-health","equals":0,"then_record":"record-000090"}
```

The true path jumps to then_record; the false path uses the program's existing
resume_record. The branch must be the last authored command. Its target must
be a uniquely identified imported map record, at or after the default
continuation, in the same native map bank. A unique record from another mission
may be reused because missions share the compiled image. Compilation checks
base bytes and prevents branches into the overwritten prefix or another bank.
Do not point at an arbitrary byte offset or an interior instruction operand.

Supported fields are players, player-one-lives, player-two-lives, falco-health,
peppy-health, slippy-health, player-one-buttons and player-two-buttons. Values
are bytes (0–255). Button fields read the native controller high byte: B=128,
Y=64, Select=32, Start=16, Up=8, Down=4, Left=2, Right=1. Equality compares the
whole byte, including simultaneously held buttons. Low-byte buttons are outside
this first condition adapter. Other memory addresses and callbacks are rejected.

The compiler emits native mapjmpvareq, whose byte equality has identical native
and host behavior. It does not use the native signed-subtraction ordering tests
for thresholds. The editor lists branch conditions under Controls, with a field
chooser and editable value/destination; invalid edits roll back and undo/redo
preserves the entire transaction. The Encounters JSON editor can add the command.

This selects a continuation within the current mission. It does not itself
finish a mission, synthesize a native exit, or select a route-graph node. The
chosen native content still controls completion; the route graph consumes its
existing native-N outcome. A timed player choice needs an authored cue and
approach interval. Required mechanics and compiled pack version remain unchanged.

### Conditional mission outcomes

A terminal finish-branch command completes an authored encounter and selects
one of two explicit native-route exits:

```json
{"id":"choose-next-mission","op":"finish-branch","field":"falco-health","equals":0,"then_exit":11,"else_exit":12}
```

The current mission must declare both native-11 and native-12 (or the selected
values) in its exits object, in addition to clear. Each may target a different
mission ID or null for a campaign ending. The pack must require native-route.
The condition uses the same byte aliases and equality as branch-byte. The editor
exposes its condition and numeric outcomes with transactional validation/undo.

Allowed values are 11 through 16: native special-exit fades, with white fade for
16. Ordinary tally exits 1 through 7 require the native outro and are deliberately
rejected here; continue to an imported outro with branch-byte for that behavior.
The resume_record still bounds available prefix space but is not executed by
finish-branch. The command writes LEVELFINISHED using native map bytecode and
stops that map; the existing runtime advances the route and carries co-op state.
It does not clear enemies or alter boss health. A supported spawned native boss
must have its wait-native-boss objective consumed before this command. Other
encounter goals remain the author's responsibility; this is not a general
arbitrary-boss objective detector.

### Authored path boss objectives

A path program may declare defeat_signal: true. Compilation installs a native
WhenDead trigger before its entry and appends a non-yielding callback. That
callback emits a signal only when native health reaches zero. Path labels are
relocated around the trigger, and both trigger and callback count toward slot
capacity. The native explosion/death behavior remains responsible for the actor.

Use spawn-path-boss with the same fields as spawn-path, then wait-path-boss with
the actor's stable boss ID. The path must resolve to exactly one authored program
with defeat_signal. Objectives are serial: finish one before spawning the next.
The adapter reserves the low byte of MAPVAR4 for the encounter, resets it before
spawn and waits for the death callback. Do not reuse that variable or introduce
other native callers of the signal path during the encounter. The existing
native-caller analysis requirement for replaced PATH_ slots still applies.
Ordinary spawn-path rejects signal paths to avoid competing event producers.

Removing the actor, moving it behind the player or losing it through path failure
does not satisfy this objective. Such a broken encounter remains incomplete.
The map wait yields through a one-unit distance wait; it requires forward map
travel, so stationary/all-range adapters need their own scheduling implementation.

Typed set-health and if-health-at-most use 1–127. Native collision damage skips
HP with its high bit set; values 128–255 are not ordinary larger health pools.
spawn-path-boss also requires 1–127. Use an explicit weapon command before fire:
{"id":"arm","op":"weapon","name":"relslowelaser"}. Every control-flow path
to fire-forward/fire-at-player must initialize a weapon. Supported names are the
reviewed native weapon aliases in program.WEAPONS; the editor offers a dropdown.
A missing weapon previously sent the prototype through an invalid native firing
path. Existing authored firing programs must add this initialization.

See examples/campaign/two-phase-boss.program.json and
authored-path-boss.encounter.json for a complete prototype pairing. This validates
a single damageable actor, two attack phases and lethal-damage completion;
parented weak points, richer phase controls and finished boss art remain broader
authoring work. The paired-component adapter below adds aggregate health.

### Authored boss meters and pack version 5

A signaled path program may also declare boss_meter: 120 (maximum 1–127).
Its set-health operations and the encounter's spawn health cannot exceed this
maximum. It requires native-route. The native callback publishes actor health
and maximum each update, and emits the death signal only on zero HP.

Metered packs use SFECPK05: the version-4 layout followed by one little-endian
32-bit feature word immediately before the checksum. The supported value is 1
(authored boss meter bridge); other values and missing routes are rejected.
Packs without this feature remain version 4. Readers retain versions 1–4. The
full pack checksum still identifies the route and its compatible saved states.

The native PATH export instruction addresses WRAM, while the existing boss HUD
uses Super FX memory. The explicitly enabled bridge copies fresh samples after
native strategies. The adapter reserves all of MAPVAR2/MAPVAR3 and the MAPVAR4
signal byte: MAPVAR2 low is maximum, its high byte tracks meter ownership;
MAPVAR3 low is current HP, its high byte is the 0xa7 sample marker. The bridge
clears sample fields before each tick and retires an owned meter if its actor
no longer publishes. It leaves ordinary native meters alone when it does not
own one. Reserved adapter bytes are included in native save state.

Only a single authored boss meter may own this version-5 channel at a time.
Version 6 below adds a separate paired-component adapter.
The ownership/sample protocol does not make actor disappearance a defeat.

When boss_meter is present, the callback uses a native every-update trigger with
an explicit zero-HP branch, rather than the death-only trigger. The editor shows
a Boss meter row under the authored path, with validated maximum editing and
undo/redo. Enable the optional property in the Authored paths document first.
Authored path bosses must finish their wait-path-boss objective before any
continuation into native map content.

### Paired boss components and pack version 6

A metered, signaled path may declare `boss_component: 0` or `1`. Spawn it with
`spawn-boss-component`, the usual path-boss operands and a matching `slot`.
Both spawns must have delay zero, with slot 1 immediately following slot 0.
Each path requires its own bounded native slot and a maximum of 1–127 HP.
The group owns the boss channel until its objective is consumed:

```json
{"id":"defeat-cores","op":"wait-boss-components","left":"left-core","right":"right-core"}
```

The references are stable actor IDs in slot order. Neither a single authored
boss nor a native boss objective may overlap a pending pair. Both native death
signals are required; disappearance alive leaves the objective incomplete.
As with single path bosses, the wait requires forward map travel. The editor
offers matching path choices, component slots and both objective references;
renaming an actor updates the references atomically.

Packs containing component paths use `SFECPK06`: version-4 body, then a 32-bit
feature word of **3**, then CRC32. It requires a route and enables both the
single and paired bridges. Versions 1–5 remain readable and their encoding and
save layouts remain unchanged. The recipe's default single-boss pack stays v5.

Version 6 additionally reserves MAPVAR1 as control: `0xc02b` begins a pair,
`0x5101` begins a single authored boss. The compiler clears MAPVAR2–4 before the
new objective; the host consumes control and resets its cached component maxima.
For a pair, MAPVAR2 and MAPVAR3 respectively carry slot 0/1 samples: low byte HP,
high byte `0x80 | maximum`. MAPVAR4 low/high are the respective death flags.
Only native zero HP publishes death. Each update clears sample words before
native strategies, so an absent actor cannot leave stale HP on the meter.

The host sums fresh health and caches each maximum until both components die.
Thus losing a defeated actor does not shrink the denominator. An alive component
with no sample hides the meter without completing the objective. The mode and
cached maxima are included in v6 route saves; invalid saved ranges are rejected.
Single authored bosses in v6 use their existing callback with explicit control
ownership. Ordinary native meters retain control outside authored objectives.

These four MAPVAR words must not be reused by native content while this adapter
owns them. Audit all callers when replacing exported path slots. The tested
recipes cover one simultaneous pair and two consecutive pairs with separate
damage/attacks, aggregate HUD and save restoration after one dead component is
removed. The second pair starts without an added cleanup delay and requires
fresh death signals. These adapters do not attach parts
to a parent, implement invulnerable cores, or provide arbitrary component counts.

## Seeded offline variations

In the editor, choose **Seeded variation** from an original authoring project.
Set a new campaign ID, seed and option values, then **Review changes**. The table
shows every affected entity/field and its before/after value. Changing any setting
clears the table and disables saving until another review. **Save variation copy**
asks for a parent folder and creates a new subfolder named after the campaign ID.
It writes project.json and report.json without changing the open project or its
unsaved edits. Open the saved project to edit, compile and preview it normally.
Closing the dialog before saving discards only the variation draft. Changes to
the source document while the dialog is open require reopening the controls.

`tools/campaign/variation.py SOURCE.json NEW-DIRECTORY --id NEW-ID --seed 42
--placement-radius 64 --wait-percent 25 --route-exits` produces an editable
project.json and a before/after report.json. Choose a distinct campaign ID for
each variation to isolate its progression. The output directory must not exist.
Open the generated project in the editor, compile it against the same local
companion, and preview normally. Generation itself reads no ROM or companion.

All option groups default off; enable at least one:

- placement-radius (0–512) varies X/Y of authored encounter spawns, including
  authored/native bosses, within the requested radius and signed native bounds.
  It retains Z, spawn order/delay, IDs, models, paths, health and objectives.
- wait-percent (0–50) varies positive authored path waits within that percentage
  of their original value, rounding the allowed delta down. Waits remain 1–255;
  zero waits remain zero, and validated yielding loops stay yielding.
- route-exits permutes explicit native outcome destinations within each mission,
  retaining the clear fallback. Each adjacency multiset stays identical, so
  existing reachability and paths to endings are preserved. It does not invent
  missions, exits or a new graph, or randomize the content of imported records.

Generated projects add optional `generation` metadata: generator
`native-variation`, version 1 (2 with enemy options, 3 with cost limits), unsigned 32-bit seed, canonical source-project
SHA-256 and the complete options object (`placement_radius`, `wait_percent`,
`route_exits`). Validation rejects unknown versions and malformed settings.
The original project is unchanged; start from it when selecting another seed.
Stacking a new generation pass on an existing variation is rejected. Manual
editor changes retain the generation provenance; that metadata describes the
starting variation, not a guarantee that later edits still reproduce it.

Version 1 derives each choice from a SHA-256 digest of its generator/version,
seed, stable entity/field key and rejection counter, encoded as compact ASCII
JSON. Bounded rejection selects an integer without depending on Python's random
module. Independent option groups and unrelated list reordering do not change
an entity's choices. The report records every actual edit. Compiled packs retain
their existing format; seed provenance lives in the editable project/report,
while pack identity continues to bind compatible runtime checkpoints.

Validation establishes structure and operand bounds, not playability of every
seed. Placements can still create poor encounters; review and playtest generated
content. The tested seed-42 two-pair stage clears with two players. Broader enemy
and pickup type coverage, difficulty budgets, arbitrary boss construction and
whole-campaign generation remain separate work. Explicit enemy pools are below.

### Enemy choice pools

Optional project `enemy_pools` defines bounded arrays of complete, author-selected
model/behavior combinations. Each pool has `id`, `op`, `variants` and `targets`.
The operation is spawn-native or spawn-path. Each target has encounter and actor
IDs; it must resolve to an ordinary spawn of that type and belong to only one
pool target. Each of 2–32 variants has a stable id and all replacement fields:
shape/strategy for native spawns, or shape/path/health/damage for path spawns.
Path health is 1–127. Native BOSS-prefixed strategies and signaled authored paths
are excluded. Spawn coordinates, delays, IDs and objectives are not replaced.

See examples/campaign/enemy-pools.json. **Enemy pools** in the editor loads and
edits the JSON array transactionally. Actor and encounter renames update target
references; authored path retargeting updates variant paths atomically with undo.
Deleting referenced content requires repairing/removing the pool bindings first.
Every variant must use compatible models and behaviors: structural validation
does not establish that a native combination plays correctly. Compilation checks
the selected combination's symbol/table bindings against the local companion.

Enable `--enemy-choices` or its Seeded variation checkbox. This adds boolean
enemy_choices to options and emits generation metadata version 2. Version 1 stays
readable; its existing choice algorithm, default recipe and compiled results are
unchanged. Version 2 uses that same version-1 draw algorithm with a separate
enemy-pool/entity key, sorting variants by stable ID before selection. Reordering
pool definitions, target lists or variants cannot change a target's selection.
The report includes enemy_selections with pool, encounter, actor and variant IDs;
the UI displays these alongside before/after field edits. A pool is required to
enable the option. Pool definitions remain in the generated editable project.

The reviewed example mixes left/right native interceptors and standard/light
path patrols while retaining both paired-boss objectives. All four choices appear
in the tested seed42 run. This is explicit enemy-template selection, not a general
random native-strategy mixer or a solved difficulty-budget system.

### Enemy pool cost limits

A pool may add `max_cost` (1–512000). When present, every variant must include
`cost` (1–1000). Costs are author-assigned threat estimates, not calculated from
health or a guarantee of player difficulty. The cap applies to all targets of
that pool, including targets in different encounters. Use separate pools for
separate encounter limits; unpooled actors and bosses are outside these sums.

Validation rejects a cap below the cheapest variant cost times the target count.
Generation sorts targets by encounter/actor ID, reserves the cheapest possible
completion for the remaining targets and draws only from affordable variants.
It always fills every target and never exceeds the cap. It does not retry until
a favorable seed appears, remove actors, or promise uniform sampling across all
possible complete combinations. Earlier sorted targets can spend more of the
shared budget. Reordering JSON arrays has no effect.

With enemy choices enabled and any cost-limited pool present, generation metadata
uses version 3; option fields are unchanged from version 2. Older unconstrained
seeds reproduce unchanged. Cost is selection metadata and never an actor operand.
The report includes per-selection cost plus enemy_budgets with pool, maximum,
used and targets; the editor displays used / maximum rows in the review table.

Load examples/campaign/enemy-pools-budgeted.json through **Enemy pools** for the
example stage. The patrol pool allows 3 total cost for two targets: standard costs
3 and light costs 1, so both must be light (used 2). Raising the limit to 4 permits
one standard patrol. The interceptor pool uses two cost-1 actors with a cap of 2.
Compile and playtest to calibrate these estimates. Timing variation, scenery,
boss pressure and co-op resource balance need separate difficulty assessment.

### Supply choice pools and opportunity limits

Optional project `supply_pools` defines an array of pools, each with a stable id,
min_count, max_count and targets. Each target has encounter/actor IDs and must
resolve to a typed spawn-pickup command. A slot can belong to only one target
across all supply pools. Pools contain 1–512 targets, with integer bounds
0 <= min_count <= max_count <= target count. Empty, duplicate, unknown and
non-supply targets fail validation. Equal bounds force an exact count, including
zero or all slots. A project can contain up to 128 supply pools.

```json
{"id":"approach-supplies","min_count":0,"max_count":1,
 "targets":[{"encounter":"authored-path-boss","actor":"supply-item"}]}
```

Enable `--supply-choices` or its Seeded variation checkbox. For each pool the
generator draws a count within the bounds, sorts targets by encounter/actor ID,
then deterministically shuffles their indices and enables that many slots.
Selected slots use an optional pool kinds array; omitted kinds retains bomb-only
behavior. For example, "kinds":["bomb","laser","wireframe"] allows all reviewed
supplies. The array must be nonempty, unique and exclude none. Allowing an upgrade
requires ex-player-pickups even if current slots are disabled. The generator sorts
kinds and draws separately for each enabled target; disabled slots become none. IDs, coordinates, travel delays
and command order stay intact. The existing placement option independently
adjusts X/Y. Reordering pool/target arrays does not change the choices, and
enemy, timing, placement and route options use independent choice keys.

Count limits apply when generating, not to an untouched authoring source with
the option off. They bound enabled authored slots, including slots across several
encounters if the author binds them together. Revisiting a mission uses its same
placed slots again; this is not a campaign-wide lifetime supply cap. Collection
is not guaranteed, and shared rewards, caps and inactive-player counters remain
native behavior described in the pickup audit. These are opportunity counts,
not a difficulty calibration or guaranteed bomb inventory.

Legacy supply options retain generation metadata version 4. Generation with an
explicit kinds array and supply_choices enabled uses version 5. Options include supply_choices
and enemy_choices booleans; omitted enemy_choices is normalized to false for a
supply-only request. The version-1 draw algorithm remains unchanged, with separate
supply-pool count/order keys and separate per-target kind keys. Version 1–4
projects and their previous choices remain supported and unchanged.
The report adds supply_selections (pool/encounter/actor/kind) and supply_budgets
(pool/minimum/maximum/placed/slots). Pool definitions remain editable in the output;
compilation emits only the selected native content, with no new pack format.

**Supply pools** loads examples/campaign/supply-pools.json or edits the array with
validation and undo. Actor/encounter renames update references atomically; deleting
a referenced slot requires repairing its pool first. Stale drafts cannot overwrite
pool changes. Seeded variation displays every selected kind and count against
its limits. Changing settings invalidates the review and save action. Saving
creates a separate project/report and leaves the open authoring source unchanged.
Recipe 14 --supply bomb|laser|wireframe|none adds a typed slot. With --supply-pools,
laser/wireframe recipes add a single-kind pool; edit kinds for mixed choices.
Broader campaign balance/playability remains separate from these opportunity limits.


### Constructing a campaign route from mission layers

Use --campaign-layers LAYOUT.json with the variation CLI, or the editor's
Construct route layers field, to build a new forward graph from an authored
mission catalog. The layout is an array of nonempty arrays of mission IDs, such as:

~~~json
[["stage"],["left","right"],["finale"]]
~~~

The editor accepts the equivalent text stage / left,right / finale. Blank disables
construction. Include every source mission exactly once; opening and finale each
contain one mission. The catalog must already be a valid project with native-route,
usable exit names and compiled encounter content. Construction never invents
native exit producers or changes mission/actor/path/dialogue IDs, source records,
encounters, bosses or their objectives. It sets entry to the first layer's mission.

For each layer, the generator shuffles the available authored exit ports, assigns
at least one to every next-layer mission, then assigns remaining ports using
independent seeded choices. Named native exits take precedence: when a mission has
these, clear is only a fallback and cannot be the sole edge that makes a destination
reachable. Its fallback follows its first named exit. A clear-only mission contributes
one port. Insufficient ports are rejected. Every edge moves one layer forward and
all finale exits end the campaign, so the structural graph has no cycles or dead
ends and every route visits exactly one mission per layer. Authors still must
verify that the declared native outcomes can actually occur in their missions.

Construction uses generation metadata version 6 with campaign_layers in options;
enemy_choices and supply_choices default to false. It is mutually exclusive with
route_exits permutation, and combines with placement, timing, enemy and supply
choices. Earlier versions and their draw keys remain unchanged. Within-layer
ordering does not change the constructed graph. Reports include campaign_route
with layers, opening, finale, mission count, missions per route and connections.
The editor shows layers and changed exits, invalidates saved review when settings
change, and writes a separate project/report without altering the open catalog.

~~~text
python tools/campaign/variation.py CATALOG.json NEW-CAMPAIGN --id my-generated-campaign --seed 42 --campaign-layers LAYOUT.json
~~~

This constructs routing from authored content. It does not generate new geometry,
mechanics, encounter templates or boss phases, and does not certify difficulty.
Compile against the local companion and playtest each distinct branch before
publishing a generated campaign.

## Arena terrain and pack version 8

An EX sentry mission may include an optional terrain array of exactly 81 integer
elevations, from 0 through 512 world units. Declare arena-terrain in addition
to arena-sentry, native-route and ex-two-player, with players [2]. Values are
row-major: Z rows and X columns both run from -4096 to +4096 in steps of 1024.
The runtime uses the same triangular surface for rendering, movement and shots.
Native missions cannot declare terrain. Missing terrain means the legacy flat
arena; an explicitly all-zero array also compiles to the existing flat format.

The Routes window provides Edit terrain heights for sentry missions, with a
9-by-9 grid, a Hills preset, Zero heights and Use flat arena. Store heights
updates the route draft; Validate and apply commits it together with dependencies
and route edits as one undoable operation. Use flat arena removes the mission
field. Previously declared capabilities remain recorded. Bulk route JSON includes
the array and preserves existing terrain when the field is omitted. Mission
renames retain the terrain and imported native records.

A pack with any nonzero terrain uses SFECPK08. Its version-7 mission layout gains
a u32 terrain count immediately after mission kind and before start_symbol.
Count is 0 or 81; when 81, it is followed by 81 little-endian u32 elevations.
Only sentry missions can have a nonzero count. The trailing feature word sets
bit 2 for terrain, so supported values are 4, 5 and 7 (with the existing boss
and component meter bits). Version 8 requires at least one non-flat arena;
legacy flat and native-only packs keep their prior encoding. The existing
1 MiB pack limit and CRC32 cover the terrain bytes.

Mission entry and retry construct combat from that mission's grid. A campaign
checkpoint includes the grid in the bounded arena codec and is rejected if it
differs from the current mission, even when the outer route identity matches.
Handoffs to another arena initialize its own grid; native missions release arena
ownership. Terrain authoring does not add new enemy types or encounter placement
controls; the current arena remains the two-player sentry adapter.


## Arena interiors and pack version 9

EX sentry missions may declare an optional interior array with up to 32 solid
boxes. Declare arena-interior alongside arena-sentry, native-route and
ex-two-player; arena routes require players [2]. Each solid has exactly id,
minimum and maximum. IDs are unique integers 1..65535. Each bound is three
integer world coordinates (X, Y, Z), each in -8192..8192, with minimum strictly
less than maximum on every axis. Negative Y is up. Overlapping solids are legal.
Native missions cannot carry interiors.

The authoring validator and runtime reserve the four fixed player entry/respawn
positions with 24-unit half-extents and the sentry position with 120-unit
half-extents, relative to the mission terrain. Strict overlap rejects a layout;
contact alone is permitted. Terrain edits recheck these same volumes before
mutating the draft. This checks spawn safety, not general room traversability.

Routes → Edit interior solids provides seven numeric fields, stable-ID selection,
Add, Update selected, Delete selected, Training room and Clear. Store layout
updates the route draft; Validate and apply commits it with undo/redo. Cancel
leaves the mission layout unchanged. Bulk route editing preserves an existing
layout when omitted, exports it when present, and accepts an explicit empty array
to remove its runtime geometry. Renaming a mission retains its layout and terrain.

The compiler uses SFECPK09 only when at least one mission has a nonempty interior.
It retains the version-8 mission terrain count/grid, then writes a u32 solid
count followed by records in increasing ID order, before start_symbol. Each
record is 28 bytes: u32 ID, three i32 minimum coordinates, then three i32 maximum
coordinates, all little-endian. The reader rejects unordered/duplicate IDs,
invalid dimensions, out-of-range bounds and obstructed spawn/boss volumes.
Version 9 requires at least one interior and feature bit 3 (value 8). Bit 2
(value 4) must exactly match non-flat terrain presence. Existing meter bits stay
unchanged: permitted flags are 8/9/11 for flat layouts and 12/13/15 for terrain
layouts. The existing pack size and checksum limits still apply. Empty layouts
preserve earlier canonical pack versions and bytes.

Campaign entry loads both terrain and solids. Saves retain the version-4 arena
payload and must match the current mission's canonical layout, even if a caller
reuses a route identity. Reordering source solids is equivalent; changed bounds
are rejected. Mission transitions install the next layout, including an empty one.

Run tools/campaign/arena_example.py with the existing asset bundle, a new output
directory and --interior --id ex-interior-route to generate the original two-door
room after the native example stage. The room preset uses flat terrain; the
hills and room preset flags are mutually exclusive. Hand-authored valid
terrain/interior combinations remain supported.

Optional whole-route boss limits are available in the variation editor's **Boss
cost per route** field and CLI `--boss-route-budget N` together with
`--boss-choices`. Blank/omitted preserves existing output. Metadata version 8
records `boss_route_budget`; generation evaluates the final route graph and
reserves the cheapest remaining boss assignments across pools. Every arena needs
a priced pool; repeatable bosses and impossible caps are rejected. The review
includes the cap alongside route minimum/maximum. These are authored boss-cost
bounds, not measured difficulty or a price for native combat. See
[selection rules and evidence](ARENA-BOSS-AUTHORING.md#whole-route-boss-budgets).

### Player briefing pack contract

`mission.briefing` is distinct from the editor-only `brief` notes. It accepts
1-320 printable ASCII characters or newlines, must contain visible text, and
requires `native-route`. Missions without a briefing use an empty entry. The
compiler emits an opt-in SFECPK14 envelope: the complete existing version-1-13
pack, followed by one bounded briefing string per route mission and an outer
CRC32. Nested envelopes are rejected. The usual 1 MiB whole-pack cap remains.

The C++ loader validates both checksums, the existing gameplay pack, route/count
agreement, text bounds and characters, and at least one nonempty briefing.
Briefings live in `Pack::mission_briefings`, outside simulation route fields.
The outer checksum binds the route identity, so an opted-in pack has a distinct
checkpoint identity; authors must use a new revision when changing published
content. Existing packs and editor-only notes retain their previous bytes.

This commit establishes transport and validation only. The library briefing
screen and authoring controls still need integration; installed Android version
24 cannot load this new envelope yet. Do not distribute briefing packs to it.

All 166 campaign tests pass (`player-briefing-authoring-tests.log`) and C++ pack
checks pass (`player-briefing-pack-tests.log`), including truncated/corrupt data,
nested envelopes, missing routes, count mismatches and invalid text. The actual
Python-compiled relay decodes in C++ with six mission entries and an embedded
gameplay payload byte-identical to the verified original relay
(`player-briefing-cross-language/receipt.json`). This is not UI or gameplay
acceptance for the new format.

The desktop library now exposes a paginated, read-only **MISSION BRIEFINGS**
action for packs using this contract. See [viewer behavior and validation](ANDROID-CAMPAIGN-LIBRARY.md#player-briefings-in-the-library).
This supersedes the earlier format milestone's missing-screen status; Android
packages and automatic in-mission presentation have not yet been updated.

Player briefings can now be edited in **Routes > Mission > Player briefing**.
The separate author-notes field is unchanged. The form marks briefing edits as
pending, validates before changing the draft (including before a mission rename),
and supports Store, Revert, clear-to-remove, Validate and apply, save/reopen and
Undo. Applying a briefing adds the existing `native-route` dependency through the
route editor. Bulk route JSON includes the field; older bulk edits that omit it
preserve existing briefing text. Use the dedicated field to remove it explicitly.

All 167 campaign tests pass in `briefing-editor-tests.log`. Six hidden editor UI
cases pass in `briefing-editor-ui.log`, including invalid briefing rejection,
reverting pending edits, reopening stored text, removal and Undo. These tests
also retain the existing author-note and boss editor workflows.

The briefing-bearing relay also has gameplay acceptance on this desktop. The
native verifier clears five missions at tick 1886 with both pilots damaging all
three arena bosses; its complete input recording is byte-identical to the prior
unbriefed relay (`player-briefing-cross-language/input-parity.json`, SHA-256
`3dc4a7d3a82a4c71abcfcb2452c4a79e18b91368237aa5cb4e02347ed0d3a9ed`).
Software and GPU-window playback match all 19 checkpoints and final state
`2bef9b4d507eee51`, with no checkpoint or native-dispatch errors
(`player-briefing-cross-language/runtime/receipt.json`). The state hash differs
from the old pack because the new envelope deliberately binds a different route
identity. Arena geometry remains software inside either window backend. This
verifies the tested relay, not every possible briefing pack or Android runtime.

## Native flight gates (SFECPK15)

An EX native mission may contain `flight_gates` when `required_mechanics`
includes both `native-route` and `native-flight-gates`. The descriptor has
`format_version: 1`, `maximum_step` (1..32767), `gates` (1..64), and exactly one
origin form: `origin_record`, or `origin_program` plus `origin_command`.
Each gate has strictly increasing `distance` (1..2^24), `x`/`y` (-32768..32768)
and `half_width`/`half_height` (1..32768). An authored origin names an explicit
wait-distance command in a program belonging to that mission. Imported origins
must be unchanged imported wait records outside compiled patches/programs.
The origin wait must exceed maximum_step and remain within one ROM bank.

SFECPK15 is an outer envelope: 8-byte magic, u32 inner length, a complete v1..14
pack, u32 mission count, then one u32 presence flag per mission. Present entries
contain u32 origin CPU cursor, wait, maximum step and gate count, followed by
each gate's u32 distance and four signed i32 geometry fields. All integers are
little-endian. The final u32 CRC32 covers the preceding envelope. Mission count
must match the native route; at least one entry must be present. Nested v15
wrappers, arena gate definitions, oversized values and trailing data are rejected.
The entire pack remains bounded to 1 MiB. A v14 inner pack retains its briefings.

These records now drive the normal source-tick game session and participate in
whole-game saves. The editor and progress HUD are available. Rescue conjunction
and visual arch geometry remain separate work.
Existing installed v25 Android builds do not support this new pack version.

Flight gate plans can now be edited through Routes -> Edit flight gates for an
EX native mission. Choose an imported wait or an encounter's explicit wait,
set the step bound, then add/update gate rows. Store gates keeps a route draft;
Validate and apply commits it with undo. Bulk route JSON preserves omitted
existing gate plans; use Remove all gates in the dedicated editor to remove one.
Deleting a referenced origin program/command is rejected until the gate plan
is updated or removed. Compilation still verifies actual native bytes and patch
ownership against the user's local asset companion.

### Gate-completion routing (SFECPK16)

A gate plan may additionally specify `completion_exit`, for example `native-12`.
It must name an exit already declared on the same mission; `clear` and native
terminal/death codes 8, 9 and 10 are not accepted. At a successful mission
handoff, a completed gate sequence selects that exit's target. Pending, missed
or incomplete gates retain the normal native exit/fallback selection. This
rule chooses a route target; it does not emit a native exit command, advance the
mission early, change its tally/fade, or prevent the native map from taking a
separately authored exit. Authors requiring an exclusive objective branch must
not emit that same exit independently from their native timeline.

In Routes -> Edit flight gates, **When all gates clear** lists the mission's
explicit exits; **(Native route)** removes the rule. Deleting its referenced
exit is rejected when applying the document. The selection survives editor
reopening and ordinary mission/target renaming through the existing exit map.

The compiler emits SFECPK16 only if at least one plan has a completion rule.
It has the same layout as v15, with one additional u32 after each present
mission's gate array: 0 for native routing, otherwise the declared native exit
number (1..16 excluding 8, 9, 10). No extra word follows an absent mission.
The inner pack is still limited to v1..14, and the outer checksum remains the
route identity used by whole-game saves. Plans without rules retain v15 bytes.
This is a reusable gate-only rule, not the Corneria rescue-and-gates conjunction.


## Dockable mech layouts (SFECPK17)

An `arena-sentry` mission may contain a nonempty `mechs` array when the project
requires `dockable-mechs`. Existing arena requirements still apply: EX base,
`native-route`, `arena-sentry`, and exactly two players. Each body is persistent;
its Arwing pilot can dock, drive, eject and return without repairing the hull.
The authored layout supplies spawn geometry, not current occupancy or damage.

```json
"mechs": [
  {
    "id": 10,
    "health": 100,
    "position": [-48, -104, -1400],
    "half_extent": [32, 104, 32],
    "socket_offset": [0, -152, 0],
    "egress_offset": [0, -224, 0],
    "capture_half_extent": 16
  }
]
```

Positions and dimensions are integer world units, with negative Y up. IDs are
unique nonzero u32 values; health is 1–10000; there are at most 32 bodies per
mission. Half extents are 1–128 and horizontal X/Z extents must match. The body
must rest exactly on the authored terrain and stay inside the arena bounds.
Socket/egress offsets are central in X/Z; the socket is at or above the hull top,
and egress extends at least 24 units farther upward. Socket offsets are bounded
to ±256, egress offsets to ±512, and capture half extent to 1–64. Height ceiling,
world bounds, body/body and body/interior overlap, entry/respawn volumes and boss
layout clearance are validated in Python and C++. Other vehicle kinds are not
encoded by this feature; tank/submarine authoring will require their own handling.

Routes > Edit dockable mech bodies provides typed numeric fields, row add/update/
delete, a starting pair and removal. Store layout changes the route draft;
Validate and apply commits it with ordinary undo. Bulk route edits preserve an
omitted existing mech layout. Use the dedicated removal action to remove it.
Terrain/interior/boss changes are revalidated with the complete mission on apply.

SFECPK17 wraps a complete v1–16 pack: magic, u32 inner byte length, inner pack,
u32 mission count, then one u32 body count per mission. Bodies are sorted by ID.
Each record is u32 ID, u32 maximum health, four XYZ signed-i32 triplets in the
order position/half extent/socket offset/egress offset, and u32 capture half
extent. Integers are little-endian. The final u32 CRC32 covers the envelope and
becomes route identity. At least one body must exist; nested v17 envelopes,
non-arena bodies, duplicate/unsorted IDs, malformed geometry and trailing data
reject. The complete pack remains limited to 1 MiB. Projects without mechs keep
their previous canonical pack bytes, including briefing and flight-gate wrappers.

Campaign entry/retry constructs the same `ArenaCombat` mech controller as the
standalone host. Transform uses the shared nearby-socket selection; geometry
still decides whether approach or ejection is safe. Whole-game checkpoints retain
arena v10 data and bind the exact sorted authored layout and fixed entry spawns
in addition to terrain, interior, targeting and boss program. A changed body ID,
health limit or geometry is not accepted as the same saved mission.

Installed Android v25 does not yet read SFECPK17. Production mech art, smooth
body/core presentation, tank/submarine systems and Aquas/Zoness transfers remain
separate roadmap gates.


The editor's current Starting pair uses the Kestrel-aligned socket `[0,-112,0]`
and capture half extent `48`; hull `[32,104,32]` and egress `[0,-224,0]` remain
unchanged. Previously authored socket/capture values are preserved on load.
`arena_example.py --mechs` emits this layout at project revision 2. This is a
new authored layout, not a pack-format change or an implicit save migration.
