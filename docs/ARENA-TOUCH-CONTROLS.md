# Arena and strategic touch controls

The standalone arena and strategic prototypes accept `--touch-player 1`, `2`,
`both` or `none` (default). This is an explicit prototype launch option; it does
not change Original mode, the native campaign touch layout or saved TV settings.

Touch-owned pilots reserve their controller slots before device discovery. With
P1 touch selected, the first connected gamepad controls P2. Disconnect/reconnect
does not transfer ownership or clear the other pilot's held controls. Selecting
both reserves both slots for touch/keyboard input.

A dedicated panel below the game contains movement, boost, brake, fire, lock,
mode change and pause controls. It preserves the original HUD and game raster.
On the strategic map, only target selection, GO, owned reserve SWAP (when a crew
is configured) and pause are shown. MODE transforms in combat; SWAP uses the
existing owned-wingman input and contact-transition latch on the map.

Pause changes to RESUME while paused. Live arena clear/defeat shows only RETRY;
strategic victory/defeat shows only EXIT. A fresh Start press from either touch
panel or controller exits a completed live strategic session through the normal
save-on-exit path. Finite verification runs retain their requested tick limit.

Each finger captures its pilot and control when pressed. Dragging across the
split cannot acquire the partner's control. Movement permits diagonals; sliding
outside a captured button releases it. Ten simultaneous fingers are supported,
with touch-device IDs included in ownership. Short fire/mode taps survive until
the next fixed gameplay tick. Cancel, focus loss, hiding and resizing release
touch state. Letterbox bars and gameplay-area taps do not activate panel buttons.

This feature is shared SDL source intended for Android as well as desktop.
Desktop synthetic-event and hidden-render checks do not establish phone/TV
usability. Phone build 23 packages this source and is installed with settings
preserved; physical multitouch ergonomics and device runtime acceptance remain
pending while phone testing is deferred.

## Validation

The full desktop build and all 28 baseline suites pass. `touch-panel-input-tests.log`
records P1 synthetic SDL touch plus a P2 virtual gamepad clearing the shield boss
at tick 133 with 220/220 damage. It also covers reserved-slot assignment, a short
tap surviving several presentation samples, disconnect isolation and focus loss.
A hidden 1280x720 software window verifies coordinate conversion to the letterboxed
448x304 layout and rejection of gameplay-area/bar taps. Pure model tests cover
multiple devices/fingers, captured ownership, diagonals, cancellation and bounds.

`touch-panel-final/receipt.json` records five hidden, silent runtime cases. Arena
checkpoints at 30/120 FPS exactly match the established no-touch checkpoint;
strategic map, mid-fight and two-boss-clear checkpoints match the existing crew
scenario. The final strategic save remains
`658e109728c2bf9a00c7d05cf5fee334d3c4eb80fba7e81dbfc07e16af985209`.
Arena and strategic map captures were inspected: controls sit below the game,
with unused combat actions hidden on the map. Earlier `touch-runtime` captures
show the discarded overlapping layout and are not the accepted presentation.

Relevant build/check receipts are `touch-panel-final-build.log`,
`touch-panel-baseline-tests.log` and `touch-panel-input-tests.log` under the local
validation root. `tools/fork-arena-touch-runtime.py` reproduces the host batch
from the existing local assets and reference checkpoints without copying a ROM.

Android NDK r27d also compiles the arena host, strategic host and input adapter
for `arm64-v8a` (`android/touch-arm64-objects-receipt.json`). This is source-object
compatibility only. The later full phone build and package checks passed under
the increased scratch allowance (`android/phone-build-23.log` and
`android/phone-package-23.log`); installation is recorded separately in
`android/phone-install-23.json`. The app was not launched for these checks.

The subsequent lifecycle-label change passes the full desktop build and targeted
SDL input checks (`touch-lifecycle-build.log`, `touch-lifecycle-input-tests.log`).
Short Start taps survive host polling, held presses do not repeat and a release
rearms the action. All five `touch-lifecycle-runtime/receipt.json` checkpoints
remain byte-identical to the references above. The strategic victory capture
was inspected with only the two EXIT buttons visible. This does not establish
an end-to-end physical touch exit/retry test. Installed Android build 23 predates
this lifecycle-label change.
