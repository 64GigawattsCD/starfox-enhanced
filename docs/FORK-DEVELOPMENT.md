# Working on this fork

Current product direction: [Enhanced SF1](ENHANCED-SF1-CAMPAIGN-DIRECTION.md) is
the main campaign, Vanilla SF1/Vanilla SF2/EX are separate menu choices, and
SF2 material feeds authored rail stages. Vanilla SF2 now has a [Windows host adapter](VANILLA-SF2-INTEGRATION.md); full campaign and mobile validation remain open. [Dockable vehicles](DOCKABLE-VEHICLES-DESIGN.md) replace
the production folding-walker target. Historical prototype evidence below does
not establish completion of these expanded requirements.

## Repository

- Fork: https://github.com/64GigawattsCD/starfox-enhanced
- Upstream: https://github.com/kandowontu2/starfox-enhanced
- Initial upstream baseline: `05f76d782ce37485504f6a3fd09ddcb84b721d44` (2026-12-29).
- Local source: `E:\dev\starfox-enhanced`.
- Installed comparison build: `E:\NativePorts\StarFoxSNES\game` (v0.0.9).
- Goals, existing mods, gaps and acceptance criteria: [FORK-ROADMAP.md](FORK-ROADMAP.md).
- Source pins, notices and private-asset boundaries: [FORK-DEPENDENCIES.md](FORK-DEPENDENCIES.md).
- Android phone/TV builds, installed artifacts and hardware receipts: [ANDROID-FORK-DEPLOYMENT.md](ANDROID-FORK-DEPLOYMENT.md).

`main` holds the fork's shared baseline. Use `codex/<feature>` branches for
implementation and push to `origin`. `upstream` is read-only for our workflow.
The local Git configuration defaults pushes to origin and pulls to fast-forward
only. Preserve upstream credits and third-party license notices; review each
mod's license before importing it.

## Fast check

The baseline includes experimental all-range movement and independent software
chase views, sentry combat, interior collision queries and strategic interception
(28 suites total, including speech-cache and touch-input checks). The asset-free checks use mathematical trig and
synthetic shape fixtures without audio or windows. The optional native view
check reads the existing user asset bundle and captures two independently
turning EX Arwings. It checks full-bank lower-edge framing and uses a diagnostic
palette. This is not desktop arena gameplay; see
[the integration plan](ALL-RANGE-DESIGN.md).

The 2026-12-30 movement-only full build and 17-suite baseline receipts remain
`all-range-build.log`, `all-range-baseline.log` and `all-range-game-build.log`
in the local validation directory. Split-view validation uses
`all-range-view-baseline-final.log`, `all-range-view-native-final.log` and
`all-range-view-runtime-final.log`; captures are in `all-range-views`.
Earlier view logs record the initial framing/stale-build failures; the final
receipts and 420-unit chase distance supersede them.

The built desktop executable exposes `--arena ASSETS.BIN` for the opt-in
two-player flight prototype. It uses separate software chase views, keyboard
or gamepad inputs, a shared world grid, pause and boost readouts. See
[controls and test options](ALL-RANGE-DESIGN.md#desktop-flight-prototype).
The hidden/silent `tools/fork-arena-runtime.py` batch passed 120-tick input
replays at 30/60/120 FPS (including stalls and nine paused frames), with matching
state `6262e0fbb89f48e4` and identical final captures. Neutral recording/replay
also matched; a rail-stage replay was rejected. Receipts live in
`all-range-desktop-final/receipt.json`. Hidden 120-frame Original and EX
software startup/capture checks also passed in `all-range-original-smoke`.
This proves the software flight window and normal startup, not
physical-controller operation, GPU geometry, arena combat or campaign support.

The separate `--arena ASSETS.BIN --boss` prototype now adds owned projectiles,
swept collisions, player health/reserves, respawn and an original two-phase
crystal sentry. The full desktop build and all 19 baseline suites passed.
`arena-combat-final/receipt.json` records both players clearing at tick 50 with
110/130 damage and 88/88 HP. At 30/60/120 FPS, including pause/stalls, final
120-tick state is `87dd632c84208cb4` and captures match. The no-fire clear check
fails as intended with full boss health; mid-fight state remains uncleared.
Death, respawn, defeat and snapshot continuation are covered in simulation tests.
`arena-combat-training/receipt.json` retains the flight-only checksum/capture.
All checks were hidden/silent. This is a playable software encounter, not yet a
campaign adapter, GPU scene or physical-controller/rejoining validation.

The desktop now uses a shared `ArenaInput` controller owner. Disconnecting one
pad no longer resets the other pilot's pause history, and held Start during
connection is not treated as a fresh press. The full build, 19 baseline suites
and registered `starfox_arena_input_tests` pass. That test uses SDL virtual
controllers to verify routing, dead zones, trigger/D-pad input, hotplug,
keyboard fallback, stable slots and pause edges, then clears the sentry through
the same sampling path (tick 50, damage 110/130). No window or audio is opened.
Receipts are `arena-input-test.log`, `arena-input-ctest.log` and
`arena-input-baseline.log`; `arena-input-desktop/receipt.json` confirms unchanged
desktop combat state/captures. Virtual-device coverage is not physical hardware
or rendered respawn/rejoining validation.

`ArenaInput` also retains fire presses until tick consumption, including a full
SDL press/release within one presentation poll. The desktop now consumes those
masks per tick instead of copying one sampled held mask through a catch-up batch.
The expanded controller test checks one resulting shot, sustained held fire,
trigger/keyboard events, paused-tap cancellation and per-player disconnect
cancellation. Receipts are `arena-fire-tap-test.log`, `arena-fire-tap-ctest.log`
and `arena-fire-tap/receipt.json`; these cover input consumption and the existing
desktop combat regression without adding campaign or hardware claims.

Rendered lifecycle checks now pass through ordinary controls and enemy/contact
damage, without forcing health or position. `arena-lifecycle/receipt.json`
records P1 down/respawn at ticks 207/267 and P2 at 235/295, each consuming one
reserve and returning at 100 HP. P1's 60 FPS and 120 FPS pause/stall runs match
events, final state `6ceb41e50a5283fe` and capture. P2 ends at
`d3270eb9857af641`. Captures show the downed pilot absent with RESPAWNING and
then restored, while its partner remains active. The shared retry path resets
the encounter and reproduces fresh-run state `b5541965a5a50967` and capture.
The full game build and hidden/silent lifecycle batch passed; logs are
`arena-lifecycle-build.log` and `arena-lifecycle-runtime.log`.
Live unrecorded sessions now offer R/Start after clear/defeat. The automated
retry covers the shared reset after clear, not manual button handling or a
rendered team-defeat retry. Physical hardware, GPU scenes and campaign/saves
remain open. These receipts supersede the earlier rendered-rejoining limitation.

The opt-in arena now accepts `--gpu`, using independent `GpuScene` instances
for the two cameras. Model transformation, clipping and rasterization run on
the GPU; completed views are read back for CPU HUD and split composition.
The full build and hidden/silent Direct3D 12 combat/lifecycle batches passed in
`arena-gpu/receipt.json` and `arena-gpu-lifecycle/receipt.json`. Combat still
clears at tick 50 with 110/130 damage; final state `87dd632c84208cb4` and capture
match software across 30/60/120 FPS and pause/stalls. All lifecycle event lists,
final states/frames, and six down/respawn captures match software exactly;
`arena-gpu-lifecycle/software-comparison.json` records the comparison. Retry
also matches a fresh attempt. This supersedes the earlier GPU-geometry gap,
but does not establish GPU-resident composition, lighting effects, physical
controller handling or campaign integration. The helpers accept `--gpu` and
require an explicit GPU-selection log; errors do not silently use software.
`arena-gpu-flight/receipt.json` additionally passes opposing-camera flight,
pause/stalls and recording/replay, retaining software state `6262e0fbb89f48e4`
and the identical final capture at all three tested presentation rates.

The arena now supports `--save NEW_FILE` and `--load FILE`, using the
[versioned arena checkpoint format](ARENA-SAVE-FORMAT.md). Full game build and
all 20 baseline suites pass (`arena-save-runtime-build.log`,
`arena-save-baseline.log`). `arena-save/receipt.json` records hidden/silent
uninterrupted versus resumed comparisons: a tick-30 mid-fight save reaches
`b5541965a5a50967`; P1's tick-220 and P2's tick-250 respawn-countdown saves
reach `6ceb41e50a5283fe` and `d3270eb9857af641`; flight reaches
`c0b34d1ee155097`. Resumed runs use 120 FPS, pause and stalls, and each final
capture exactly matches its uninterrupted run. Existing-file, wrong-mode,
past-end, loaded-recording, truncated, corrupt and wrong-manifest cases reject.
This establishes desktop arena persistence, not campaign-owned saves or a save
menu. Live loads begin paused and retain no controller assignment or pending
input. Existing Original/EX saves and replay formats are unchanged.

The campaign simulation now owns internal `arena_sentry` missions, including
pause, two-pilot controls, route clear/retry and nested arena checkpoints.
`starfox_campaign_arena_check ASSETS.BIN` uses the existing EX bundle without
opening a window or audio device. It verifies unchanged native map/video state
during arena play, paused combat, mid-fight checkpoint continuation, two arena
clears with fresh encounter state, terminal completion and restored progress.
It then returns to LEVEL1_1 and confirms native state advances again. Checkpoint
and session configuration reject unsupported player counts. The full game and
probe build pass, as do all 20 baseline suites; evidence is
`campaign-arena-final-build.log`, `campaign-arena-probe-build.log`,
`campaign-arena-final-runtime.log` and `campaign-arena-baseline.log`.
That initial simulation integration is now extended by the playable pack adapter
below; it did not itself establish rendered campaign support.

### Playable sentry campaign packs

Version-7 packs add explicit native/arena-sentry mission kinds. The compiler
requires EX, exactly two players, native-route and arena-sentry capabilities;
arena nodes own their actors and have one clear exit. Existing native-only pack
bytes remain unchanged. The reproducible tools/campaign/arena_example.py recipe
connects the existing authored native stage to the sentry encounter. Shared
ArenaScene presentation preserves the standalone prototype's geometry/HUD and
renders campaign split views with software geometry in either desktop backend.

The first desktop batch exposed a frozen host phase gate after arena entry.
The corrected simulation advances its 60 Hz host phases without touching native
RAM and consumes three phases per 20 Hz arena tick, including Original-speed
timing. The probe verifies 120 phases produce 40 ticks and unchanged native RAM.
Both players damage the sentry (110/130), clear at global tick 697, and complete
the two-node route at 698. Software/GPU window runs match all seven checkpoints,
final f798ac066691aef1, with zero checkpoint/path errors. Arena-inclusive traces
now cover arena state and campaign progress instead of only frozen native RAM.

Checkpoint resume restores the arena entrance at tick 647 and reproduces that
final state and completion image. The deliberately bounded prefix stops at
arena tick 23; its expected incomplete-replay failure is retained separately.
The full game builds and all 20 baseline suites pass. Standalone shared-scene
replay preserves its previous state/capture. Tests stayed hidden and silent.

Receipts under the C: validation root: arena-pack-baseline.log,
arena-pack-cadence-build.log, arena-pack-cadence-test.log,
arena-pack-example/{project.json,campaign.sfcp,mixed.inputs},
arena-pack-native.log, arena-shared-scene/receipt.json,
arena-pack-desktop-final/receipt.json and arena-pack-resume/receipt.json.
arena-pack-desktop is the superseded failing clock diagnostic. This fixed
sentry recipe does not establish walker mechanics, configurable arena content,
campaign GPU geometry/lighting or physical-controller acceptance.

The mission editor now creates and links sentry arena nodes with native-start
and additional-exit controls disabled appropriately. Applying the route adds
dependencies and two-player-only support atomically; undo restores the previous
player modes and records. Bulk route JSON preserves mission kinds instead of
dropping them. A hidden Tk check recreates the 832-byte tested arena recipe
exactly, exercises both dialogs, rejects an unreachable arena without edits,
and verifies preview player selection and undo/redo. Evidence is
arena-editor/{receipt.json,baseline-receipt.json,check.py,project.json,campaign.sfcp}
under the validation root. All 20 baseline suites pass (34 editor unit cases).
No gameplay code or pack bytes changed in this editor step, so the preceding
runtime receipts apply to the recreated pack without another replay batch.

### Independent walker transformation

Arena pilots now transition through flight, landing, walker and takeoff without
changing slot identity, health or owned combat state. Ground movement is separate
from flight; planted vertical aiming does not tilt the body or put the camera
under the floor. Native rail behavior remains unchanged. Standalone V/F and
gamepad north map to arena SNES A; short transform taps survive host polling.
The bounded checkpoint extension stores each vehicle mode and held-transform
edge. Ordinary flight states retain version-1 encoding; version-2 states add four
bytes. The format guide documents this compatibility contract.

All 20 baseline suites pass; the ground-camera follow-up and virtual-controller
tests pass. Full desktop build succeeds. The hidden/silent walker-runtime batch
clears the sentry at tick 80 with 120 damage per player and 88 HP each. Final
state 8d5ebd4fc84cf4be, save bytes and image bytes match at 30/60/120/240 FPS,
with pause/stalls, standalone GPU geometry and mid-fight checkpoint resume.
Both pilots also return to flight. The campaign route enters the arena after
the native stage and completes at global tick 768, cb3e45c6d34bf584; both desktop
backends match all eight checkpoints with zero checkpoint/path errors.
The previous flight-only sentry recording retains its exact state
87dd632c84208cb4 and capture. Mid-fight pixel comparison confirms the ground
and walkers remain present, with identical standalone/campaign/software/GPU
pixels; a misleading image preview prompted a temporary draw trace, now removed.

Receipts under the validation root: walker-baseline.log, walker-view-test.log,
walker-input-test.log, walker-runtime-build.log, walker-camera-build.log,
walker-runtime/receipt.json and walker-campaign/receipt.json. Additional
flight-compatibility and pixel evidence is in
walker-runtime/{legacy-receipt.json,pixel-receipt.json}. The first build
monitor reset stopped its parent build; the remaining compiler exited before
the logged incremental build resumed. No source edits overlapped compilation.
The original flat-floor walker model is diagnostic. Terrain/collision surfaces,
animated articulation, walker death/respawn validation and physical-controller
acceptance remain separate work; this does not close M3 or the SF2 campaign goal.

### Walker death and checkpointed respawn

The lifecycle helper now has --walker fixtures that land the exposed pilot
while the partner keeps flying. They use normal controls and sentry attacks,
without injecting health, position or damage. P1 goes down at tick 374 and
returns at 434; P2 goes down at 394 and returns at 454. Each consumes one reserve,
returns in flight with 100 HP, and leaves the partner active. Saves made five
ticks after each death retain the disabled walker and resume to identical events,
state and image at tick 600. P1 also matches at 120 FPS with pause/stalls.
Final states are 7dd654c10a52ce60 (P1) and 31b7340ceffb4495 (P2).

The codec regression now checks both natural walker deaths, no ghost actor or
movement during the 60-tick delay, partner survival and exact resumed state on
every tick. All 20 baseline suites pass. Receipts: walker-lifecycle/receipt.json,
walker-lifecycle-build.log and walker-lifecycle-baseline.log under the C:
validation root. Tests ran hidden and silent. Gameplay code was unchanged;
the existing full build was reused. GPU walker respawn, terrain, animation and
physical handling remain open.

### Articulated walker presentation

The shared arena scene now prepares a separate original walker mesh for each
pilot. Legs swing/lift while walking or reversing; idle feet stay still. The
gun rotates with vertical aim while the torso and feet remain level. P1 uses
blue accents and P2 green. Geometry comes from the saved pilot/tick snapshot,
with no wall-clock animation state or simulation writes. Both software and GPU
receive the same mesh, owned through completion of both chase-view draws.

Core view tests verify visible stride changes, idle stability, bounded sole
height, isolated gun articulation, distinct colors and no physics mutation.
All 20 baseline suites and the full desktop build pass. The --motion replay
batch matches state e0ddb011428baa2d, save bytes and image bytes at tick 122
across 30/60/120/240 FPS, pause/stalls, GPU geometry and checkpoint continuation.
The ending tick deliberately selects a non-neutral stride. Both pilots also
return to flight. Receipts: walker-animation/receipt.json,
walker-animation-baseline.log and walker-animation-runtime-build.log under the
validation root. walker-animation/combat-receipt.json additionally verifies the
aiming boss replay retains the prior 8d5ebd4fc84cf4be state and exact save bytes,
with matching new software/GPU images. Tests stayed hidden and silent. Flat terrain, transformation
morphing, pose interpolation and polished character art remain open.

From a normal PowerShell terminal, with Visual Studio 2022 C++ tools and CMake:

```powershell
Set-Location E:\dev\starfox-enhanced
.\tools\fork-dev.ps1 -Action Check
```

This compiles existing upstream timing/input/interpolation, bit representation
and palette tests using a small standalone CMake project. It downloads nothing
and needs no ROM, SDL, soundtrack or game assets. GitHub's `Fork baseline`
workflow runs it on main and codex branches and relevant pull requests.
It is a quick development check, not complete game or renderer validation.

MSVC uses standard C++20 bit_cast; GCC/Clang also exercise the builtin fallback.
The fork corrects the inherited test configuration that forced the unsupported
builtin on MSVC. No gameplay behavior was changed by that correction.

## Configure / build the desktop game

```powershell
.\tools\fork-dev.ps1 -Action Configure
.\tools\fork-dev.ps1 -Action Build
```

Incremental Build reuses the existing configured tree. Configure explicitly
after changing preset options. Pinned FetchContent sources are reused without
network updates; refresh dependencies deliberately when changing their pins.
The fork development preset disables only legacy D3D11 effects acceleration
(`STARFOX_ENABLE_LEGACY_GPU_EFFECTS=OFF`). Its FXC optimization pass exceeded
15 minutes on this machine; the legacy path uses its existing CPU fallback.
The SDL GPU renderer and its effects remain available. Ordinary CMake builds
keep the legacy acceleration enabled; enable it for D3D11 performance testing
and release builds. The C++ game still uses normal Release optimization.

Set `STARFOX_ASSET_BUNDLE` to an existing local `Starfox-Assets.BIN` to run a
development executable without duplicating private assets. The override is
read-only and retains the normal manifest/CRC checks. An invalid override is
an error, not permission to rebuild or modify that file. Hidden tests must also
set their isolated `STARFOX_TEST_DATA_DIRECTORY` and silent audio settings.

`tools/fork-smoke.py --exe <built-starfox_pc.exe> --assets <existing-bundle>
--output <validation-scratch>/smoke` runs finite hidden, silent Original/EX
launch checks and records logs, captures and a JSON receipt. Add `--renderer
GPU` for a separate GPU batch. A launch/capture pass does not prove stage clear.
`starfox_ex_coop_check <existing-bundle> LEVEL1_1 6000 60` observes native EX
co-op without a window; see [the audit](EX-COOP-AUDIT.md) for its limits.

The helper keeps this machine's build/validation outputs under
`%USERPROFILE%\Documents\ChatGPT\Media\build\validation\starfox-fork`.
It reuses the same output set, checks available space and never deletes work.
Monitor the existing 1 GiB scratch budget during larger builds; the preflight
check is not a hard quota. `-BuildDirectory` supports a different authorized
location. Default parallelism is two jobs; `-Jobs` can adjust it.

The `fork-windows` preset uses MSVC x64, enables desktop runtime/tests, disables
optional soundtrack downloading/packaging, and leaves VR/Leia integrations out
of the initial desktop build. Enhanced backdrop artwork remains external to
reduce executable duplication. Use `cmake --install <runtime-build> --config
Release --prefix <development-package>` when preparing a runnable package with
that companion artwork; don't install over the comparison game.

Source builds can use the checked-in BPS/symbol inputs. Do not use the inherited
`play-starfox.ps1` as the fork bootstrap: that launcher currently requires
assembled Original and EX submodule outputs and uses different defaults.
Game execution requires the user's own supported ROM/imported data; the fast
check does not. Do not copy private assets into the repository or CI.

Full runtime compilation, all game tests and physical-controller co-op require
separate validation. Passing the lightweight check does not establish those.

## Clone without packaged downloads

```powershell
$env:GIT_LFS_SKIP_SMUDGE = '1'
git clone --filter=blob:none https://github.com/64GigawattsCD/starfox-enhanced.git
Set-Location starfox-enhanced
git sparse-checkout set --no-cone '/*' '!/dist/'
git remote add upstream https://github.com/kandowontu2/starfox-enhanced.git
git config remote.pushDefault origin
git config pull.ff only
git config lfs.fetchexclude '*'
git config filter.lfs.smudge 'git-lfs smudge --skip -- %f'
git config filter.lfs.process 'git-lfs filter-process --skip'
Remove-Item Env:GIT_LFS_SKIP_SMUDGE
```

The existing checkout already uses these LFS exclusions and excludes `dist/`.
Source history is preserved; this is a partial clone that retrieves old source
blobs when needed. Do not run `git lfs pull` or recursive submodule initialization
as routine setup. Initialize a particular source dependency only when an actual
task requires rebuilding it. ROMs, generated BINs, saves, local settings and
environment files are ignored. Inherited tracked files remain upstream history;
ignore rules do not remove them from that history.

## Upstream updates

```powershell
git fetch upstream main
git switch -c codex/upstream-sync
git merge upstream/main
.\tools\fork-dev.ps1 -Action Check
git push -u origin HEAD
```

Resolve conflicts and run checks appropriate to upstream changes before merging
into fork main. Do not reset the fork to upstream or force-push shared history.
Upstream's packaged updater still targets upstream releases; do not use it to
update custom fork packages. Fork release identity/updater routing must be
handled before our first distributable release.

## Tracking

Use goal IDs G01–G10 from the roadmap in issues and PRs. Record candidate mod URL,
revision/license, integration status, acceptance criteria and test evidence.
Keep documented, installed and tested separate. Preserve Original behavior
while new rules live in explicitly selectable modes/campaigns.

### Windows compiler portability

Portable shader headers keep Metal source behind an Apple guard. The shared
loader signature still receives an empty Metal string on other platforms; DXIL
and SPIR-V payloads are unchanged. The generator emits this guard consistently
so MSVC never parses oversized Apple-only raw string literals.

Save-state commit uses a separately prepared simulation workspace. MSVC's
hash-map move constructor can allocate, whereas the simulation's move
assignment is checked at compile time to be non-throwing. Prepare that workspace
before committing audio, then exchange states with the two-argument
`swap_state` overload. The simpler overload allocates its own workspace and
can throw before either game changes. Both retain the live simulation address
and rebind sibling pointers.

The state test also accepts `--bundle PATH [ex]` to validate real states
without extracting additional ROM copies. Compilation and execution receipts
are tracked separately from these implementation notes.

### Reproducing the two-player slice

Build `starfox_ex_coop_check`, `starfox_runtime_input_tests`,
`starfox_state_tests` and `starfox_coop_replay_tests` in the existing runtime
build. The fast baseline also includes the asset-free replay-format test.

The native probe accepts:

`starfox_ex_coop_check ASSETS.BIN LEVEL1_1 6000 60 --record INPUTS --require-clear`

Replay that file with `--replay INPUTS --require-clear` at 30, 120 and 240 FPS.
For a native pause recording, add `--pause-check` and allow 9000 ticks; replay it
with `--pause-check --stalls` to check resume and delayed presentation batching.
Without `--require-clear`, the probe remains observational.

`tools/fork-coop-runtime.py --exe EXE --assets ASSETS.BIN --replay INPUTS --output SCRATCH`
runs the same recording through hidden, silent software and GPU desktop paths.
It checks stage completion, actual renderer selection, captures and matching
gameplay traces. Use `--renderer GPU --effects --reference PREVIOUS-STDERR` for
one effects-on comparison; it also keeps one bounded mid-boss capture.

All inputs and receipts stay under the existing C: validation root. The test-only
`STARFOX_TEST_COOP_REPLAY` hook requires a finite unpaced EX stage without
cheats; it cannot silently report a truncated recording as a stage clear.

### Campaign development tools

Start with tools/campaign/editor.py or the import/compile commands in
[the format reference](CAMPAIGN-PROJECT-FORMAT.md). Python 3.10+ and Tkinter are
sufficient; imported asset data stays local. The fast baseline now includes
campaign schema, importer, editor transaction and C++ pack-reader checks.

The desktop accepts --campaign PACK.sfcp on Windows and Linux. Other platforms
reject this option until campaign-specific storage is implemented. Pack launches
use campaign/revision-specific settings and skip legacy migration. The native-route capability executes validated EX mission graphs after each
native tally or supported special exit. Packs without it retain single-mission
preview behavior. Route position is included in manual save states. Routed packs also save a
mission-boundary checkpoint; --campaign PACK.sfcp --resume restores it. The native campaign selector offers New and Continue. New compiled packs retain their
allowed player counts; use --players 2 for a new co-op pack session or the editor
Players control. Resume keeps its saved mode and rejects a conflicting override.

tools/fork-coop-runtime.py --campaign-project PROJECT.json compiles the project
against the existing companion and runs the normal hidden/silent stage replay.
Use --reference with the previous desktop trace for a no-op pack. A modified
stage has a different trace; validate its own completion instead of requiring
identity with the original stage.

### Campaign library validation

Run the desktop executable with --campaign-menu, or --campaign-library FOLDER.
The selector includes Original and EX plus compiled .sfcp packs. F4 and A on
the setup menu Campaign row return through a confirmation dialog. See
[the format guide](CAMPAIGN-PROJECT-FORMAT.md#desktop-campaign-library) for
player modes, save isolation and checkpoint boundaries.

The asset-free baseline now includes campaign catalog/model checks: missing and
invalid folders, malformed packs, case-insensitive extensions, bounded scanning,
duplicate identities, revision isolation, player restrictions and Continue.
The runtime co-op harness accepts --library-selection to exercise the native UI;
it also checks title pixels in the captured menu so a missing title fails.

Local validation receipts in the existing scratch tree:

- campaign-library-desktop: library-selected two-player route, 28 exact reference
  checkpoints through tick 2735, state 12dcfd3b3a9067a2.
- campaign-library-checks: Original gameplay pixels unchanged; isolated built-in
  modes; malformed entry blocked; completed Continue keeps its checkpoint;
  keyboard/controller return and cancellation preserve the expected session.
- campaign-library-builtin: native EX stage/boss clear, 59 exact reference
  checkpoints through tick 5874, state 88a1b2b90e52ded5; native-results checkpoint
  reopened through Continue without changing the saved file.
- campaign-library-gpu: deliberately interrupted pack run saved tick 1516;
  library Continue matched all 13 remaining reference checkpoints to both clears.

All runtime checks used hidden windows and dummy audio. These are deterministic
recording and UI checks; they do not complete the human whole-route gate or
constitute an authored Enhanced Original campaign.

The native EX BOOT/controls/Game path was also checked through 6000 presentation
frames: the chosen two-human mode reaches gameplay and P2 becomes active after
the opening flight sequence, with P1 alive. Checking at frame 4800 was premature
while that sequence still owned control. The final selector capture contains
295 title pixels; both a readable title and rejection of a blank title were
verified. See campaign-library-checks/final-ui-receipt.json.

### Distinct stages and conditional native bosses

The route test now covers LEVEL1_1 followed by LEVEL2_1, each with a bounded
authored encounter and native boss/outro. campaign-distinct-probe clears at
2757 ticks with 1724 both-alive ticks and 1350 distinct-input ticks. The second
mission alone records 811 both-alive and 691 distinct-input ticks. Software/GPU
library launches match all 28 gameplay checkpoints (9deb815dd75dfe5e). This is
a two-stage validation fixture, not a finished authored campaign.

branch-byte was exercised with one compiled pack and two ordinary-input
recordings: native BOSS7 versus BOSSA in the second stage. The test pilot now
targets BOSSA's visible, damageable turrets/cups using native health/flags as
observations. It changes only steering/fire input; it never changes boss HP,
phase state, invulnerability or completion. The fallback clear includes a
native player-one death/respawn.

The probe accepts --trace-map to log changed map cursors and
--input-at TICK:PLAYER:MASK to OR a decimal button mask into one zero-based
source tick of an autonomous recording. Players are 1/2. Exact replay rejects
these overrides. The branch fixture uses 2082:1:512 (P1 Left) at the authored
decision; its recorded inputs subsequently replay without any override.

The branch-byte encounter test covers native continuations within a mission.
The next section adds explicit next-mission outcomes. Arbitrary boss objectives,
complete authoring coverage and a produced Enhanced Original campaign remain open.

Both same-pack recordings also passed the real desktop library launch on software
and Vulkan GPU with identical gameplay traces: BOSS7 at tick 2757, 28 checkpoints
(state 471c7cf8f9c4e4e3); BOSSA at tick 3120, 32 checkpoints
(state 3bb425d224c2cdb9). Each selector capture has 371 title pixels, and neither
run reports checkpoint or path dispatch errors. Receipts are
campaign-player-branch-desktop-taken/receipt.json and
campaign-player-branch-desktop-fallback/receipt.json in local scratch.
The 15-test baseline, hidden branch-editor edit/undo check and invalid timed-input
checks passed. All desktop runs were hidden with dummy audio.

### Authored next-mission outcomes

finish-branch emits native special-exit bytecode after the encounter objective.
The same ex-mission-outcome pack was exercised with two ordinary-input recordings:

- Default input selects native-11 and LEVEL2_1; clear at tick 2606, native state
  c60e256ea7280f41, 1741 both-alive ticks and 1443 distinct-input ticks.
- P1 Left at source tick 1058 selects native-12 and the city-return node
  (LEVEL1_1); clear at tick 2132, native state cfc91b0ad6612dd1, 1762 both-alive
  ticks and 1379 distinct-input ticks. Both visited missions defeat their bosses.

Both recordings passed exact native replay, including route save-state round-trip
and wrong-pack rejection. The probe now accepts completed routed special fades
without requiring a tally, while checking boss defeat and independent controls
for visited boss missions. Unrouted stage checks still require native results.
The 15-test baseline and hidden editor condition/edit/undo check passed.

An initial experiment with direct ordinary exits stalled in results because
the native outro had not run. That behavior is rejected by validation: this
command permits only 11–16. Existing imported-outro continuations remain the
ordinary-clear path. The failed observation is retained locally as
campaign-outcome-probe; successful fade recordings use campaign-outcome-fade
and campaign-outcome-alternate. Arbitrary boss objectives and produced full
campaigns remain separate open work.

Both mission-outcome recordings passed hidden/silent software and Vulkan GPU
library launches. The LEVEL2_1 route matches all 27 checkpoints through 2606
(state a61d83dc5342e563); city-return matches all 22 through 2132
(state bce72382bd8c2169). Both save the selected mission checkpoint at tick 1064
and a completed checkpoint at the ending. There are no checkpoint/path dispatch
errors; selector captures contain 308 title pixels. Local receipts:
campaign-outcome-desktop-{fade,alternate}/receipt.json.

### Authored two-phase boss and death objective

The path-boss adapter uses native P_ALWAYS/WhenDead, a non-yielding death callback
and a serialized encounter signal. Source semantics were checked in the pinned
EX PATHS.ASM/PATHMACS.ASM reference already listed in FORK-DEPENDENCIES.md.
No external source code was merged. Native removal alone does not signal defeat.

The 47-byte example program in PATH_MINICASTANETLR starts at 120 HP, selects
a relative slow laser, telegraphs shots with rotation, then changes from 15-tick
to 8-tick attack waits below 80 HP. The test uses BOSS_A_1 as a placeholder shape.
Native observations show slow recovery at tick 540, fast windup at 556, fast
recovery after firing at 564, and health zero/death signal at 590. The routed
co-op fixture completes at 596: 411 both-alive ticks, 202 independent-input ticks,
native state 74eb3be6767c50af. No HP or completion state is changed by the pilot.

Software/Vulkan GPU library launches match all six checkpoints through 596
(state 431ae7f27f378ca3). Both save completed checkpoints, capture gameplay and
report no checkpoint or path-dispatch errors. Selector captures have 316 title
pixels. Receipt: campaign-path-boss-desktop/receipt.json in existing local scratch.
All windows were hidden and audio silent. The 15-test baseline and hidden weapon
selector edit/undo checks pass.

The removal control despawns the actor alive; after 800 ticks its signal remains
zero and campaign_complete is false. Its required-clear check fails as expected.
The first prototype exposed missing weapon initialization (invalid native fire)
and a later diagnostic confirmed that HP 160 ignores ordinary collision damage.
The compiler now requires weapon initialization on every firing path and limits
typed health/phase values to native damageable 1–127. Those failed observations
are retained locally, not counted as passes. This is a single-actor boss behavior
prototype, not finished art, a custom boss meter or composite weak points.

A mid-boss save/restore at tick 550 preserves the native trigger heap and ongoing
phase state. Exact replay still signals death at 590 and clears at 596 with the
same native checksum. The probe option --observe-path-boss SHAPE is for this
single-mission authored fixture; it observes health/path changes and the native
signal, and tests restoration after damage at 80 HP or lower. It never supplies
a defeat signal. Receipt: campaign-path-boss-state.{csv,err}.

### Authored boss health meter

Metered projects compile as SFECPK05 with explicit route feature word 1; older
projects still compile as version 4, and the reader keeps versions 1–4. The
native path publishes a fresh WRAM sample; a pack-enabled simulation bridge
copies it to the existing Super FX HUD fields. Reserved sample/ownership bytes
are saved with native state. No bridge runs for Original, built-in EX or v1–4.

The metered two-phase boss clears at 596 with the same 411 both-alive and 202
independent-input ticks. Its input recording is byte-identical to the unmetered
recording. Native meter checks match actual actor HP on all 72 observations,
including zero HP and meter retirement. Mid-fight restoration at 550 and route
identity checks pass; native final state is f181f1bedb36b94. The 74-byte current
example adds the meter without changing encounter timing.

Software/GPU library runs match all six checkpoints (90b0725e9ddc9044), with
316 title pixels and no checkpoint/path errors. The retained GPU frame 1700
shows the ENEMY health bar alongside both player HUDs. The prior v4 fixture
matches its old native state 74eb3be6767c50af and all six desktop reference
checkpoints (431ae7f27f378ca3). A bounded 180-frame Original capture is pixel
identical to the prior build. Local receipts: campaign-boss-meter-desktop,
campaign-boss-meter-legacy-desktop and boss-meter-original-check.

The live-removal control retires the HUD meter but still has signal zero and
campaign_complete false at tick 800; required-clear fails as intended. The probe
now uses the authored death signal instead of mistaking meter disappearance for
defeat. Hidden editor maximum edit/undo and invalid-maximum rollback pass.
The native compiler cannot export directly to Super FX memory; an early draft
rejected that binding before compilation and was replaced by this explicit bridge.

### Direct encounter operand controls

The editor now exposes supported encounter operands previously available only
in the JSON dialog: actor shapes/strategies/paths, dialogue IDs and channels,
and boss-objective references. Project references use constrained selectors;
native symbols remain editable with project suggestions and compile-time asset
validation. Branch destinations are filtered to unique imported records in the
continuation bank, and special exits to declared, distinct outcomes.

The hidden Tk check exercised the real metered-boss and dialogue projects with
the existing readonly asset bundle. Damage/channel changes produce different
compiled packs; undo/redo restores exact previous bytes. Save/load preserves
the complete project, including opaque records. A missing native shape is
rejected during compilation. The 13 editor tests also cover transactional
rollback for missing references and invalid native-boss strategy changes.
Receipt: campaign-encounter-controls-receipt.json in local validation scratch.
This change adds authoring controls only; runtime bytecode and simulation are
unchanged. Structural command editing remains in the JSON dialog.

### Structured path and encounter command editing

Edit steps now provides typed add/update/delete/reorder/rename controls in a
separate draft. Path branch and encounter boss references follow local step
renames. Full-project validation happens before one document undo transaction;
broken graphs, invalid ordering and stale drafts cannot overwrite the project.
Program metadata and bulk editing remain available in the JSON dialogs.

The hidden Tk test edited the actual metered boss fixture: inserted a one-tick
telegraph wait, moved it in both directions, renamed a branch destination and
the boss actor, deleted/undid a step, rejected a dangling branch and cancelled
another draft. Compiled bytes survive exact undo/redo; actor/reference renaming
alone does not change native bytes. The resulting 714-byte pack was saved and
tested through the native co-op probe and desktop library.

The edited boss changes its timing (slow recovery at 541 and fast windup at 557)
and still clears at 596 with 411 both-alive ticks and 202 independent-input ticks.
Mid-boss restore at 550, all 72 meter samples and native death at 590 pass;
native final state is 2556db312719cba7. Software/GPU match all six checkpoints
(e60c917fc1cfb527), with no path/checkpoint errors and 316 selector title pixels.
All windows were hidden and audio silent. Receipts: campaign-step-editor-receipt.json,
campaign-step-editor-native.{csv,err} and campaign-step-editor-desktop/receipt.json.

The editor suite now has 18 tests and the complete 15-test baseline passes.
An initial baseline launcher timed out while the native check ran; its process
and children were confirmed terminal before a tracked batch completed. That
interrupted attempt is not counted as a passing test run.

### Typed program creation and metadata

New program creates paths and encounters through forms, and Program metadata
edits stable IDs, native target slots, boss settings, mission and continuation
bindings within the same draft. Changing a path slot retargets authored actor
references atomically. Capability additions, metadata and commands share one
undo transaction; stale encounter edits prevent a path retarget from overwriting
newer references. Pending step forms survive attempted selection changes and
are stored before moving steps; Revert form explicitly discards those changes.

The hidden authoring check started with the imported source records and no
authored path/encounter programs, then recreated both through the new forms.
Its 710-byte compiled pack is exactly equal to the previously tested metered-boss
reference. Two program-level undos restore the original document, and redos
restore the authored result. Invalid maximum health rejects the complete draft;
pending step edits remain visible when selecting another row. Receipt:
campaign-program-authoring-receipt.json. No new gameplay replay is needed for
byte-identical content; the previous native/software/GPU receipts remain its
runtime evidence. The editor suite contains 21 tests.

The first hidden-check assertion compared dependency list ordering rather than
dependency identity. Creation adds the two capabilities in creation order; the
corrected check compares their sets while still requiring exact compiled bytes.
This was a test expectation correction, not a gameplay change.

### Mission and exit editor

Routes now offers Mission editor alongside the existing JSON editor. Its draft
supports mission creation, reference-aware renaming, deletion, entry selection,
native start symbols and all 14 supported exit controls. Source records remain
attached during renames, while incoming links and authored encounter mission
bindings update together. Invalid graphs and stale drafts cannot modify the
document. Deleting a mission with encounter programs requires moving/removing
those programs first; incoming route links are never silently converted to ends.

The hidden check edited the existing three-mission outcome project: renamed
stage to launch and return-flight to asteroid-return, deleted and recreated the
city-return leaf, restored its exits, and exercised invalid entry/dangling-link
rollback. All 2554 first-mission and 422 second-mission records were preserved.
Undo restored the exact original compiled bytes. Receipt:
campaign-route-editor-receipt.json; resulting pack is 997 bytes.

Both existing two-player input recordings passed native replay against the
edited pack. The native-11 branch clears at 2606 with 1741 both-alive and 1443
independent-input ticks, state c60e256ea7280f41. The native-12 branch clears at
2132 with 1762 both-alive and 1379 independent-input ticks, state
cfc91b0ad6612dd1. These are unchanged from the prior outcome fixtures, including
boss defeat in both visited missions. Receipts: campaign-route-editor-{fade,alternate}.{csv,err}.
All tests ran hidden and silent; the 26 editor tests and complete 15-test baseline
pass. Runtime rendering code is unchanged, and no additional renderer replay
was needed for this route-authoring change.

### Reproducible combined authoring stage

tools/campaign/example.py builds recipe version 1 from the existing reviewed EX
companion, using the authored encounter/path fragments and an original radio
line. It writes a local editable project, compiled pack and provenance report.
The reviewed layout is explicitly pinned; other layouts and existing output
directories are rejected. No complete ROM, companion or soundtrack is copied.
The recipe retains 2888 imported records, including 1461 without editable fields,
and reports 153 conservative import warnings. It creates no imported-field edits.

Repeated construction produces identical project/pack bytes. The hidden editor
then changes the left interceptor X from -400 to -480, slow windup from 15 to 16,
and radio text to STAY IN PAIRS!. Source records remain identical, save/load
works, and undo/redo restores exact compiled bytes. Both packs are 786 bytes.
Receipts: authoring-stage/report.json and authoring-stage/editor-receipt.json.

Both generated and edited stages clear at native tick 647 with 462 both-alive
ticks, 250 independent-input ticks, native death at 641 and 75 correct meter
samples. Mid-fight restoration at 601 and wrong-pack rejection pass. Original
recipe state is b3ff992b457772e6; edited state is 2f07401ae11735d7. The edited pack
matches all seven software/GPU checkpoints through 647 (ef5756641572ba51), with
228 selector title pixels and no checkpoint/path errors. Receipts:
authoring-stage/{original,edited}-native.{csv,err} and
authoring-stage-desktop/receipt.json. The complete 15-test baseline passes.

Frame 1000 in authoring-stage-radio shows STAY IN PAIRS! with both HUDs;
frame 1900 in authoring-stage-visual-two-player shows the enemy meter and boss.
The earlier frame-1200 capture showed later native chatter, so it was not counted
as proof of the authored text. A first capture helper omitted --players 2 and
was rejected before gameplay. The final radio-only run intentionally stops at
1050 presentation frames and reports incomplete replay; it is visual evidence
only, not another passing stage test. Full-stage passes are the receipts above.
All windows were hidden and audio silent.

This closes the M2 single editable-level prototype item together with the pinned
SFView source audit. It does not establish SFView export support, complete G05,
multipart weak points, a finished campaign or human whole-route acceptance.

### Paired authored boss components

The version-6 adapter adds two zero-delay component spawns, slot-bound path
callbacks and a both-dead objective. Its shared HUD sums fresh native HP and
retains both maxima after one defeated actor is removed. Mode and maxima are
saved with the route; missing alive actors cannot complete the objective.
The typed editor supports slot metadata, matching path choices and paired
references, including reference-aware renames and invalid-draft rollback.

Recipe version 2 adds --boss paired. Its single variant stays byte-identical to
recipe 1. The paired fixture uses 80/120 HP actors in PATH_MINICASTANETLR and
PATH_MINICASTANET, each occupying 63 bytes. Its 1044-byte test pack clears at
tick 707: 522 both-alive ticks, 296 independent-input ticks, native component
deaths at 665 and 701, and 135 aggregate-meter checks with maximum 200.
State restoration at 678 occurs after the first defeated actor is removed;
the final native state remains fb91bccf8334f437. Wrong-pack rejection passes.
Receipts: components-paired-native.log and components-persist-native.log.

Removing the right component alive leaves its signal unset and the encounter
incomplete at 2500 ticks, even after the left component dies. This negative run
returns 1 under --require-clear as expected (components-removed-native.log).
The v5 single-boss replay retains its exact prior b3ff992b457772e6 checksum;
a v6 pack executing a single boss also clears at 647 with 75 meter checks.
The full source-only baseline passes 15/15, including expanded path/encounter,
editor and pack-format coverage. The hidden editor check passes slot controls,
reference rename/undo, invalid metadata rollback and exact compilation.

Desktop software and GPU runs agree at all eight checkpoints through 707,
final state 3a38a0d79204b782, with no checkpoint or path-dispatch errors.
The frame-2050 capture shows the shared enemy meter with both player HUDs.
Receipts: components-desktop/receipt.json and its renderer logs/captures.
The bounded 180-frame Original capture remains pixel-identical to the prior
reference (components-original-check/receipt.json). Tests were hidden and silent.

This implements one paired encounter, not a parented model, protected core,
arbitrary component graph, finished boss art or full campaign. The four reserved
MAPVAR words and exported path callers require per-content audit.

### Consecutive paired boss objectives

Recipe version 3 adds --boss paired-series, two consecutive pairs in the same
authored map prefix. Native observation now tracks each pair by actor handle
and generation, checks its aggregate health and counts completed groups.
--component-groups 2 makes both groups required under --require-clear; a mere
stage clear cannot satisfy the test if a group was skipped. The existing
single and paired recipes retain their prior project/pack behavior.

The 1306-byte serial fixture clears at 827 with 642 both-alive ticks and 387
independent-input ticks. Groups complete at 701 and 821; the second pair starts
immediately, while the previous death animation can still be active. All 255
meter checks pass with maximum 200. A 120-FPS replay with presentation stalls
matches the original 60-FPS native state 65570ee0cc5a18b4. Requiring three groups
against the same two-group recording returns 1 as expected. Receipts:
components-serial-{native,replay,wrong-count}.log. The encounter suite passes
20 tests, including rejection of a later wait referencing the prior group.

Software and GPU desktop runs match all nine checkpoints through 827, final
state 7cb475dcc70345d0, with no checkpoint or path-dispatch errors. Receipt:
components-serial-desktop/receipt.json. Both renderers clear the full series;
tests are hidden and silent. No runtime change was needed for this handoff.

### Seeded offline authoring variations

tools/campaign/variation.py introduces native-variation version 1. Generation
records its seed, independent option values and canonical source digest in the
editable project, and writes a before/after report. Placement varies authored
spawn X/Y; timing varies positive path waits; route-outcome permutation preserves
each mission's adjacency multiset and clear fallback. Imported source records,
objectives, health, actor order and asset bindings remain unchanged. This uses
the existing authoring adapters, without changing runtime RNG or Original.

Five asset-free tests cover the fixed version-1 choice vector, repeatability,
source preservation, option independence, list-order stability, bounds and graph
validity across 32 seeds, editor undo/save provenance, and invalid metadata/input
rejection. The baseline has expanded to 16 passing tests; the variation suite
also passes after its editor and fixed-vector checks were added. Existing-output
CLI rejection returns 1 as expected, without replacing generated files.

Seed 42 with radius 64 and wait variation 25% changes 23 fields of the serial
paired-boss example. Repeated generation reproduces the project, report and
1301-byte pack exactly. Its native two-player run clears at 821, with 636
both-alive ticks, 386 independent-input ticks, two completed pairs and 249
aggregate-meter checks; final state ae21acb47cf62382. Software/GPU agree at all
nine checkpoints, final state 6b4a53360c2c3950, with no checkpoint or path errors.
Receipts: variation-seed-42/{report.json,native.log,desktop/receipt.json} and
variation-baseline.log. All gameplay tests are hidden and silent.

Route permutation is structurally tested across seeds, not a claim that every
generated route/content combination is playable. This is an editable variation
pass, not full G06/G08 acceptance: enemy/pickup selection, difficulty budgets,
campaign construction and broader seed playtests still need implementation.

### Editor variation controls

Seeded variation now opens a typed draft with campaign ID, seed, placement radius,
wait percentage and route-outcome toggle. Review changes displays exact entity,
field, before and after values. Edited settings clear the review and disable save.
Saving creates a separate directory/project/report, leaving the current document,
its file path and unsaved edits intact. Stale source drafts and existing output
directories are rejected. CLI and editor share the same output writer.

The hidden Tk check exercises all controls against the serial paired-boss source,
reviews 23 edits, changes the seed to invalidate saving, restores/reviews seed42,
saves and reloads the result. Its compiled 1301 bytes exactly match the existing
native/software/GPU-validated seed42 pack, so another gameplay run was unnecessary.
The source remains byte-identical and clean. Receipt: variation-editor.log;
saved copy: variation-editor-copy/project.json. Seven variation tests now include
review-before-save, changed settings, stale-source rejection, source preservation
and no-overwrite behavior.

### Explicit seeded enemy choices

Optional enemy_pools binds ordinary actors to complete model/behavior variants,
with stable pool/variant/target identities. The new enemy-choices option selects
only among these authored combinations. Boss targets, signaled paths, duplicate
targets and malformed variants fail validation. Version-2 generation metadata
adds the independent option; older version-1 choices remain unchanged. Recipe4
option --enemy-pools supplies two example pools without changing default content.

The editor loads pool JSON with undo/redo, updates pool references on actor and
encounter renames/path retargeting, and exposes the enemy-choice toggle plus every
selected variant in the review. Ten variation tests cover complete variant
selection across 32 seeds, reordered variant stability, invalid pools, reference
renames/retargeting and prior generation behavior. All 16 baseline tests pass.
The original single recipe remains byte-identical to recipe1; the prior paired
fixture also compiles identically.

The seed42 combined fixture selects right/left native interceptor approaches and
light/standard patrols, producing four selections and 28 field edits. Its 1298-byte
pack clears with two players at 821: 636 both-alive ticks, 386 independent-input
ticks, two defeated pairs and 249 aggregate-meter checks. Native final state is
88df917708fa9e34; software/GPU agree at all nine checkpoints, final state
4259b913f2a44158, without checkpoint/path errors. Receipts:
enemy-pool-seed-42/{report.json,native.log,desktop/receipt.json}.

The hidden editor imports the pool file, exercises undo/redo, reviews four variant
rows plus 28 edit rows, and saves a byte-identical pack with unchanged source.
Receipt: enemy-pool-editor.log; baseline: enemy-pool-baseline.log. Tests are hidden
and silent. Coverage is the reviewed example combinations, not every native model,
strategy, difficulty level or random seed; pickup and difficulty work remains.

### Enemy pool cost budgets

Optional max_cost and per-variant cost constrain each pool's complete target set.
Validation rejects impossible budgets; deterministic selection reserves a minimum
cost completion before choosing each actor, filling every target within the cap.
Version-3 generation metadata identifies cost-limited selection. Version-1 and
version-2 saved source fixtures still reproduce their exact projects and reports.
Costs stay in authoring/report metadata and never reach native actor operands.

The 12-test variation suite includes 64 seeds with two-actor caps, tight caps
forcing cheap variants, array-reordering invariance and invalid/impossible costs.
All 16 baseline tests pass. The hidden editor rejects an impossible pool edit
without changing the document, shows 31 edits/four variants/two budget rows, and
saves a byte-identical copy of the tested pack. Receipts:
enemy-budget-editor.log and enemy-budget-baseline.log.

The budgeted example selects both light patrols (used 2 of cap 3) and both native
interceptors (used 2 of cap 2). Its 1297-byte seed42 pack clears at 821 with 636
both-alive ticks, 410 independent-input ticks, both paired objectives and 249
aggregate-meter checks. Native final state e976b1b00baeced3; software/GPU agree
at all nine checkpoints, final state 159e2d5f8a753b42, without path/checkpoint
errors. Receipts: enemy-budget-seed-42/{report.json,native.log,desktop/receipt.json}.
Tests ran hidden and silent. Costs are author estimates: actual difficulty,
boss pressure, pickups and campaign resource balance still require calibration.

### Pickup adapter boundary

The [pickup audit](PICKUP-ADAPTER-AUDIT.md) and tools/campaign/pickup_audit.py
establish the current companion's actual native map bindings. Bomb, wireframe
and laser/wing-repair candidates compile; standalone repair, small health and
extra-life candidates fail the existing table checks as expected. The local
source shows differing co-op collection/reward paths, so these candidates are
not yet exposed as interchangeable pickup variants. Collection/resource tests
are the next dependency. Receipts: pickup-binding-audit.json and
pickup-compile-check.json. This read-only audit changed no game behavior.

### Bomb collection regression

Recipe5 adds --bomb-pickup and the native probe adds --bomb-pickup-player 1|2.
Controller-driven collection requires an isolated collector, item transition,
both bomb counts increasing, and exact post-collection state restoration.
P1 passes at tick560 (4,4 to 5,5), then clears with both players at647;
120-FPS/stalled replay matches native state 694c33b7c3198620. Software/GPU agree
at seven checkpoints, final b2d761b40cb79798. P2 reaches the item while P1 stays
away but receives no reward; the same recorded inputs reproduce the failure.
The [pickup audit](PICKUP-ADAPTER-AUDIT.md) records the native consecutive-shape
search as the next repair candidate, reproduction commands, and remaining cap,
miss and dead-player cases. No runtime pickup behavior was changed. Receipts:
bomb-contact-player-{1,2}.log and bomb-desktop-player-1/receipt.json. Tests ran
hidden and silent. Pickup randomization remains gated on the P2 repair.

### Opt-in P2 bomb repair

The compiled native routine confirms the consecutive-shape lookup. The new
ex-bomb-collector mechanic emits a checked, fixed-size repair for the pinned EX
layout: accept the normal P2 shape, otherwise restart the search for the alternate.
Native distance/reward/cap/flash behavior remains in control. This changes all bomb
lookups in an opted-in pack only. Recipe 6 exposes --repair-bomb-collector separately
from --bomb-pickup; default and unrepaired packs remain byte-identical.

Both collectors now pass the isolated fixture and post-collection restoration.
P2 collects at 559 and clears the boss/stage at 648; native final state
c4f3578d1b2e38bb matches 120-FPS replay with stalls. Software/GPU match all seven
checkpoints, final 8014b1b75077d366. P1 collects at 560 and clears at 647.
All 16 baseline tests pass, including adapter rejection checks; a real-companion
overlap check also rejects conflicting edits. See the pickup audit for receipts
and the remaining capped/missed/absent-P2/alternate-ship coverage. Tests were
hidden and silent. This is not full pickup-randomizer acceptance.

### Bomb cap and miss coverage

The probe now separates collect, capped and miss outcomes and restores state
before the first pickup encounter. Capped outcomes require the native collection
flash plus independently clamped counts; misses require passage behind both
players with no resource change. Both-full and both mixed-inventory cases pass,
as does a deliberate miss; every case continues through a two-player boss clear.
Normal, both-full and miss recordings match 120-FPS/stalled replay. A normal
collection presented as a cap test fails as expected. No game or pack change was
needed. The pickup audit records commands, receipts and the resulting shared
resource policy. Alternate-ship and absent/dead-P2 coverage remain open.

### Alternate-ship and temporary-death pickups

The probe can select the native alternate-ship preference and requires the
expected P2 shape to appear. That case collects and clears, with an identical
120-FPS/stalled replay. A separate, explicit zero-HP fault invokes native P2
death handling: P1 collects during the observed death delay, P2 receives the
shared reward, then revives before the boss clear. The dead-at-collection gate
requires both zero HP and the native dead flag; setup failure cannot silently pass.
These are native-only scenarios, and replay requires their setup flags again.
See the pickup audit for receipts and the distinction from ordinary controller
tests. Exhausted/removed P2 and other pickup types remain open.

### Removed-player pickup coverage

The knockout fixture now supports a bounded schedule and verifies one life
consumed per native death. Four faults exhaust P2's four lives, with three native
revivals and then actual object removal. P1 collects after removal and clears
the boss alone; the 120-FPS/stalled replay matches b317c8c37450f999. The retired
P2 slot is later reused and correctly excluded from player observations using
its generation. A three-knockout case rejects the false removal claim after a
valid isolated collection; the prior temporary-death replay remains identical.

Native EX leaves P2's activation flag set, so the removed player's unused bomb
counter still increments. The pickup audit records that distinction from usable
supply, reproduction commands and receipts. Tests were hidden, silent and
explicitly fault-injected; runtime and pack bytes remain unchanged. The reviewed
bomb matrix now supports typed supply-option work. Other pickup policies and
whole-campaign resource balance remain open.

### Typed bomb supply authoring

spawn-pickup adds a stable supply command with bomb/none kinds and position/delay
fields. Bomb lowers to the verified native binding; none omits the spawn while
preserving travel delay. Both require the checked EX collector adapter. Typed
drafts and bulk encounter imports add that dependency atomically with undo;
Original rejects it. Seeded placement handles supply coordinates without changing
kind. Edit steps now opens on the selected command rather than the first step.

Recipe 7 --supply bomb reproduces the existing 948-byte repaired pack exactly.
Default and raw regression examples also remain byte-identical. The hidden editor
converts the raw spawn to typed, verifies exact pack bytes and undo/redo, saves
none, rejects an unsupported kind and preserves the source file. All 16 baseline
tests pass, including typed lowering, disabled delays, rollback and placement
checks. Receipts: typed-supply-receipt.json, typed-supply-editor-receipt.json and
typed-supply-baseline.log.

The disabled example compiles to 895 bytes and clears with two players at 647;
native final state 960d440f97726263. The probe's absent outcome rejects any live
native bomb during this fixture; it correctly rejects the enabled reference pack.
Receipts: typed-supply-none.log and typed-supply-unexpected-bomb.log. Typed supply
software/GPU runs also match all seven checkpoints, final f5ccea6e443e9ffe, with
no checkpoint or path-dispatch errors (typed-supply-none-desktop/receipt.json).
Tests were hidden and silent. The next milestone below adds seeded choices;
this is not full pickup randomization or campaign balance acceptance.

### Seeded supply choices and opportunity budgets

Supply pools bind stable typed slot IDs and constrain enabled bombs with inclusive
min_count/max_count limits. Selection uses seed-stable, order-independent draws
separate from enemy, placement, timing and route choices. Bounds count authored
opportunities, not collected inventory or a lifetime campaign cap. Revisited
missions can present those placements again. Version-4 metadata records the option;
saved version-1 through version-3 projects and reports still reproduce exactly.

Recipe 8 --supply bomb --supply-pools produces the example source. The editor can
import/edit pools, undo/redo them and review every selected slot and pool count
before saving a generated copy. Renaming actors/encounters updates references
atomically; invalid bounds, deleted targets and stale drafts reject without edits.
The 16-test variation suite covers 64 seeds, zero/all-slot limits, reordered targets
and independent options. All 16 baseline suites pass. The hidden UI check verifies
pool import, undo/redo, rollback, both selection outcomes, review invalidation,
exact compiled output and unchanged source. Receipts: supply-pools-baseline.log,
supply-pools-compatibility.log and supply-pools-editor-receipt.json.

Seed 42 enables the example bomb (941 bytes); seed 2 disables it (892 bytes).
With campaign IDs normalized, both compile byte-identically to their previously
tested typed references. Both generated packs clear with independent players:
bomb collects at 559 and clears at 648, native c4f3578d1b2e38bb; none clears at
647, native 960d440f97726263. Seed 42 software/GPU runs match all seven checkpoints,
final 8014b1b75077d366, with zero checkpoint/path errors. Receipts:
supply-pools-receipt.json, supply-seed-{42,2}/native.log and
supply-seed-42/desktop/receipt.json. Tests ran hidden and silent. Other pickup
policies, calibrated difficulty and broad campaign seed playability remain open.

### Native laser and wireframe collection repairs

Recipe 9 adds reproducible raw upgrade fixtures and opt-in ex-laser-collector /
ex-wireframe-collector capabilities. Both pickups reproduced the broken P2 lookup;
wireframe also failed to change P2's model when P1 collected. Pinned, checked
lookup repairs now pass isolated P1/P2 rewards, actual P2 wire model, pre/post
state restoration and subsequent boss clears. Original and existing bomb packs
remain unchanged. The enhanced probe distinguishes reward state from disappearance
and rejects the unrepaired wireframe model even when shield flags are set.

Both P2 recordings match 120-FPS/stalled replays and software/GPU at all seven
checkpoints. All 16 baseline suites pass. Tests ran hidden and silent. The
[pickup audit](PICKUP-ADAPTER-AUDIT.md) records exact sites, commands, receipts,
shared-default-laser source evidence and remaining projectile/shield/lifecycle
coverage. Transformed-P2 pickup lookup is an explicit remaining dependency for
mixed supply randomization; these adapters do not yet add typed supply kinds.

### Pickup identity across ship transformations

The ex-player-pickups adapter finds the actual active P2 object and verifies its
24-bit native player strategy instead of matching two ship models. It supersedes
the older lookup regions only when explicitly selected. Typed bomb supplies and
editor undo retain this choice. Existing packs and Original remain unchanged.
Recipe 10 adds real controller-driven wireframe-to-bomb/laser fixtures. Both now
collect twice and clear with independent players; older shape adapters fail the
second collection. The probe accounts for native transformed-ship flash suppression.

The emitted code passes 36 native CPU identity/register/stack cases, including
stale/reused slots and strategy bank mismatches. Sequence replays match at 120 FPS
with stalls and across hidden/silent software/GPU runs. Alternate-Arwing bomb
collection also passes. All 16 baseline suites and real pack conflict/compatibility
checks pass. See the [pickup audit](PICKUP-ADAPTER-AUDIT.md) for commands, receipts
and remaining upgrade progression, projectile, shield and lifecycle gates.

### Laser progression and shared firing verification

Recipe 11 adds a three-pickup progression fixture, optionally following wireframe.
The probe verifies double, beam and maximum-tier collection for P1 and transformed
P2. At each weapon tier, saved-state branches independently fire each player
through the native input path and verify owned projectile count/type/attack power,
without changing the main playthrough. The default weapon tier is shared; both
players fire one laser, two lasers and then two beam projectiles respectively.

Both stages clear and match 120-FPS/stalled replay. The transformed sequence
matches all nine software/GPU checkpoints. A one-pickup stage fails the progression
requirement despite clearing. All 16 baseline suites pass and existing example
pack bytes remain unchanged. Tests ran hidden and silent. See the
[pickup audit](PICKUP-ADAPTER-AUDIT.md) for receipts, reproduction and the remaining
wing-repair, nondefault-weapon, shield and lifecycle coverage.


### Wing repair and shared laser recovery

Recipe 12 and the explicit native probe wing-health fault now verify ITEM7's
repair precedence for either player. Native code removes the starting shared
beam tier, spawns repair, restores both P1 wings, then permits three later laser
collections. Both players' projectile checks pass at all tiers. P1 and P2 clear
the authored stage/boss; P2 matches 120-FPS stalled replay. The missing-final-pod
negative fails after repair and two upgrades despite clearing the boss.
All 16 baseline suites pass and prior example pack bytes remain unchanged.
See the [pickup audit](PICKUP-ADAPTER-AUDIT.md) for exact receipts and fault-test
scope. Shield exhaustion/restoration remains the next pickup dependency.


### Wireframe shield collision response and restoration

The opt-in native probe now checks each player's shield on an isolated saved-state
branch. Three controlled native contacts preserve health and increment only that
player's counter. Native expiry restores the normal ship independently; the same
AP-8 contact then damages it by eight HP. A native ITEM6 pickup restores both wire
ships/shields and resets both counters. No shield or health outcome is injected.

The existing P2 collection/boss replay retains its checksum at 60 FPS and at
120 FPS with stalls. All 16 baseline suites pass. Tests ran hidden and silent.
These are controlled native response checks, not natural collision detection or
new renderer coverage. See the [pickup audit](PICKUP-ADAPTER-AUDIT.md) for receipts
and remaining lifecycle, repeated-pickup and damage-source gates.


### Repeated and missed upgrade pickups

Recipe 13 adds a two-wireframe sequence. Either player can collect both supplies
while transformed and clear the boss; P2's recording matches at 120 FPS with
stalls. The probe now supports --pickup-outcome miss for laser and wireframe,
verifying controller-driven avoidance without native upgrade-state changes.
Both miss cases clear and match stalled replay. A single-pickup negative fails
the repeat requirement after boss completion. All 16 baseline suites and prior
pack compatibility checks pass. Tests stayed hidden and silent. See the
[pickup audit](PICKUP-ADAPTER-AUDIT.md) for receipts and the next P2 lifecycle gate.


### Upgrade lifecycle and typed supply policy

P1 laser/wireframe collection now passes during P2's native death delay and after
final removal. All four cases clear and match 120-FPS stalled replay. Wireframe
preserves the dead P2's shield/model state; laser retains native shared progression.
The probe verifies no premature revival or ghost player, plus exact save/restore.
Its generated pickup steering now accounts for the solo-control transition after
removal. All 16 baseline suites pass; tests were hidden and silent.

The [pickup audit](PICKUP-ADAPTER-AUDIT.md) records the accepted native supply policy.
The next implementation step is typed laser/wireframe compilation, automatic
identity-adapter dependency in both editors, and reproducible supply-pool choices.
Natural damage variation and nondefault-weapon tuning remain documented limits,
not a reason to repeat the completed pickup matrix.


### Typed upgrades and mixed supply generation

Laser/wireframe are now first-class typed supplies with automatic identity-adapter
dependencies and atomic undo in both authoring interfaces. Supply pools accept an
optional kinds array and choose kinds reproducibly within their existing enabled
slot bounds. Explicit kinds use generation metadata 5; legacy bomb-only pools
retain their exact version-4 outputs. Recipe 14 creates either upgrade type.

All 16 suites pass, and hidden editor checks verify both choices and undo/redo.
Real typed packs match native-spawn equivalents byte-for-byte; generated laser
and wireframe packs collect with P2 and clear the boss. Prior example/seeded packs
remain exact. See the [pickup audit](PICKUP-ADAPTER-AUDIT.md) for evidence and the
native resource semantics. Campaign difficulty calibration remains separate.


### Seeded campaign route construction

The generator now builds forward campaign graphs from authored mission layers,
rather than only permuting destinations in an existing graph. It covers every
mission, uses one opening/finale, rejects insufficient authored exits, and keeps
clear fallbacks from being the sole route to a branch. Metadata version 6 records
the layout and seed. The CLI and editor both expose construction; review/save
leaves the source catalog unchanged. Existing encounters and bosses are preserved.

A four-node catalog using the reviewed LEVEL1_1/LEVEL2_1 content produced two
three-mission routes. Seed 0 visits return-flight and clears at tick 3847,
checksum b4db746d67698c52; seed 1 visits city-return and clears at 3674,
checksum 287e89abfa2410c5. Each visited mission records live independent players
and a defeated native boss, including the shared finale. The alternative middle
nodes reuse existing authored content; this is not a claim of three new stages.
Hidden editor review/save and graph rejection tests pass. See the format guide
for construction limits and required branch playtests. Full content synthesis,
difficulty calibration and composite boss generation remain open.

Receipts under the validation root: campaign-construction-final/{return-flight,
city-return}/{project.json,report.json,campaign.sfcp,native.inputs,native.log},
editor-receipt.json, receipt.json and campaign-construction-baseline.log.
Initial campaign-construction runs both took city-return and exposed the
fallback-only coverage issue; only the final directory proves both middle routes.

The final city-return recording also matches at 120 FPS with presentation stalls
(city-return/stalls.log). All 16 baseline suites pass. Tests stayed hidden and
silent; no new desktop renderer claim is made by this construction checkpoint.


### Reproducible authored campaign recipe

campaign_example.py now creates the editable multi-mission catalog and seeded
pack from the existing companion, without relying on scratch projects. It pins
the reviewed EX base, merges shared imported records exactly once, rejects
conflicting/partial overlaps and preserves all 2976 imported records without
field edits. The recipe combines LEVEL1_1/LEVEL2_1 with the existing authored
two-phase path boss and explicit mission layers. Its report records template
hashes, source identity, import warnings and compiled-pack identity.

The custom-boss probe now resets its actor and combat observations on mission
handoff and requires per-visited-mission save/restore evidence. Seed 0 clears
three authored bosses at tick 1915 (959280d654f7a57c); seed 1 takes the other
middle node and clears at 1921 (b94630db62d75cf0). Each visited node has live
independent players, a defeated boss and a mid-fight state round-trip. Seed 0
matches at 120 FPS with stalls. Removing the stage-two boss spawn/objective still
ends the route, but correctly fails the per-mission boss requirement.
All 16 baseline suites pass, including lossless/conflicting import tests.

Receipts: campaign-recipe/{source.json,project.json,report.json,native.log,
native.inputs,stalls.log,missing-boss.log}, campaign-recipe-1 equivalents,
campaign-recipe-batch.log and campaign-recipe-probe-build.log under the C:
validation root. Two environments and one shared authored boss template are
reused across visits; full stage variety, difficulty calibration and composite
boss synthesis remain open. Tests run hidden and silent.

Seed 0 also passes production campaign-library launch and hidden/silent software
and GPU replay: all 20 checkpoints match, final runtime checksum
91b481ac35cff334 at tick 1915, with zero checkpoint/path-dispatch errors. Receipt:
campaign-recipe/desktop/receipt.json. This verifies the assembled campaign through
the production renderer paths; it is not a human visual-polish review.

### Deterministic terrain foundation

The arena terrain sampler and render mesh now share a bounded 9-by-9 triangular
height field. The integer segment bound detects ridges between movement
endpoints. This is a substrate checkpoint only: live arenas, saves, projectiles
and campaign/editor formats do not use it yet.

The full starfox_pc build and all 20 baseline suites pass. Additional view
checks verify noncoplanar triangle agreement, border clamping, conservative
segment bounds in both directions, valid normals and visible software rendering.
The terrain-foundation.bmp diagnostic capture was inspected. Receipts in the
validation root: terrain-foundation-build.log, terrain-foundation-baseline.log,
terrain-foundation-view-build.log, terrain-foundation-view-test.log and
terrain-foundation-runtime-build.log. Tests were windowless and silent.

### Terrain movement and checkpoint preview

The standalone --terrain-hills flight/walker preview now uses the shared height
field for initial placement, landing, grounded travel, takeoff, flight clearance
and chase-camera clearance. Version/rules 3 saves retain the grid (254-byte
flight checkpoints); flat arenas retain the existing formats and behavior.
Combat rejects non-flat grids until projectile, sentry and respawn integration
is implemented. Campaign/editor terrain authoring remains open.

The full game builds and all 20 baseline suites pass, including mixed-mode
terrain continuation, rejected underground states and ridge clearance. The
first runtime batch exposed whole-landscape painter ordering hiding walkers;
128 separately sorted triangle patches correct that failure. The view suite
now checks visible walker bodies from opposite headings. The renderer still
uses painter ordering, with its existing intersecting-geometry limits.

Hidden/silent terrain-movement-final/receipt.json verifies both independent
walkers at 30/60/120/240 FPS, pause/stalls, GPU geometry, mid-walk save/resume
and both pilots returning to flight. State ee6c62a4b66453dc and final image/save
bytes match across the walking cases; the corrected software capture was
inspected. terrain-movement-flat/receipt.json verifies unchanged flat-ground
boss state 8d5ebd4fc84cf4be, legacy save bytes and the prior articulated image.
The earlier terrain-movement directory is diagnostic evidence of the fixed
draw-order bug, not the final visual receipt. Build/test logs are
terrain-movement-runtime-build.log, terrain-movement-patch-runtime-build.log,
terrain-movement-baseline-final.log and terrain-movement-view-test.log.

### Terrain-aware two-player combat

The --boss --terrain-hills encounter now places the sentry and pilot spawn/respawn
points above their local ground. Retry retains the terrain. Integer shot sweeps
find the first triangle-plane contact, clip damage tests to that point, and
interpolate moving targets to the same contact fraction. Tests cover a ridge
with clear endpoints, reversed travel, ground shielding, damage before a hill,
border extension and 96 varied sweeps across noncoplanar cells. Both players
clear on terrain and naturally respawn in the core tests. Version-3 combat
checkpoints round-trip all fields in 3766 bytes.

The full game and all 20 baseline suites pass. Hidden/silent
terrain-combat/receipt.json verifies both walkers clearing at tick 84, damage
120/120 and HP 88/88. State dc39284186410f2c, final save bytes and images match
at 30/60/120/240 FPS, pause/stalls, GPU geometry, retry and mid-fight resume.
Takeoff also returns both slots to flight. Mid-fight and clear software captures
were inspected; the GPU comparison covers the final clear frame.

terrain-combat-lifecycle/receipt.json verifies natural P1 down/return at 375/435
and P2 at 395/455, each consuming one reserve with a live partner. Software
checkpoint resumes during either death delay reproduce subsequent events, final
state and image; P1 also matches under pause/stalls. Returning-ship captures
were inspected for both slots. Final states are 59d53b497b383eca (P1 case) and
ad386f68cabedfba (P2 case). GPU terrain respawn remains unverified.

terrain-combat-flat/receipt.json loads the older flat walker checkpoint and
reproduces its exact final save/image and state 8d5ebd4fc84cf4be. Build and source
receipts: terrain-combat-runtime-build.log, terrain-combat-baseline-final.log
and terrain-combat-sweep-build.log. Terrain campaign-pack/editor integration
and human handling remain open; this closes the previous non-flat-combat
restriction, not the full all-range/walker milestone.

### Authored campaign terrain and typed height editing

Version-8 packs now carry per-mission terrain with an explicit arena-terrain
capability. Native missions reject terrain; elevations are 81 bounded integers.
Flat packs retain their existing encoding, including an exact 832-byte match
against the prior native-to-arena example. Campaign entry/retry initializes the
mission grid, and restored arena terrain must match that mission.

Routes now offers a typed 9-by-9 height grid, Hills preset, Zero heights and
Use flat arena. Grid edits remain in the route draft until its atomic Apply.
Renaming, undo/redo and bulk JSON retain terrain and imported native records.
The hidden Tk test in terrain-pack-editor/receipt.json rejected invalid input
without mutation and recreated the 1166-byte example pack exactly. The
reproducible arena_example.py recipe accepts --terrain.

The full game/probe build and all 20 baseline suites pass. The headless campaign
probe verifies terrain checkpoint continuation, rejection of different terrain
under the same route identity, and a fresh grid on the next arena. The mixed
native-to-terrain-walker route enters the arena at tick 647, clears it at global
tick 731 with 120 damage from each pilot, and completes at tick 732.

terrain-pack-desktop/receipt.json records matching software/GPU desktop traces
(all eight checkpoints), final state a7a80ebaebf45643, and no checkpoint or path
dispatch errors. Campaign arena geometry still uses the shared software scene
under either window backend. The frame-2100 mid-fight capture was inspected.
terrain-pack-resume/receipt.json resumes the entry checkpoint at 647, matches
the uninterrupted trace through completion, and reproduces the exact final
image. The deliberate prefix run ends before clear and returns the expected
incomplete-stage status; its receipt/log are retained separately.

Other receipts: terrain-pack-baseline.log, terrain-pack-runtime-build.log,
terrain-pack-core-check.log, terrain-pack-route-check.log and
terrain-pack-legacy-encoding.log. Checks were hidden and silent. This adds
terrain authoring to the fixed sentry adapter; arbitrary arena encounters,
transformation polish and the full mechanics/campaign goals remain open.

Arena interpolation now keeps render-only adjacent snapshots for pilot poses,
walker articulation and continuing owned shots. Discontinuities snap; terrain
clearance is sampled at the interpolated position. The full desktop build and
all 20 baseline suites pass. arena-interpolation/receipt.json records distinct
previous/midpoint/current captures with identical saved state. Midpoint frames
match software/GPU and 30/60/120/240 FPS, pause/stalls and checkpoint resume.
Flat motion retains e0ddb011428baa2d and terrain motion ee6c62a4b66453dc; default
current-frame captures match their earlier receipts exactly. The authored
terrain campaign clears through both desktop window backends with eight
matching checkpoints and final a7a80ebaebf45643, in
arena-interpolation-campaign/receipt.json. Build/test logs use the
arena-interpolation prefix. This does not add transformation morphing,
uncapped presentation or human handling acceptance.

The bounded walker-gpu-lifecycle/receipt.json now verifies both natural walker
deaths and returns to flight through GPU geometry on raised terrain at 30 FPS.
P1 goes down/respawns at ticks 375/435, P2 at 395/455, with the partner active.
Final 600-tick state, save and image match the prior software terrain runs
exactly: 59d53b497b383eca and ad386f68cabedfba. Both down/respawn capture pairs
were inspected. This reuses the interpolation build and existing input streams;
no additional rebuild was needed. Physical-controller acceptance remains open.

Walker transformation now uses height-driven flight-shell folding/retraction and
chassis/leg deployment in the shared arena scene. The full game builds and all
20 baseline suites pass. walker-deployment/receipt.json covers eleven hidden,
silent cases: software/GPU landing, fractional landing (including pause/stalls),
takeoff, terrain landing, checkpoint continuation and unchanged full-walking/
full-flight endpoints. Landing tick12 is 98b3ba4c3acef604, takeoff tick94 is
f3811c62d17d75d3, and terrain landing is d66b5145aa22c8b2. Final old motion/takeoff
saves and images remain exact. Three representative transition captures were
inspected. Logs use walker-deployment prefixes. Vehicle-mode boundaries still
snap; human animation/handling and walker-interior acceptance remain open.

Transformation boundaries now interpolate when the adjacent states match the
actual simulation transition rules. Camera pitch and deployment blend across
entry/exit while unrecognized changes, death and respawn still snap. A visual
review also found that native ship frames overrode the base vertices used by
the original folding helper; folding now updates all frame vertices. Thus the
earlier deployment captures proved renderer agreement, not actual native-shell
retraction. walker-boundary-final/receipt.json supersedes their visual evidence.
Thirteen hidden/silent cases cover four boundary midpoints/current states, GPU
30/120-FPS checks with pause/stalls, touchdown checkpoint continuation and the
unchanged final flight state/image (65584bedb3eccb09). Corrected touchdown
geometry was inspected. The full desktop build passes and all 20 baseline
suites pass in walker-boundary-baseline-verified.log. An initial flat-triangle
render fixture was invisible; the final regression uses a visible solid mesh
with animation frames and proves rendered silhouette reduction.

The interior collision foundation adds bounded authored boxes and exact swept
point/body contacts, with distinct touching/penetration semantics and stable-ID
tie ordering. All 21 baseline suites pass, including thin walls, corners, two
walker-clearance lanes through a low doorway, flight-height rejection, projectile
occlusion and dense independent occupancy samples. Full desktop compilation
passes. Receipts are arena-interior-baseline.log and arena-interior-runtime-build.log.
This API is not connected to gameplay yet; see the ordered integration and
acceptance requirements in WALKER-INTERIOR-DESIGN.md. No runtime visual claim
is made, and no extra gameplay batch was run for unused query code.

The interior response helper now sweeps/slides a clearance body, records its
actual path and returns blocked axes. It handles up to three axis constraints
without drift or silent depenetration. A reproduced subpixel corner-cutting
case led to validating the entire approach to adjacent rounded contact points,
with a conservative precision_stop if none is clear. Both mirrored regressions,
180 maze paths, doorway lanes, ceilings and repeated wall pressure pass. The
full game builds and all 21 baseline suites pass; final receipts are
arena-slide-runtime-build-final.log and arena-slide-baseline-final.log.
This remains a simulation helper awaiting pilot-state and persistence wiring;
no additional runtime gameplay or visual acceptance is claimed.

Interior layouts now live in AllRangeState and constrain each active pilot's
movement through the swept/sliding response. Restoration validates body/terrain
clearance and transformation paths; blocked takeoff consumes its input edge
without entering the roof. Last-tick collision paths are transient. Flat and
raised-terrain two-pilot motion is deterministic across 30/60/120/240 FPS.
Version-4 flight checkpoints retain canonical solid IDs and bounds, while empty
layouts keep existing version-1/2/3 bytes. The shared file bound is now 8192 bytes.

All 21 suites pass in interior-pilots-baseline.log and the full desktop build
passes in interior-pilots-runtime-build.log. The hidden/silent
interior-pilots-regression/receipt.json confirms exact old save/image results
for flat walker e0ddb011428baa2d, terrain movement ee6c62a4b66453dc and terrain
combat dc39284186410f2c after checkpoint resume with stalls. A valid version-4
flight fixture is rejected by the desktop preview guard before opening an
unrendered interior. Interior combat is also explicitly rejected pending shot
and spawn integration. Rendering, campaign/editor wiring and the playable-room
gate remain open; see WALKER-INTERIOR-DESIGN.md.

Interior combat now clips both teams' shots against the earliest wall or terrain
contact, follows resolved sliding paths for pilot hits, and validates fixed
entry/respawn sites plus the sentry volume. Version-4 combat saves round-trip
through the shared 8192-byte reader, including the 4215-byte maximum layout.
Either pilot can die and return safely while its partner remains active.
All 21 suites pass in interior-combat-baseline-final.log, including sampled
corner-path collisions and matching two-player clears at 30/60/120/240 FPS.
The full desktop build passes in interior-combat-runtime-build.log.

The hidden/silent interior-combat-regression/receipt.json retains the three
previous save/image pairs exactly and checks that valid v4 flight and combat
loads reach the rendering guard. Nonempty interiors remain unavailable in
desktop previews until wall/camera rendering is integrated. Campaign checkpoints
reject unauthored interior geometry until mission layout support is added.
This supersedes the earlier combat rejection, not the playable-interior gate.
The native-backed campaign probe also passes in
interior-combat-campaign-probe.log: its injected valid standalone v4 save is
rejected specifically at the unauthored-interior mission guard, while normal
terrain continuation, two clears and native handoff remain valid.

Interior surfaces now derive six independently sorted faces from each collision
box, with stable IDs and axis colours. The shared arena scene uses those faces
and retracts each obstructed chase camera with an eight-unit clearance volume.
The entire arm is checked against solids and conservative terrain segments.
Empty layouts retain the old camera path. All 21 suites pass in
interior-surfaces-baseline.log; interior-surfaces-capture.log checks the final
front/back, oblique and overhead diagnostic in interior-surfaces-diagnostic-final.bmp.
Those views were inspected. Exact render/collision bounds, stable IDs, 128 doorway
yaws, ceiling stops, independent cameras and ridge clearance are covered.

The desktop preview guard remains because safe interpolation along actual pilot
paths and rendered gameplay/GPU readability have not been validated. Face sorting
still has the existing painter limitations; it does not establish general depth
correctness for every overlapping object. Campaign/editor support remains open.

Full desktop compilation passes in interior-surfaces-runtime-build.log. The
hidden/silent interior-surfaces-regression/receipt.json retains three existing
save/image pairs byte-for-byte and checks both v4 preview guards.

Interior presentation now receives the actual transient motion paths from
standalone flight/combat and campaign adapters. It validates each path, blends
along its segments and checks rounded/terrain-corrected positions against body
clearance. Missing or invalid paths snap that pilot without affecting its partner.
Combat preserves paths after state synchronization, resets them on restore and
retains them during pause. Checkpoint bytes are unchanged; retry keeps the layout.

All 21 suites pass in interior-paths-baseline-final.log. Real combat slides,
independent pilots, dense position/camera samples, invalid metadata, pause/restore,
transformation boundaries and sloped-ground walking are covered. An initial
view-test link dependency and an assertion that incorrectly rewound boost energy
were corrected; the final log supersedes those failures. Desktop preview remains
guarded pending actual room gameplay and software/GPU readability validation.

The full desktop build passes in interior-paths-runtime-build.log. Hidden/silent
interior-paths-regression/receipt.json preserves three old final save/image pairs
and software/GPU midpoint save/images exactly, with v4 preview guards intact.

The standalone --boss --interior-room preset now opens an original two-door
walker/sentry room. Nine collision/render solids preserve separate low entrances,
flight-height rejection, a tall chamber and validated spawn sites. The desktop
v4 preview guard is removed; campaign checkpoints still reject unauthored layouts.
See ALL-RANGE-DESIGN.md for controls and fresh/load commands.

The source build and all 21 suites pass (interior-room-camera-runtime-build.log,
interior-room-baseline-final.log). The input-only room route clears at tick 213
with damage 130/110 and HP 76/76; state 4e2d740a68d541aa at tick 240.
interior-room/receipt.json records identical four-cadence software results,
GPU results, doorway/fight midpoint samples and saved continuation. Doorway,
fight and clear captures were inspected. interior-room/retry-receipt.json
confirms a fresh retry preserves the layout and matches the initial encounter.

interior-room-lifecycle/receipt.json covers P1 death/respawn at 470/530 and P2
at 490/550, a live partner, exact saved continuation and pause/stall equivalence.
An inspected respawn capture exposed an excessively close own ship when the
camera retracted behind a wall. The scene now hides only that camera's own
shell/chassis below a 200-unit arm length; partner actors remain visible, and
empty-interior visibility is unchanged. Corrected respawn views were inspected.
The older lifecycle captures are superseded for that close-camera behavior.

The room helpers are tools/fork-interior-runtime.py and the --interior option
on tools/fork-arena-lifecycle.py. Invalid fresh-room combinations reject before
window creation (interior-room-options.json). Legacy save/image regressions
remain byte-identical in interior-room-legacy-final/receipt.json. Human handling,
authored campaign/editor round trips and general painter-depth limitations
remain open; this is a standalone prototype, not closure of the full M3 gate.

interior-room-final/receipt.json verifies the corrected build with short saved
resumes: both pilots' respawns and the room clear have byte-identical software/GPU
images and unchanged gameplay saves. This is the final renderer evidence.


Authored walker interiors now flow through mission projects, SFECPK09 packs,
Routes editor solid controls and campaign save validation. The native-stage →
two-player room route clears at tick 860 and completes at 861 (damage 130/110).
Hidden software/GPU-window runs match state e9110d8d95717633; checkpoint resume
and fight captures match. Campaign arenas still use software geometry inside
either window backend. The full desktop build, all 21 baseline suites and hidden
editor round-trip/undo checks pass. Existing flat/terrain pack bytes are unchanged.
See [walker integration evidence](WALKER-INTERIOR-DESIGN.md#authored-campaign-interiors)
for receipts and remaining human handling/full-campaign gates.


Stationary walker turning now animates each pilot's feet from presentation-only
snapshot history, including stopping and pausing. No gameplay/save fields change.
walker-turn-final/receipt.json records matching 30/60/120/240 FPS, GPU geometry,
checkpoint and independent-stop captures; walker-turn-legacy/receipt.json keeps
the existing room's exact final save/image. Full build and all 21 baseline suites
pass in walker-turn-runtime-final-build.log and walker-turn-baseline-final.log.
See [the turning contract](ALL-RANGE-DESIGN.md#stationary-walker-turning).


The [arena boss-program foundation](ARENA-BOSS-AUTHORING.md) now executes bounded
health phases with locked-aim windups, recovery vulnerability and shot fans.
An opt-in three-phase pulse sentry clears with both walkers (180/180 damage),
with exact software/GPU, four-rate, checkpoint and retry comparisons. Version-5
saves retain definitions and attack state; unprogrammed saves and the old room
remain byte-identical. Mission/pack/editor boss records are still pending.
This advances authored boss behavior, not full boss variety or the Corneria slice.


Dockable mechs now use the existing arena combat path as an opt-in layout,
with persistent chassis poses, separate core/hull damage, checked ejection,
normal core reserves/respawn, and arena save version 10. Source-only baseline
passes all 33 suites in `mech-combat-tests.log`; the new two-player test clears
the existing sentry and verifies resumed combat and independent chassis damage.
The desktop `--arena ASSETS.BIN --boss --mechs` entry uses the shared scene and
input path. See [dockable combat integration](DOCKABLE-VEHICLES-DESIGN.md#existing-arena-combat-and-desktop-integration)
for the contract and remaining production/campaign/mobile gates.

The final hidden desktop batch (`mech-combat-framed/receipt.json`) clears the
sentry at tick 58 with 120 damage per pilot, core HP 100/100, chassis HP 88/100,
and independent movement/ejection. Final state `216cc1b5b2262241` matches software,
GPU, pause/stall timing, saved continuation and retry. Inspected shoulder-camera
views preserve the boss sightline. The final bounded-query build resumes to
identical save/image bytes (`mech-combat-bounds/receipt.json`); Original/EX
120-frame hidden smoke checks pass. This does not close production campaign,
art, interpolation, tank/submarine or mobile acceptance.


## Authored campaign mech integration

Mission projects now accept bounded `mechs` layouts through the typed Routes
editor, with automatic `dockable-mechs` capability tracking, undo and preservation
in bulk edits. SFECPK17 wraps the existing campaign format; legacy packs retain
their bytes. Campaign arenas share desktop socket selection and the existing
combat/scene path. Whole-game saves bind chassis geometry, health limits and
entry spawns to the selected mission and reject incompatible layouts.

The `arena_example.py --mechs` recipe creates a selectable Dockable Mech Assault
prototype: an existing native rail fixture followed by the two-player sentry.
`campaign-mechs/route-check.log` records entry at tick 647, both pilots dealing
120 damage, clear at 704 and campaign completion at 705. A checkpoint at 677
continues identically for 28 checks; changed chassis definitions reject.
`campaign-mechs/runtime/receipt.json` records hidden, silent software/GPU-window
library selections with eight identical gameplay checkpoints and final state
`5b7ff9ef34e36ca7`. The fight capture was inspected: both mech HUDs, chassis and
sentry are visible. Campaign arena geometry remains software-rendered in either
window backend. All 33 baseline suites pass in `campaign-mechs-baseline-tests.log`;
the real hidden Tk edit/store/undo check is `campaign-mechs/editor-receipt.json`.
The full desktop/probe build is `campaign-mechs-runtime-build.log`.

This closes the prototype campaign/editor connection, not production SF2 rail
content. Chassis art/interpolation, tank/submarine drivers, Aquas/Zoness routes,
human handling and mobile integration remain open. Installed Android v25 accepts
packs only through SFECPK14; this pack has not been deployed to phone or TV.


## Smooth dockable mech presentation

The shared arena presentation now interpolates stable chassis poses, heading and
attached Arwing sockets together. Cameras follow those displayed poses. Docking,
ejection, changed occupancy/layout, scene changes and missed ticks discard the
affected history. Terrain contact is retained; conservative swept envelopes and
static-geometry checks prevent smoothing through other bodies or scenery. Close
or obstructed motions may still snap. Free flight regains normal interpolation
when it clears the chassis. Gameplay controllers, saves and source timing are
unchanged; production art and dynamic-body camera avoidance remain open.

`mech-presentation-tests.log` passes all 33 suites, including 500 sub-frame
samples of two moving mechs and mixed flight with no core/hull or hull/hull
overlap. `mech-presentation-final-tests.log` adds the removed-layout history
regression. The final desktop build is `mech-presentation-final-runtime-build.log`.
`mech-presentation-runtime/receipt.json` passes 12 hidden, silent runs, including
60/120/240 FPS, pause/stall, saved continuation, retry, software/GPU geometry and
explicit start/mid/end interpolation fractions. The midpoint images match across
60/240 FPS and GPU, while all fraction saves remain identical. Final state stays
`216cc1b5b2262241`; `legacy-comparison.json` proves the previous final save/image
bytes are unchanged. Moving and mixed-mode captures were inspected.
`mech-presentation-campaign/receipt.json` also selects the authored pack through
the library and completes the rail-to-mech route with all eight previous gameplay
checkpoints unchanged (tick 705, state `5b7ff9ef34e36ca7`). No phone/TV deployment
or human handling acceptance is claimed.


The original Kestrel dockable mech mesh replaces the block placeholder through
an editable JSON -> native header workflow and matching background Blender
preview. All 34 baseline suites and 12 hidden runtime cases pass; every gameplay
save matches the previous art. See [the chassis art evidence](DOCKABLE-VEHICLES-DESIGN.md#original-kestrel-chassis-art-pass).
This is a first art pass; articulation, socket visual alignment, campaign scene
production and mobile/human acceptance remain open.


The new Kestrel bay preset now seats the core at the cradle while retaining
legacy authored geometry. Revision-2 mech campaigns and the typed editor use it.
The full native-stage -> independently eject/fly/redock both pilots -> boss clear
route passes through GameSimulation and hidden software/GPU-window library
replays: tick 1035, state `b22add0fca7af73d`, 11 identical checkpoints. A mid-flight
whole-game checkpoint matches 358 continuation ticks. See [bay/redock evidence](DOCKABLE-VEHICLES-DESIGN.md#kestrel-bay-alignment-and-real-flight-redocking).


The tank source-controller foundation now provides tracked inertia/reverse/brake,
independent turret aim, footprint terrain support, swept docking/world collision
and versioned saved continuation. All 35 source-only suites pass in
`tank-controls-tests.log`. This is not yet a selectable tank mode: the shared
mixed-vehicle combat host, art, campaign schema, devices and authored tank content
remain open. See [the controller contract](DOCKABLE-VEHICLES-DESIGN.md#tank-source-controller-foundation).


The shared mech/tank controller now resolves both types in one persistent world,
including cross-type collision and pilot handoff. The tank-only compatibility
facade preserves all captured version-1 save bytes, and legacy mech movement
matches tick-for-tick. All 36 baseline suites pass in `ground-tests.log`.
Combat/save, presentation, controls and campaign integration remain next; see
[the mixed-world contract](DOCKABLE-VEHICLES-DESIGN.md#shared-mechtank-world-controller).
