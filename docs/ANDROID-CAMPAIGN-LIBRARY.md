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

1. Import `.sfcp` and `.sfei` through Android's document picker into the private
   `campaigns/packs` folder. Validate before replacing an installed pack; preserve
   campaign identity, revision, progress and existing user assets. Speech caches
   require explicit matching sidecar import and the existing validation limits.
2. Add direct finger navigation to the shared library: one tap opens details,
   visible page/back controls work without a keyboard, and letterbox taps do not
   activate rows. Avoid duplicate touch-plus-emulated-mouse actions.
3. Offer owned touch/controller selection for strategic play. TV defaults must
   retain controller-only input; a connected partner must not steal a touch slot.
4. Enable Android's ordinary library entry only after writable storage, import
   and navigation are connected. Keep Original/EX selection available, and retain
   separate built-in versus authored campaign progress.
5. Batch silent device checks when the phone is available and the TV is idle:
   import, new game, checkpoint continuation, switching campaigns, returning to
   Original and preserved settings. Test a native stage plus boss and strategic
   combat with both pilots. Record device-specific physical-control limits.

The current desktop-only library guard remains in place. Direct debug campaign
launch support is a development path, not completion of the normal mobile UI.
