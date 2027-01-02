# Strategic interception mode

This is an original SF2-inspired mode for G04, separate from Original and the
existing linear/branching campaign routes. The first implementation is the
asset-free C++ simulation in `simulation/interception.hpp` and `.cpp`. An opt-in
desktop prototype is launched with `starfox_pc --interception LOCAL_ASSETS.BIN`.
Authored `.sfei` scenarios also launch from the desktop campaign library. No SF2
code, assets or exact tuning are imported.

## Desktop prototype controls

The shared map shows home, fleet, approaching threats and a target list. Either
player can choose with left/right and confirm with fire; P1 wins simultaneous
conflicting commands. Confirmed travel continues while threats move. Contact
switches to the existing split-screen arena and a clear/defeat returns
to the map. Home health and strategic time remain visible below the fight.

Keyboard P1 uses arrows, C fire, Z boost, X brake and V transform. P2 uses WASD,
Space fire, left Shift boost, left Ctrl brake and F transform. Enter also confirms
the map selection. Existing arena gamepad mappings and stable player slots are
reused. P/Start pauses both clocks; focus loss pauses the visible window. Escape
exits. The prototype is silent and defaults to software rendering. Arena combat
uses the shared interpolated presentation. Optional GPU geometry is described
below; touch controls and physical-controller acceptance remain unverified here.

Authored scenarios may opt into independent [lock-on](ARENA-LOCK-ON.md) using
`"lock_on": true` in their source or the editor's **lock_on: enabled** setting.
P1 holds B, P2 holds G, or each gamepad holds right shoulder while firing. The
setting belongs to the whole scenario and survives contacts, map transitions,
library checkpoints and Continue. Omission/false preserves legacy behavior.
The scripted demo driver uses held locks only when the authored rule enables it.

Enabled scenarios compile as `SFEINT03`, with two ship IDs after the magic and
the unchanged scenario payload. Combined checkpoint version/rules 3 uses the
same class prefix and implies enabled targeting; active encounters use arena
version 9. Encounter-bank definitions remain canonical without live targeting
state. Restore rejects a changed rule or an active arena whose mode disagrees
with its scenario. Disabled scenarios retain version-1/2 formats byte-for-byte.
Seeded variants preserve the rule. Boss cost estimates do not price its effect
on combat time or human difficulty.

The full desktop build, 25 baseline suites and 12 hidden editor checks pass.
`interception-lock/runtime/receipt.json` records two co-op clears at tick 600,
home health 70 and state `9266f93b58c3e852`; 30/60/120 FPS and fresh-process
continuation from tick 400 produce the same final save. The inspected midfight
capture shows independent part locks with both walkers. The library receipt in
`interception-lock/library` confirms New Game, automatic checkpoints, Continue,
changed-definition rejection without save modification, and Original/EX startup.
`changed-rules.json` also rejects a checkpoint after disabling targeting in the
scenario. `legacy/receipt.json` retains the historical mixed-class route save
byte-for-byte. These are silent desktop checks, not mobile/human acceptance.

The fixed demo scenario has three inbound threats and two encounter definitions:
the default sentry and the two-part shield boss. `--save NEW_FILE` writes the
combined checkpoint on exit; `--load FILE` validates it against the demo's exact
scenario and starts a live session paused. Existing output files are refused.
The campaign library provides a separate automatic checkpoint and Continue action
for each authored scenario ID/revision, described below.

Finite test options are `--hidden --ticks N --fps N --capture NEW_BMP`.
`--verify-demo` enables a hidden scripted-input run that intercepts threats 1 and
3 while threat 2 damages home; without an explicit tick limit it requires victory.
`--require-win` also makes an incomplete or lost finite run fail. This scripted
path verifies production combat and clocks, not physical input or human handling.
`tools/fork-interception-runtime.py` batches map capture, full clears at three
presentation rates and fresh-process checkpoint continuation.

Combat presentation observes each fixed tick and interpolates independent pilot
poses, shots, transformation and boss movement using the existing arena renderer.
Presentation history is never saved or fed back to simulation. Leaving an
encounter discards its history; encounter entry, pause, restore and terminal home
loss cannot blend stale poses into the new state. The strategic map itself still
uses fixed-tick positions. `--no-interpolation` selects current-tick combat poses.
Finite captures default to the current endpoint; `--capture-alpha 0..1000` samples
a chosen fraction for renderer checks and requires both a finite run and capture
path. `--stalls` injects 200 ms frames; `--pause-at-frame N --pause-frames N` adds
a bounded pause to finite checks. Normal interactive timing remains unchanged.

The full desktop build and targeted arena-view/session suites pass.
`interception-presentation/receipt.json` records 12 hidden/silent checks: three
distinct flight capture fractions; midpoint images identical at 30/60/120/240
FPS; disabled interpolation matching the current endpoint; nine paused frames
plus stalls preserving the exact image/save; two full boss clears at 30/120 FPS;
and fresh-process tick-400 continuation. Full-route saves remain byte-identical
to the earlier mixed-fleet reference (`5c3f9f6948ec2462`, home 70 at tick 600).
The midpoint image was inspected. Four malformed capture/pause option combinations
are rejected before asset loading. Reproduce the runtime batch with
`tools/fork-interception-presentation.py`, supplying the existing executable,
asset companion, demo scenario, historical final save and a fresh output folder.

`--gpu` requires GPU geometry for both arena views, using the existing `GpuScene`
renderer. `--auto-gpu` tries the same path and falls back to software if device
creation or scene rendering fails. These modes are mutually exclusive; neither
changes simulation or checkpoints. Each pilot has its own offscreen GPU scene,
read back into the existing palette framebuffer for HUD/map composition. This
is not a GPU presentation swapchain or a performance claim. Software remains the
default, including campaign-library launches. The editor's Use GPU for previews
when available option selects automatic fallback and defaults off. Driver and
fallback details are recorded in the preview log; required GPU failures report an
error rather than silently passing a GPU check. Lighting presets remain separate
work.

The full desktop build and all 11 hidden editor tests pass. The five-case
`interception-gpu/receipt.json` batch uses Direct3D 12: an interpolated flight
capture is byte-identical to software, both bosses clear with the historical
final save, and a fresh-process tick-400 GPU continuation produces that same
save (`5c3f9f6948ec2462`, home 70 at tick 600). The successful runs render 122,
684 and 1870 GPU views respectively. Forcing an unavailable driver exercises
automatic software fallback with exact image/save parity and required-mode
failure without a checkpoint. Device-creation fallback is exercised; a real
mid-render device-loss failure has not been injected. Reproduce this batch using
`tools/fork-interception-gpu.py` with the successful software presentation
receipt directory as `--reference`.

The [bounded renderer profile](INTERCEPTION-RENDER-PROFILE.md) finds the current
Direct3D 12/readback path slower than software on the local RTX 3070. Software
therefore remains the default; GPU previews remain opt-in. `--profile` records
render-loop and arena draw counters without changing simulation. Submission and
readback need separate profiling before lighting is added to this path.
The split counters now distinguish preparation/submission from completion/
readback host-call time. `--gpu-bounded`, paired with a GPU mode, enables the
existing model screen-bound raster optimization as an explicit experiment.
Short samples improve over the unbounded GPU path but still trail software;
the default renderer and editor preview settings are unchanged.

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
encounter checkpoint. This adapter hosts arena encounters; native-stage support
remains pending. The desktop runtime hosts both the built-in demo and authored
scenario encounters through this same session.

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
trailing payload and unsupported headers are covered. The desktop CLI now reads
and writes these files; the campaign library also uses them for automatic
checkpoints and Continue.

## Desktop validation

The complete desktop runtime builds with the new entry point. Local validation
`interception-desktop/receipt.json` records hidden, silent software-window runs.
The scripted demo uses the map's target-cycle/confirm input path, clears threat 1
at tick 70 (damage 110/130), clears the shield encounter at tick 556 (220/220),
and wins at tick 600 with home health 70 after the remaining threat's impact.
At 30/60/120 presentation FPS the final checkpoint bytes are identical, state
`4687d48ddf6e02bd`. A fresh process resumed from tick 400, with both shield parts
at 30 HP, reaches those exact final bytes. The map and split-screen fight captures
were inspected. `final-review.json` confirms the final label/layout changes retain
the validated state; `map-reviewed.bmp` is the final map capture.

`interception-original-ex/receipt.json` records 120-frame Original and EX software
startup checks on the rebuilt executable. These do not establish complete native
campaign routes, controller handling or mobile support. Build logs are
`interception-desktop-build.log`, `interception-desktop-input-build.log`,
`interception-desktop-final-build.log` and `interception-desktop-label-build.log`.

## Authored scenarios

`tools/campaign/interception_project.py --example NEW.json` writes an editable,
asset-free scenario. Compile it with the user's local companion bundle:

```powershell
python tools/campaign/interception_project.py scenario.json --bundle LOCAL/Starfox-Assets.BIN --output NEW.sfei
starfox_pc.exe --interception LOCAL/Starfox-Assets.BIN --scenario NEW.sfei
```

Format version 1 has `id`, `title`, `revision`, `home`, `fleet_start`,
`home_health`, `fleet_speed`, `contact_radius`, `threats` and `missions`.
Coordinates are integer XY in -4096..4096; speed is 1..64 units per fixed tick,
health/damage 1..1000, contact radius 1..128, launch ticks 0..1000000.
Optional `ship_classes` selects two lowercase Balanced/Interceptor/Sentinel
profile names (see [ship classes](ARENA-SHIP-CLASSES.md)); omitted means Balanced.
Each of 1..64 threats has a unique numeric `id`, a `mission` string reference,
`start`, `launch_tick`, `speed` and `damage`. Each of 1..64 encounters has a
unique string `id` and optional `terrain`, `interior`, `boss_program`, using
existing arena authoring definitions. Unknown fields, invalid geometry, broken
references and duplicate IDs fail compilation. Outputs must use fresh paths.

The `SFEINT01` envelope (or `SFEINT02` with non-default fleet classes) stores the
strategic definition and a checked SFECPK
encounter bank, bounded to 1 MiB. Threats and encounter IDs are sorted for stable
encoding. The bank's canonical storage route is not executed by strategy.
Only two-player EX arena encounters are accepted; native patches and dialogue
are rejected. Runtime verifies the companion manifest, image size and base CRC
before launch. No private assets are copied into the scenario pack.

The shared map fits authored bounds and shows five target rows per page, following
the selected target. Large maps label only the selected contact to avoid overlapping
numbers. `--save` and `--load` work with `--scenario`; restoring into different
gameplay definitions fails before gameplay. The CLI remains available alongside the desktop campaign library. Android
integration remains open.

Local `interception-authored/runtime/receipt.json` covers the compiled 472-byte
example: both co-op bosses clear, home survives at 70, 30/60/120 FPS saves match,
and a fresh-process tick-400 continuation matches. Its final state is
`dc5affe827fb4c33`; different numeric encounter IDs explain the difference from
the built-in demo checkpoint. `rejection-final/receipt.json` covers 21 malformed,
truncated, mismatched-base and unsupported-player cases. `final-review.json`
records built-in save parity, the 64-contact/extreme-coordinate case and refusal
to resume changed definitions. `wide-reviewed.bmp` is the inspected map layout.
At that milestone, 154 Python checks included three scenario-authoring tests
and the baseline registered 24 suites. `--verify-demo` and the runtime batch are fixtures for the
example's threat schedule and bosses, not a general scenario solver.

## Graphical scenario editor

Run `python tools/campaign/interception_editor.py [scenario.json]`, or choose
**New campaign > Interception scenario (2 players)** in the existing campaign
editor. It opens independently so the current native campaign is preserved.
Scenario settings including both fleet classes, a threat schedule, encounter
presets and a map preview are
available without assets. Apply all form edits commits their combined changes
atomically; invalid edits preserve the document and remain available to correct.
Renaming an encounter updates its threat references. Referenced encounters and
the final threat cannot be removed. Undo/redo retains up to 64 edits.

Default, Pulse, Patrol and Shield encounters are selectable. Imported custom
programs, terrain and interiors are retained. Terrain opens the existing 9x9
height grid; Interior edits bounded collision boxes and offers the training-room
preset; Boss phases and weak points edits phase attacks, patrol movement and
shield parts. These shared typed forms validate the complete scenario before
storing, commit one undoable change, and leave it untouched on Cancel or invalid
input. Saving stages UTF-8 JSON beside its target
before replacement, and Compile uses an existing local asset companion to write
a fresh `.sfei` path. Unapplied forms block save/compile and destructive list
operations; changing a selected row asks before discarding its unapplied values.
Reset forms discards only unapplied values after confirmation. Opening invalid
JSON leaves the current document intact.

Preview compiles the applied document to a fresh pack and launches a selected
source-built desktop executable with the existing asset companion. It is silent
and hidden by default: 200 fixed ticks (10 simulated seconds), without scripted
pilot input, provide a map/schedule smoke check. Uncheck Hidden preview for live
keyboard/gamepad play; Escape ends that session. The launcher captures process
output in `.preview.log`, a final image in `.preview.bmp` and a separate checkpoint
in `.preview.sfe` beside the chosen pack. Existing outputs are refused. Preview
does not change the source document or write the library's progression slot.
The editor remains responsive, reports exit failure and prevents duplicate live
previews. Closing the editor does not terminate an independently running game.

Nine hidden editor tests cover the existing forms plus preview environment
isolation, output protection, cancellation and unapplied/active-preview guards.
`interception-editor-preview/receipt.json` records an actual editor launch of the
mixed-class authored pack through tick 200, with identical compiler output and
unchanged source. The resulting map capture was inspected. This neutral-input
preview is a smoke check, not an automated scenario-playability verdict.

The Scenario tab's Pressure and boss estimates report is also available without
assets using `python tools/campaign/interception_project.py SOURCE.json --report
NEW_REPORT.json`. It lists each threat's no-interception arrival tick, scheduled
home damage, the minimum damage that must be prevented to finish with health,
and the no-input home-loss tick (or surviving end tick). Launches at ticks 0 and
1 both first move on tick 1; later launches move on their launch tick. Arrival
uses the maximum-axis distance and rounded-up travel duration. Potential arrivals
after home loss remain listed so the whole authored schedule can be reviewed.

Preset boss estimates reuse the existing pool values: Default 1, Pulse 3, Patrol
5 and Shield 6. Each scheduled threat counts separately even when it reuses an
encounter. Custom programs remain unpriced, making the total unknown while a
known-cost subtotal is shown. Unused encounters are listed. These are authored
estimates, excluding combat duration, retries, geometry and ship handling; they
do not prove a feasible interception order or calibrated player difficulty.
The read-only report requires applied forms and never changes source or packs.
Seven project tests and ten hidden editor tests pass, including diagonal travel,
launch boundaries, simultaneous impacts, future threats, repeated encounter costs
and unknown custom pricing. `fleet-classes/pressure-receipt.json` compares the
demo report with an actual neutral-input desktop run: home loss occurs at exactly
tick 1159 as predicted, with no boss clears.

## Seeded boss variants

The Scenario tab's Generate boss variant action writes a new editable scenario
and adjacent `.generation.json` report. The original document stays open and
unchanged. The same operation is available without assets:

```powershell
python tools/campaign/interception_variation.py source.json --output variant.json --id patrol-variant --seed 7 --max-cost 8 --patrol --shields
```

Default and Pulse are always eligible; Patrol and Shield are explicit options.
Every referenced encounter receives one selected program, shared by all threats
that reference it. The budget charges its estimated cost once per scheduled
threat, so two references to a Pulse encounter cost 6. The selector reserves the
minimum cost for every remaining threat before choosing. A budget below the
number of threats is rejected. Repeated attempts after defeat are not budgeted.
Unused encounters, threat schedules, terrain, interiors and ship classes remain
unchanged. Existing custom programs on referenced encounters are replaced by
the selected presets; this action is explicit in the dialog.

All enabled alternatives must fit each referenced encounter's geometry before
generation starts. Incompatible alternatives produce an error rather than being
silently removed from the pool. Choices use stable encounter-ID ordering and
seeded draws; reordering source lists does not change the resulting pack. The new
scenario requires a distinct ID and starts at revision 1 to isolate progression.
Its report records generator/version, seed/options, source/result digests,
per-encounter choices, weighted budget and the pressure report. Keep the source
and report together for reproducibility. Both output paths must be fresh.
This selects authored boss templates; it does not generate new geometry or prove
that an arbitrary strategic schedule is playable.

Validation: all 25 baseline suites and 11 hidden editor tests pass. Ten scenario
project tests include 32 deterministic seeds, weighted caps, list-order invariance,
source/unused-encounter preservation and incompatible-layout rejection. CLI output
and provenance match the generator. `interception-generated-bosses/receipt.json`
records all five combinations available under the demo's cost cap of 8: Default/
Pulse (5), Pulse/Default (7), Default/Default (3), Default/Shield (8) and Default/
Patrol (7). Each clears two bosses with both players contributing, wins at tick
600 and retains 70 home health. Pulse/Default also matches at 30/60/120 FPS and
after a fresh-process tick-200 checkpoint, final state `177c254f22bb1444`.
These are hidden, silent desktop checks using the demo schedule and scripted
inputs; they do not establish human or mobile acceptance.

Four asset-free document tests and seven hidden Tk workflow tests cover atomic
edits, reference updates, undo/redo, custom/layout preservation, staged save and
reopen, rejected edits and canceled selection changes, compiler parity and
existing-output protection. Additional hidden checks cover typed terrain range
errors, training-room store/cancel, patrol plus two weak points, undo and release
of dialog input capture. The existing three boss-editor workflows still pass,
as do all 158 Python tests. The source-only baseline registers 25 suites.

## Campaign library and automatic checkpoints

Put compiled `.sfei` scenarios beside `.sfcp` campaigns in the desktop campaign
library. They appear by title with **INTERCEPTION | 2 PLAYERS**, New Game and
Continue. The existing local `Starfox-Assets.BIN` is required; development builds
can use `STARFOX_ASSET_BUNDLE` to share the existing companion. No assets are
copied into packs or save directories.

Strategic progress uses
`campaigns/interception-ID/revision-N/interception-checkpoint.sfe`, separately
from native pack and built-in saves. Checkpoints use the existing atomic file
writer at encounter contact/results, every 100 simulation ticks (five seconds),
and after progress on exit. New Game replaces this slot only when progress is
saved. Continue restores the exact authored definitions and starts paused during
normal interactive use. A failed load does not overwrite the checkpoint. Native
campaign checkpoint behavior remains unchanged.

The library scanner bounds and validates scenarios, includes them in its pack
count limit, and rejects duplicate IDs/revisions. Its asset-free tests cover
metadata, player declarations, malformed packs, launch selection and distinct
native/strategic checkpoint detection. `tools/fork-interception-library.py`
exercises New Game, a new mid-fight autosave and Continue through the actual
hidden campaign menu, comparing final checkpoint bytes with the direct scenario
runtime fixture. Local `interception-library/receipt.json` records a successful
batch: New Game clears both bosses, a tick-400 checkpoint resumes byte-identically
to uninterrupted victory at tick 600, and changed definitions reject Continue
without changing the saved file. Original and EX also pass 120-frame hidden,
silent launches from the library. The menu capture was inspected. The full desktop
build is recorded in `interception-library-build.log`.

## Remaining integration

Authored scenarios can now opt into [named reserve wingmen](INTERCEPTION-WINGMEN.md).
Each player switches their own pair on the map, retaining the selected class and
name through encounters and checkpoints. The Crew editor tab and seeded variants
preserve those definitions. This does not add persistent crew damage or complete
the full strategic campaign.

`interception-checkpoints/receipt.json` now covers menu-level Continue at travel
tick 2, retreat tick 1304 after natural no-fire team defeat, co-op victory tick 72,
and home loss tick 500. Travel and retreat advance 20 ticks to byte-identical
core references; victory and loss retain their exact frozen checkpoints. The
asset-backed `starfox_interception_checkpoint_check` generates these fixtures
through ordinary simulation inputs, and `tools/fork-interception-checkpoints.py`
resumes each through the actual hidden, silent campaign menu. The probe build is
recorded in `interception-checkpoint-probe-build.log`. This closes the lifecycle
menu checkpoint gate without adding a physical-controller or mobile claim.

1. Calibrate scenario difficulty through measured combat and human playtests;
   isolated encounter previews and budget reports are already available.
2. Extend the shared-clock session to native-stage encounters; authored arena
   transitions, results and home loss are integrated.
3. Author and playtest interception choices, encounter duration, damage budgets,
   controller ownership and multiplayer recovery. Then cover desktop/mobile UI.

The broader roadmap item remains open until those authored campaign paths and
acceptance checks work together beyond this opt-in desktop mode.
