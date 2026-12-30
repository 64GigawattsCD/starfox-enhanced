# Fork runtime validation

Date: 2026-12-30. Branch: codex/development. This records automated checks,
not a whole-campaign or physical-controller playtest.

## Build

MSVC 19.44 / Visual Studio 2022, x64 Release, with the fork development preset.
The complete desktop executable and EX probe, runtime-input and state test
executables build successfully. All 21 DXR shader variants compiled. Optional
MSU1 packaging and legacy D3D11 effect acceleration were disabled; the latter
retains its existing CPU fallback. SDL GPU rendering remains built.

Portability corrections: Apple-only Metal strings are guarded consistently in
the generator and 40 generated headers; bytecode and Metal bodies were checked
unchanged. Save-state commits use preallocated storage and compile-time checked
non-throwing assignments. The desktop translation unit prevents Windows min/max
macro collisions, and MSVC's Windows-subsystem target uses mainCRTStartup.

## Passed checks

- Original and EX software-renderer smoke: 180 hidden, unpaced frames each,
  dummy audio, separate scratch settings, no installed saves changed. Both
  exited 0 and produced gameplay captures inspected visually. Elapsed times
  were 1.58 and 1.66 seconds respectively.
- State archive/component/suspended CPU and PPU restore suite using the local
  EX asset bundle in memory: exit 0. Includes complete state exchange, destroying
  workspace/old state before continuation, rebound references, malformed-state
  rejection, and existing archive compatibility checks.
- Complete runtime-input suite: exit 0 after correcting the Unicode fixture.
  Includes virtual P1 removal while P2 holds input, P1 replacement with a new
  SDL device ID, P2 removal, and removal of all controllers.
- Portable shader source tests: 3 passed.
- Patch whitespace check: passed.

## Co-op stage verification

The input-only pilot completed native EX LEVEL1_1 and its boss at tick 5,874.
No invincibility, forced boss damage or stage-finish writes were used. The
strict check observed boss defeat and stage results, 5,337 ticks with both
players alive, 4,684 ticks with different inputs, and steering movement by
both players. End-of-stage life counts were P1=3 and P2=4. EX removes P2's
stage actor during the authored outro; this is separate from losing a life.

The exact 5,874-tick input recording was replayed at 30, 120 and 240 FPS against
the 60 FPS reference. All checkpoint rows and the final checksum matched:
`c37e9a825f7f5d02`. The three replays took 14.08, 13.73 and 12.83 seconds.
This proves the native simulation replay. The separate desktop checks below
include host audio/render integration, so their full serialized-state checksum
is compared within that runtime rather than against the headless probe.

Hidden/silent GPU smoke also passed for Original and EX (2.39 and 1.78 seconds).
Logs confirmed Vulkan on an NVIDIA GeForce RTX 3070, with GPU-resident native
geometry/raster paths. Captures were inspected and matched the software smoke
frames. This does not establish ray-tracing performance or whole-stage
renderer equivalence.

The virtual-controller suite initially stopped in an inherited Unicode-path
fixture: SDL returned UTF-8, while the test treated that filename as an ANSI
filesystem path on Windows. Inspection confirmed the other writer's sentinel
file was intact. The fixture now converts from UTF-8 explicitly. The corrected entire suite passes, including the new hotplug checks.

## Full desktop and pause/effects checks

- The real desktop runtime consumed the same recording in software and Vulkan.
  Both cleared at tick 5,874, exited 0, and produced inspected results captures.
  All 59 checkpoint hashes matched; final checksum `88a1b2b90e52ded5`.
  Wall times: software 63.95 seconds, Vulkan 112.06 seconds. These are finite
  unpaced test durations, not a general performance benchmark.
- A separate Vulkan run enabled the existing lighting, dynamic-lighting, bloom
  and edge-filter switches. It cleared with the same 59 hashes in 104.00 seconds.
  A bounded mid-boss capture showed both live health bars. Hardware ray-traced
  shadows were not part of this check.
- The native pause test froze complete object state for 100 paused ticks, including
  intervening presentation phases, and resumed to a clear at tick 6,340.
  Replaying those exact inputs at 240 FPS with delayed presentation batches
  produced an identical trace and final checksum `77627d120169df5c`.
- Replay-format tests reject wrong versions, maps/manifests, nonsequential ticks,
  invalid masks, truncated data and overflowing trailing tokens.

The desktop fixture initially omitted required settings fields and was rejected
before gameplay. The corrected fixture writes a complete valid configuration and
explicitly requests unlocked source timing. Existing short launch receipts above
remain valid launch/render checks; their incomplete initial settings file fell
back to defaults and must not be treated as proof of those requested preferences.

## Local evidence

One scratch set is kept at
C:/Users/Craig delancy/Documents/ChatGPT/Media/build/validation/starfox-fork.
Key files: smoke/receipt.json, smoke/{original,ex}/final.png, state.log,
controller.log, coop-record-60.csv, coop-stage.inputs, coop-replay-receipt.json,
and metal-guard-payloads.json. Private assets and
executables remain outside Git. Additional receipts: desktop-coop/receipt.json, desktop-coop-effects/receipt.json,
coop-pause-receipt.json and coop-pause-final-240.csv. Physical-controller
playtesting, whole-route completion and co-op in the other campaign packs remain
pending. No human playtest or completed G01 goal is claimed.

## M2 native placement slice (2026-12-30)

Implemented version-1 JSON validation, a conservative native-map importer,
minimal checked-patch compilation, an offline Tk placement editor and explicit
Windows/Linux desktop pack loading. Only Windows is runtime-tested here.
See CAMPAIGN-PROJECT-FORMAT.md for format limits and commands.

- Imported EX LEVEL1_1 plus MAP1_1B from the existing local companion in memory:
  2,888 discovered records. No-op compilation produced zero patches. Inline CPU
  bytes remain opaque; undiscovered CPU branches are explicitly reported.
- Edited native record record-030cab X from -1200 to -600. The compiled pack was
  104 bytes with one patch. Python compilation and the C++ pack reader agreed.
- Hidden/silent software desktop no-op pack replay cleared at tick 5874 and
  matched all 59 prior desktop checkpoints, final checksum 88a1b2b90e52ded5.
- Edited pack replay also cleared with two players at tick 5874, with 59
  checkpoints and final checksum fe1da80f2cfe0562. Its changed trace is expected;
  it is not claimed equivalent to the unchanged stage.
- Both runs exited 0 and produced captures. Receipts: campaign-noop/receipt.json
  and campaign-edited/receipt.json under the existing validation root.
- Logs confirm campaign-specific settings roots under campaigns/pack-ID/revision-1.
  Neither run migrated installed user data or wrote the asset companion.
- Source-only baseline: 8/8 targets passed, including 17 Python cases for project,
  native import and editor transactions, plus C++ malformed-pack/atomic-apply
  checks. Hidden Tk construction loaded all 2,888 records without a visible window.

This is placement editing and preview, not completed G05. Path/timeline,
trigger/objective, dialogue, route execution and boss-phase authoring remain
open. An unchanged imported project preserves unsupported data by leaving the
base image intact; the importer does not claim complete native CPU analysis.

Final platform-guard build succeeded. Ordinary hidden/silent Original and EX
software smoke launches also exited 0 with captures (1.31/1.16 seconds); receipt
campaign-compatibility/receipt.json. A targeted importer regression confirms an
inline continuation marker cannot wrap to the beginning of its LoROM bank.

### Native path parameter extension

The importer now accepts named PATH_ entries and resolves exported P_* constants.
EX FALCO_LV1 + FROG1_1 added 79 path records (2,967 total); no-op import still
compiled to zero patches. Inline CPU path execution remained an explicit opaque
boundary. Six asset-free path tests check shifted opcodes, read-only branch
operands, bounded cycles, overlapping targets, LoROM mapping and ambiguous symbols.
Total Python authoring checks: 23 passing cases.

Hidden Tk validation filtered all 79 path records, edited the FROG1_1 wait at
path-025db9-wait from 38 to 48 ticks, undid to zero patches, then redid to one.
The compiled edited pack cleared the full silent/hidden software co-op replay at
tick 5874, final checksum ad89c3688f569868. Receipt:
campaign-path-edited/receipt.json. No native runtime implementation changed in
this extension; full path creation and authored encounter state machines remain open.

### Authored native path programs

Added typed named-step assembly, bounded native slot placement, branch resolution,
positive-wait cycle validation and atomic program editing/undo. The authored
escort-patrol example compiled into a 138-byte pack with two changed runs.
The hidden/silent software co-op replay cleared at tick 5874, checksum
e890d0cb82fde09d, with 59 checkpoints and zero native path-dispatch errors.
Receipt: campaign-authored/receipt.json. The harness now rejects native path
recovery/dispatch warnings even if the stage later clears; prior placement/path
logs also contained zero such errors.

The two-phase boss example assembles to 29 bytes in PATH_MINICASTANETLR. Only
assembly and health/label encoding are tested. It is not a placed/playtested boss;
mission binding, weak points, readability and completion wiring remain open.
Binding that 29-byte program to the 10-byte PATH_DBALLBOSS slot was correctly
rejected; neighboring path data was not overwritten.

Authored-program validation finished with 10/10 fast targets (30 Python cases).
The hidden program dialog applied a typed edit and undid it successfully.

### Authored encounter prefix

The opening-patrol encounter compiles to a 306-byte pack with two patches. Its
four authored actors rejoin the existing native Corneria boss and results flow.
The adaptive EX probe clears at tick 1752: both players active/alive for 1285
ticks, 1004 independent-input ticks, movement P1 697/P2 1003, boss observed,
damaged and defeated. Headless checksum: d001e3e768343244.

Desktop software and GPU both clear at tick 1752, with all 18 checkpoints equal
and final checksum eb27415baba00f76. Both report zero path dispatch errors.
Receipts: campaign-encounter-desktop/receipt.json and
campaign-encounter-gpu/receipt.json beneath the existing validation build tree.
The GPU capture at presentation frame 1450 was inspected. Runs used hidden
windows and dummy audio. The source-only baseline passes 11/11 tests, including
34 Python cases. Hidden editor checks cover actor placement and undo/redo.

An initial native probe caught a map jump incorrectly encoded as a CPU address;
the compiler now emits the native bank-relative operand, covered by its fixture
test and both successful runtime replays. Failed-run evidence remains separate.

### Authored native boss objective

The native-boss-objective example explicitly spawns BOSS7 and gates continuation
on CHKBOSSDEAD. Its 372-byte pack passes the adaptive native probe and desktop
software replay at tick 1752. Both players are active and alive for 1285 ticks;
the probe observes boss damage and defeat, with 1004 independent-input ticks.
Headless checksum 473cb53540d3ce6b; desktop checksum 06edcd5ff1117020, 18
checkpoints, no dispatch errors. Desktop run took 26.39 seconds, hidden/silent.
Receipt: campaign-boss-objective-desktop/receipt.json in the validation tree.
This is a single-renderer check; the preceding encounter revision separately
passed matching software/GPU traces. Baseline passes 11/11 (38 Python cases).

### Authored radio dialogue

SFECPK02 preserves stable dialogue IDs alongside checked native text patches.
The radio-patrol example places an original radio line, actor waves and BOSS7
with a native defeat objective. Its 453-byte preview pack contains five patches.
The adaptive EX probe clears at tick 1380, with 913 both-active/both-alive ticks,
659 independent-input ticks, P1/P2 movement 488/631, and observed boss damage
and defeat. Native checksum: 9093b764a88904bf.

Desktop software and GPU replays, both using French language setting 3, clear
at tick 1380 with all 14 checkpoints equal and checksum d6f2cbd3c069426. Both
report zero path dispatch errors; runtimes were 14.62 and 18.53 seconds. Receipt:
campaign-dialogue-desktop/receipt.json under the existing validation tree.
Original-mode French smoke also exits 0 with a valid capture (1.14 seconds).
All runs are hidden and silent.

The source-only baseline passes 13/13 tests (46 Python cases plus C++ checks).
New coverage includes native text bounds and no-op inspection, all four radio
trigger variants, v1/v2 pack decoding and corruption rejection, copied-image
metadata, and authored-line localization isolation without suppressing untouched
translations. Hidden UI checks cover dialogue dialog/direct edits, undo/redo and
mission/tree identity isolation. Full desktop and probe builds both succeed.

The bounded visual batch captured frames 1000/1250/1500. Frame 1000 visibly
shows the authored WINGMATE, READY? line; later frames retain French translations
for untouched dialogue. Images are in campaign-dialogue-visual/frames. This
1550-frame capture-only run intentionally ends before the recorded clear and
therefore returns the replay guard error for an incomplete stage. It is visual
evidence only; the two successful complete runs above establish gameplay clear.

## Authored EX routes: two-player handoff (2026-12-30)

The v3 route fixture contains two mission IDs visiting the same authored
LEVEL1_1 radio/encounter/BOSS7 map. This checks repeated native initialization,
route bookkeeping and P2 continuity; it is not a claim that two distinct stages
or a branching campaign have been authored. The 553-byte pack contains five
checked patches and a two-mission graph. Private source/recordings remain in
the existing C: validation directory.

The first probe reached both endings but caught P2 missing from mission two.
EX retires P2 during the outro; the direct route handoff bypassed its normal
front-end preparation. The fix re-arms the native creation gate only for selected
two-human mode with remaining P2 lives. No health, boss-death or victory override
is used. The failed probe is retained as campaign-route-initial-failed.*.

The corrected native run completed both bosses at tick 2735, with 1830 ticks
where both ships were alive and 1367 independently controlled ticks. Per-mission
alive/independent counts were 913/659 and 917/708. Both native boss defeats and
results screens were observed. Final native checksum: 25f48d1397630f07. A save
after the first clear round-tripped exactly, resumed the second mission and
rejected a different pack identity. Receipt: campaign-route.csv / .err.

Hidden, silent desktop software and GPU runs with French UI both cleared at
tick 2735 and matched all 28 checkpoints, final checksum 12dcfd3b3a9067a2,
with zero native dispatch errors. Receipt: campaign-route-desktop/receipt.json.
The existing v2 dialogue pack still matched its prior software reference at
all 14 checkpoints, final d6f2cbd3c069426; receipt:
campaign-route-v2-regression/receipt.json. Native and desktop checksums are
separate baselines because their host/audio synchronization differs.

The source-only baseline passes 14/14 tests, including 51 Python cases. These
cover route encoding without dialogue, non-first entry selection, exact native
outcomes/default fallback, invalid/unreachable/non-terminating graphs, all-mission
symbol resolution, malformed v3 packs and editor transaction undo/redo. A hidden
Tk route-dialog apply/undo/redo check also passed. Physical two-person route
acceptance, distinct-stage branching, automatic checkpoint resume and a campaign
selector remain open.

The first completion screenshot exposed a hidden summary under the native
finished-screen composition. Rendering the summary through the plain host UI
fixed it. A final software replay still matched all 28 prior checkpoints and
visually showed CAMPAIGN COMPLETE, MISSIONS 2, SCORE 828. Receipt and inspected
capture: campaign-route-ui/receipt.json and software/final.png.

## Mission checkpoint resume (2026-12-30)

Routed campaigns now atomically save the existing full runtime state at mission
boundaries and completion. --campaign PACK.sfcp --resume restores it; the editor
exposes Resume checkpoint. Manual slots share the same transactional save/load
implementation. Ordinary launches and v1/v2 previews do not auto-checkpoint.

The two-mission route was deliberately interrupted at presentation frame 4800
(logic tick 1600) in both software and GPU. Each had saved mission 1 after its
first clear at tick 1516; each checkpoint was 756969 bytes. The cut runs returned
1 because the replay correctly rejected incomplete playback, with zero checkpoint
or dispatch errors. Their 16 observed checkpoints matched each other. Receipt:
campaign-checkpoint-cut/receipt.json.

Fresh software and GPU processes resumed their respective files at tick 1516,
then cleared the remaining boss and campaign at tick 2735. Both matched all 13
remaining checkpoints of the uninterrupted reference, final checksum
12dcfd3b3a9067a2, with zero checkpoint/dispatch errors. Receipt:
campaign-checkpoint-resume/receipt.json. The harness resumes recorded input at
the saved source tick and compares the corresponding reference suffix.

Missing and different-pack checkpoint launches exited 1 without overwriting
the valid earlier checkpoint; campaign-checkpoint-errors.json records both.
Invalid resume CLI combinations were also rejected before game initialization.
A withdrawn Tk check verified that the editor sends --resume with silent/hidden
isolation. The source-only baseline remains 14/14.

A completed checkpoint also reopened without replay input, retaining two clears
and score 828. Its settled capture matched the already inspected completion
image pixel-for-pixel (1168 white text pixels). Receipt/capture:
campaign-checkpoint-completed.json and campaign-checkpoint-completed.png.
The completion canvas is explicitly sized for direct summary launches.

## Declared player modes and production co-op launch (2026-12-30)

SFECPK04 now retains allowed player counts. The desktop --players option and
editor Players selector use the production EX initialization API. For declared
packs, the co-op replay hook verifies this mode and supplies inputs; it no longer
creates P2 itself. Legacy pack decoding and existing checkpoints remain supported.

The 561-byte v4 two-mission pack replayed through the native probe and both
desktop renderers. Native results retained 1830 both-alive ticks, 1367 independent
input ticks, both boss defeats and final checksum 25f48d1397630f07. Desktop
software/GPU both matched all 28 checkpoints of the prior uninterrupted reference,
final 12dcfd3b3a9067a2, with no dispatch/checkpoint errors. Logs explicitly show
campaign-players count=2 source=launch. Receipts: campaign-players-probe.csv/.err
and campaign-players-desktop/receipt.json.

CLI checks covered solo-only/co-op-only defaults, unsupported counts, malformed
and duplicate arguments, and old v3 checkpoint resume. Asking to resume a two-player
checkpoint with one player was rejected before state commit; choosing two worked.
The previous checkpoint remained byte-identical. Receipt: campaign-players-cli.json.
A hidden editor check exercised supported choices, explicit new-run mode and
resume-with-saved-mode behavior. Baseline: 14/14 tests, including 52 Python cases;
C++ checks retain v1/v2/v3 decoding and cover v4 masks, optional routes and truncation.

A hidden menu-preview run sent Down then Right to the Experience row. It stayed
on Star Fox EX without restarting or creating a checkpoint; the inspected capture
shows Star Fox EX selected. Receipt/capture: campaign-players-menu/receipt.json
and final.png. Full pack-library selection and New/Continue UI remain open.

Original compatibility: a no-op v4 Original pack with --players 1 and an ordinary
Original launch both passed a hidden 180-frame smoke run after 240 preroll ticks.
Their gameplay captures were pixel-identical and visually showed the opening
flight; neither created a campaign checkpoint. This is a launch/visual guard,
not a full Original-route acceptance pass. Receipt: campaign-players-original/receipt.json.
