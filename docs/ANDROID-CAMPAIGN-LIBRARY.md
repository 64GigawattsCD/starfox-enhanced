# Android campaign library

Android must expose the authored campaign and strategic prototypes through a
normal user-facing library. Desktop's library is the starting point; merely
enabling its platform guard is insufficient.

## Storage foundation

Android direct `--campaign` launches now use SDL's writable app preference root
as their campaign data root, rather than the APK executable directory. Campaign
IDs and revisions retain the existing `campaigns/pack-ID/revision-N` layout.
Settings, bindings, HUD/touch layouts, EX SRAM and the runtime lock follow the
selected directory through the existing runtime path functions. Ordinary
launches select the original preference root and retain their current files.

`mobile_data_directory` resolves existing filesystem links and compares path
components before accepting a directory. Relative paths, parents, sibling
prefixes and resolved paths outside the app root are rejected before changing
the active directory. No files are migrated or deleted by this selection.

The campaign-library baseline checks root selection with a trailing separator,
distinct campaign/revision directories, normalized parent components and invalid
paths. This is host storage-policy coverage, not Android runtime acceptance.
Installed build 23 predates this change.

Validation receipts under the local validation root are
`mobile-storage-build.log`, `mobile-storage-tests.log` and
`android/mobile-storage-objects-receipt.json`. NDK r27d compiled the runtime
settings adapter and full application source for both ARM64 and ARMv7. These
checks do not link a new APK or prove device save/load behavior.

## Remaining implementation

1. Pack import is implemented in the shared library (see below). Validate the
   Android document-picker path on device when normal library entry is enabled.
   Speech caches still need explicit matching sidecar import and validation.
2. Direct finger navigation is implemented in the shared library (see below).
   Physical Android ergonomics remain part of the device acceptance batch.
3. Owned touch/controller selection is implemented for strategic play (below).
4. Android library entry and preference preservation are implemented in source
   (below). Validate the packaged runtime before claiming device acceptance.
5. Batch silent device checks when the phone is available and the TV is idle:
   import, new game, checkpoint continuation, switching campaigns, returning to
   Original and preserved settings. Test a native stage plus boss and strategic
   combat with both pilots. Record device-specific physical-control limits.

Installed build 23 retains the old desktop-only library guard. The current source
enables Android library entry; a new packaged/device acceptance batch is pending.

## Shared touch navigation

A completed tap opens a campaign's details; a separate tap starts New Game or
Continue. The footer provides previous/next page and Back controls. Speech
volume decreases on the left half of its row and increases on the right.
Mouse selection retains single-click selection and double-click opening.

Only the first active finger owns a gesture. A release on a different target,
cancellation, window focus loss, hiding or resizing does not activate its row.
Controller changes that alter the captured page/entry also cancel the stale
target. Coordinates pass through SDL's letterbox conversion. Touch-emulated
mouse events and mouse-emulated finger events are ignored by the opposite path.

Host model checks pass in `campaign-touch-tests.log`. The full desktop build
passes in `campaign-touch-runtime-build.log`; the UI source also compiles with
NDK r27d for both ABIs (`android/campaign-touch-arm64.log` and
`android/campaign-touch-armv7.log`). `tools/fork-campaign-touch.py` produces
`campaign-touch-runtime/receipt.json`: three hidden, silent cases cover paging
and cancellation, detail opening without an accidental duplicate launch, and a
touch-only strategic launch. Its final checkpoint is byte-identical to the
established reference (`658e109728c2bf9a00c7d05cf5fee334d3c4eb80fba7e81dbfc07e16af985209`).
Page-two and launch-detail captures were inspected. This does not establish
physical Android touch usability, pack import or a normal Android library entry.

## Validated pack import

The shared library offers IMPORT by touch, I on the keyboard or the north
gamepad button. The asynchronous SDL document picker accepts `.sfcp` and `.sfei`
content by format, without relying on a filename extension or Android MIME type.
The selected stream is bounded to 1 MiB and decoded completely before installation.
Short successful reads continue until EOF; they are not treated as an error.

Installed filenames derive from validated campaign identity and revision. New
revisions coexist in separate progress directories. An identical reimport leaves
the existing file untouched. Different content with the same ID/revision is
rejected, as are occupied filenames, duplicate identities and overfull libraries.
Successful installation uses the existing flushed, closed atomic-file transaction.
Import does not write settings, checkpoints, assets or the selected source file.
Base-asset compatibility is still checked when launching the campaign.

`campaign-import-tests.log` covers native/strategic format selection, identity
conflicts, identical imports, new revisions and invalid/oversized data. The full
desktop build passes (`campaign-import-runtime-final-build.log`), and the shared
UI source compiles for both Android ABIs (`android/campaign-import-final-*.log`).
`tools/fork-campaign-import.py` records three passing hidden/silent cases in
`campaign-import-final/receipt.json`: actual SDL file reading and installation,
touch launch to the reference strategic checkpoint, identical reimport and
invalid import. Pack bytes, modification time and saved progress are preserved
across the latter two cases. Their status captures were inspected. The original
`campaign-import-runtime` failure exposed the corrected short-read handling.

These tests inject a local picker selection; they do not prove native Android
document-provider behavior. Android device acceptance and speech-sidecar
import remain incomplete. Installed build 23 is unchanged.

## Strategic input ownership

Strategic campaign details now include TOUCH PILOTS: NONE, P1, P2 or BOTH.
The default is NONE on every newly selected entry. Touch/accept cycles the
choices; keyboard/controller left and right cycle in either direction. New Game
and Continue forward the mask to the existing strategic host's reserved input
slots. A touch-owned P1 leaves the first gamepad available to P2. This choice is
per launch and is not part of campaign checkpoints or saved device preferences.
Native campaign and Original/EX detail rows are unchanged.

`campaign-ownership-tests.log` covers all masks, wrapping, default reset and
Continue's saved-player-mode behavior. The full desktop build passes in
`campaign-ownership-runtime-build.log`; the shared menu and strategic host also
compile for both Android ABIs (`android/campaign-ownership-*.log`). Four hidden,
silent cases pass in `campaign-ownership-final/receipt.json`: paging, Back,
New Game with P1 touch and Continue with P2 touch. Both strategic cases preserve
the reference checkpoint byte-for-byte. Continue here loads a completed sector;
it establishes ownership forwarding and preservation, not a new mid-fight test.
The menu captures were inspected. The earlier `campaign-ownership-runtime`
receipt used an invalid test end tick and is superseded by the final batch.

Physical touch/controller ergonomics and Android device acceptance remain
pending; installed Android build 23 predates these changes.

## Android library entry and existing data

Android now uses its writable app root for `campaigns/packs` and exposes the
library through the existing setup CAMPAIGN (A) action and confirmation flow.
Once packs are installed, normal startup offers the library as on desktop.
Original and EX remain available without importing a pack.

The two Android built-in entries retain the existing app-root settings, bindings,
layouts, SRAM and manual-save location. Their new library automatic checkpoints
use `builtin-original-checkpoint.sfe` and `builtin-ex-checkpoint.sfe` separately.
Authored native and strategic campaigns retain their ID/revision directories and
existing checkpoint filenames. Desktop storage behavior is unchanged.

New authored campaign directories receive missing `pregame.cfg`, input bindings,
HUD layout and touch layout from the device root, using atomic file transactions.
Existing campaign files are never replaced. No SRAM or gameplay checkpoints are
seeded. Returning to a built-in entry uses its existing root directly. This keeps
the TV's touch-off preference and other device settings while allowing campaigns
to retain their own later changes.

`mobile-preferences-verified-tests.log` records the full runtime-input suite with
real preference serialization/deserialization: exact bytes, touch off, 30 FPS,
layouts/bindings, existing campaign overrides, separate campaigns, no copied
gameplay state, root containment and no leftover transaction files. Earlier
`mobile-preferences-tests.log` and `mobile-preferences-final-tests.log` used
incomplete/text-mode fixtures and are superseded. The path/checkpoint policy
tests pass in `android-library-policy-final-tests.log`.

The final full desktop build passes (`android-library-final-build.log`). NDK r27d
also compiles the full application source and shared library UI with the Android
branch enabled for ARM64 and ARMv7 (`android/android-library-arm64.log` and
`android/android-library-armv7.log`). These are compile checks, not a new APK or
device runtime result.

Android window lifecycle, native document-provider selection and on-device
settings/save behavior still require the next device acceptance batch.

## Packaged version 24

Both Android architectures now contain the implementation above and are installed
as version 24. The package and background-install checks passed with byte-exact
settings preservation; see [deployment evidence](ANDROID-FORK-DEPLOYMENT.md#phone-and-tv-build-24).
Earlier references to installed build 23 describe the state at those milestones.
No version-24 device runtime acceptance is claimed; the remaining device gates
above still apply.

## Speech sidecar import

The same IMPORT picker now accepts SFEVOICE1 speech caches by content, independently
of the selected filename. Import the native campaign first, then its speech cache.
The cache's campaign ID, revision, asset manifest and base CRC must match the
installed pack, which must contain dialogue. Every cached clip ID must exist in
that pack. Exact dialogue-text matching remains a playback requirement; importing
a cache does not bypass native-chatter fallback for missing or stale text.

The complete bounded speech decoder validates the checksum, profiles, clip order,
text and PCM limits before any write. Speech may occupy up to 64 MiB; campaign
packs retain their 1 MiB limit, including when a picker supplies short reads.
The destination is the installed pack's adjacent `.sfevoice` path, never a path
from the selected filename. Installation uses the existing atomic transaction.
Identical reimport leaves the file untouched; a differing occupied destination
is rejected. Campaign files, settings and checkpoints are not rewritten.
Successful import selects the associated campaign and offers the existing opt-in
cached-speech controls. Strategic campaigns do not currently support this cache.

This adds import support, not generated speech content or device acceptance.
The installed Android version 24 predates this change.

Validation: `speech-import-tests.log` passes speech-cache and campaign-library
suites, including identity/revision/asset/clip-ID conflicts, corrupt checksums,
duplicate campaigns and byte/timestamp-preserving reimport. The full desktop build
passes in `speech-import-runtime-build.log` and `speech-import-final-build.log`.
Both Android UI objects compile (`android/speech-import-final-arm64-v8a.log` and
`android/speech-import-final-armeabi-v7a.log`). These are source compile checks;
no new APK has been deployed.

`tools/fork-speech-import.py` passes six hidden/silent real-SDL import cases in
`speech-import-runtime/receipt.json`: install a 1,200,113-byte synthetic silent
cache, identical reimport, differing cache, absent campaign, malformed cache and
an oversized campaign file. Installed bytes/timestamps, campaign bytes and an
existing progress sentinel are preserved; the successful selection/status capture
was inspected. The existing three-case pack-import/strategic-launch batch also
passes in `speech-import-campaign-regression/receipt.json`, retaining the exact
reference checkpoint SHA-256
`658e109728c2bf9a00c7d05cf5fee334d3c4eb80fba7e81dbfc07e16af985209`.

## Player briefings in the library

Native campaign details expose **MISSION BRIEFINGS** when the pack contains
player briefing text. The viewer lists authored missions in route order, omits
missions without text, wraps at word boundaries (splitting only overlong words)
and paginates ten lines at a time. Page numbers and the mission ID remain visible.
Arrow keys/controller directions and the touch footer change pages; Back or
Accept returns to the same campaign action without launching or changing its
player/speech settings. Import is ignored while viewing. Touch releases are
cancelled if keyboard/controller navigation changed the page or view in between.

With both cached speech and briefings, the detail rows use twelve-pixel spacing
to fit the existing screen. Campaigns without briefings retain their prior menu
layout. The viewer changes no gameplay/checkpoint files. This is an optional
pre-launch library viewer, not an automatic briefing at each mission transition.

Menu unit checks cover wrapping, long words, blank-line pagination, boundary
navigation, touch page controls, stale touch rejection, Back/Accept return,
import suppression and the combined speech/briefing menu. The installed Android
version 24 still predates the briefing format and screen.

Validation: `briefing-menu-tests.log` passes the library suite; the full desktop
build passes in `briefing-ui-build.log`. Both Android UI objects compile in
`android/briefing-ui-arm64-v8a.log` and `android/briefing-ui-armeabi-v7a.log`.
`tools/fork-campaign-briefings.py` passes three hidden/silent UI cases in
`briefing-ui-runtime/receipt.json`: touch first page, touch next page and keyboard
first page. First-page captures match exactly across input methods; both pages
were visually inspected and are readable. Campaign bytes/timestamp and existing
progress remain unchanged. The test-only `STARFOX_TEST_CAMPAIGN_CAPTURE_FRAME`
allows a bounded intermediate-page capture without changing navigation.

Physical controller/touch ergonomics, Android lifecycle and gameplay acceptance
for briefing-bearing packs remain pending. The library viewer is implemented;
authoring controls and automatic mission-transition presentation are separate
remaining work.

The route editor now authors the player text directly, and the tested briefing
relay passes full desktop gameplay. See [authoring and gameplay evidence](CAMPAIGN-PROJECT-FORMAT.md#player-briefing-pack-contract).
Android runtime acceptance and automatic mission-transition presentation remain
open; the earlier statements about missing authoring controls and desktop
briefing-pack gameplay describe the previous milestone.

## Packaged version 25

Both devices now have version 25, including speech import, the SFECPK14 decoder
and briefing viewer. Package/ELF/ZIP and settings-preserving installation checks
pass; [deployment receipts](ANDROID-FORK-DEPLOYMENT.md#phone-and-tv-build-25) record
the evidence. Earlier version-24 incompatibility notes describe historical state.
The Android runtime gates remain open: neither device was launched for this update.
