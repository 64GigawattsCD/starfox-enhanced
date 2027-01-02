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
4. Enable Android's ordinary library entry only after writable storage, import
   and navigation are connected. Keep Original/EX selection available, and retain
   separate built-in versus authored campaign progress.
   Seed new campaign settings from the device's existing preferences without
   overwriting campaign settings or copying gameplay checkpoints. Otherwise the
   generic touch-on default would undo the TV's controller-only preference.
5. Batch silent device checks when the phone is available and the TV is idle:
   import, new game, checkpoint continuation, switching campaigns, returning to
   Original and preserved settings. Test a native stage plus boss and strategic
   combat with both pilots. Record device-specific physical-control limits.

The current desktop-only library guard remains in place. Direct debug campaign
launch support is a development path, not completion of the normal mobile UI.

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
document-provider behavior. Normal Android library entry and speech-sidecar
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

Physical touch/controller ergonomics and normal Android library entry remain
pending; installed Android build 23 predates these changes.
