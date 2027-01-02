# Vanilla SF2 integration

The owner requires a real Vanilla SF2 menu option, separate from Vanilla SF1,
EX and Enhanced SF1. The SF2-inspired arena/strategic prototypes do not satisfy
that requirement. SF2 material also feeds authored Enhanced SF1 rail stages.

## Located inputs and selected runtime

The existing RetroArch SNES playlist points to
`F:/Roms/SNES/Star Fox 2.sfc`. This local file exists, is 1,048,576 bytes, has
internal title STARFOX2, and matches Project Arwing 2's supported SNES Classic
revision: SHA-1 `1135a2a6cb786ac7523e81dd553dc81aaa266f51`, SHA-256
`e134f20f6ee7d422d06faea6b1ae1e4101d1d0a200a0571d715d1cf23d959e8c`.
It is read in place, not copied, committed or uploaded. Installed RetroArch
Snes9x/bsnes cores also exist, but the selected path is a native host integration
of the original MIT Arwing 2 runtime, not an external RetroArch launch.

[Project Arwing 2](https://github.com/carl0srmz/arwing2) remains at pin
`f683ae57c05277aef1cd7e07ff30c3b6a4358a84`. Only its original runtime sources and
license are imported. The interpreter path needs no generated game instruction
tables or disassembly. Game code/data are read solely from the local ROM.
HD rendering, interpolation, slowdown removal and high-quality audio changes
are disabled for vanilla validation. Raw probes open no host audio device or window.

## Reproducible probe

Configure `tests/sf2-runtime` into the existing C: validation scratch area with
CMake/VS2022 x64, then build Release. Run:

```
starfox_sf2_runtime_check EXISTING_ROM EXISTING_CAPTURE_DIRECTORY [FRAMES [INPUT_SCRIPT [CHECKPOINT_FRAME]]]
```

Frames default to 1200 and are bounded to 600..12000. Optional text inputs use
strictly increasing `frame hex_button_mask` lines, held until the next event;
there are at most 1024 events. P2 remains neutral. The probe enforces the known
headerless ROM size/revision, runs original timing, drains audio silently, and
captures frame 300 and the final frame. It snapshots halfway by default, or at the optional checkpoint frame (strictly
inside the run), continues to the end, restores the trusted in-memory snapshot
and repeats the remaining frames.
It compares machine clock, WRAM, framebuffer and serialized runtime bytes.
No snapshot or battery save is written to the source ROM directory.

## Integration boundaries still required

The Windows desktop menu, original-rate video/audio/input scheduling, isolated
battery persistence and library return are implemented and tested below.
Remaining work includes:

- Phone/TV menu, input, rendering, battery data and lifecycle integration.
- Physical controller/hotplug and audible playback acceptance on each host.
- Bounded, validated, versioned full-session saves if exposed to players. The
  upstream raw native serializer silently skips truncated reads and is
  ABI-dependent; trusted diagnostic snapshots are not a public save-file API.
- Complete campaign/planet/boss coverage and safe continuation through all
  supported modes. A space encounter clear is narrower than campaign acceptance.

No co-op or enhanced timing claim is made for the vanilla SF2 adapter.

## First native validation results

`sf2-runtime-receipt.json` in the local validation root records two silent runs.
The 1200-frame neutral boot restores frame 600 and matches all final machine
bytes, WRAM `42b93336`, framebuffer `99a6c06f` and clock `428795132` (14.734 s
for 1800 total emulated frames). Frame-300/1200 captures show the original intro.
The 3600-frame scripted run restores frame 1800 and matches all final machine
bytes, WRAM `a831ffa6`, framebuffer `26d1e3c7` and clock `1286527428` (38.031 s
for 5400 total emulated frames). Its inspected final capture shows the original
Normal/Hard/Expert difficulty menu. Both trusted snapshots are 396,318 bytes.
All 13 imported runtime/license files match their upstream manifest hashes.
These runs prove boot, menu input and checkpoint continuation through this
sequence; they do not prove an SF2 mission clear, audio output or host menu use.

## Host session interface

`include/starfox/sf2/session.h` exposes six C functions from the separate
`starfox_sf2_runtime` shared module: open, step, video, audio, battery and close.
The Windows export audit confirms exactly those six names; no CPU/PPU/global
runtime symbols are exported. Static `starfox_sf2_core` is only an internal
implementation and the raw diagnostic probe's dependency. No filesystem or
host device operations occur inside the session interface.

Open validates the supported ROM's size/CRC and optional 64 KiB battery buffer,
then copies both into module-owned memory. Busy/invalid opens do not replace an
active session. One session is allowed per module, with all calls on one host
thread. Close releases its ROM and clears exposed video/audio. A bounded 1 MiB
private pristine-state allocation remains for later cold launches; its actual
snapshot is 396,318 bytes. This is trusted process-local state, never a public
save-file import. The original upstream bytes remain unchanged: two fork-owned
translation-unit wrappers add resets for otherwise private bus/controller and
audio FIFO/resampling state omitted by the upstream machine serializer.

The host owns scheduling (21477272 / 357368 frames per second), button mapping,
ARGB presentation, the 48 kHz stereo audio queue and isolated battery-file I/O.
It must drain audio each emulated frame on the session thread; a device callback
uses the host queue. Video is a borrowed buffer until the next step/close.
Battery import/export uses exactly 65,536 bytes and performs no implicit writes.
No public checkpoint-file restore is exposed until validation/versioning exists.

`sf2-session-test.log` passes two 1200-frame launches separated by a 360-frame
session with different inputs, an imported synthetic battery image and undrained
audio. Each of the 1200 video frames, audio batches and sample counts matches
between the clean launches. Both finish at clock 428795132, visible-frame CRC
8fd66703 (also matching the independent raw-runtime capture), 958308 stereo
sample frames and battery CRC 41c747b9. Battery import/export round-trips exactly;
invalid ROM/battery sizes, second ownership and closed access are rejected.
The test opens no window/audio device and never writes the original game/save.
This establishes repeatable module lifecycle and output, not a playable host
menu entry, disk save policy, audible playback or Android ABI acceptance.

## Windows desktop host and library

Windows desktop builds now compile the isolated module through
`cmake/StarfoxSF2.cmake` and link `sf2_desktop.cpp`. Keep
`starfox_sf2_runtime.dll` beside `starfox_pc.exe`. Android and other platforms
are not enabled by this host integration yet.

The campaign library appends **Star Fox 2 (Vanilla)** after existing built-ins
and authored packs, preserving existing pack indices. Its actions are **Play**
and **Back**. Play boots the cartridge with its existing SF2 battery data; the
native SF2 menus own new-game/difficulty/progression choices. It does not reuse
SF1 mission-checkpoint actions or claim an SF2 emulator-state Continue feature.

Configure the existing local ROM with a UTF-8 path in
`campaigns/builtin-sf2/rom-path.txt` under the host data root, or override with
`STARFOX_SF2_ROM`. Missing configuration disables launch with a useful message.
The host validates the exact supported headerless 1 MiB ROM before starting.
The ROM is read in place. Native battery bytes are loaded from and atomically
saved to `campaigns/builtin-sf2/battery.srm`; malformed-size saves are rejected
rather than overwritten. This first host saves on normal exit/return, not on
arbitrary process termination. Original/EX settings and progress are separate.

Keyboard: arrows move; Z/X are B/A, A/S are Y/X, Q/W are L/R, Enter is Start,
right Shift is Select. Gamepad uses the corresponding face positions, D-pad or
left stick, shoulders, Start and Back. Escape or the guide button returns to the
library. Closing the game window exits the application. Physical-controller
handling still requires acceptance; no user desktop/device is exercised by the
hidden tests.

The host displays native pixels with nearest scaling in a 4:3 letterboxed
window, queues 48 kHz stereo audio, schedules at 21477272/357368 display frames
per second, and pauses when an interactive window loses focus. It drains the
session output on the owning thread. Device reconnect can replace the active
pad. Hidden bounded tests use scripted masks and ignore live keyboard input.

`tools/fork-sf2-runtime.py` exercises library selection, a 3600-frame scripted
session, return to the library, and a fresh normally paced 120-frame launch with
the saved battery file. All windows are hidden and audio uses the dummy device.
The source ROM, path configuration and sibling Original/EX settings are hashed
before/after; captures and receipts remain in the local validation directory.
Windows desktop build and targeted campaign-library tests passed. Hidden
`sf2-host-library/receipt.json` records both host checks passing: the scripted
3600-frame run reached the original difficulty menu (clock 1286527428, visible
video CRC c83a06df), returned to the library and wrote a 65536-byte battery file.
The normally paced 120-frame reopen also returned successfully with the previous
battery present. Both library/game captures were inspected. Protected ROM,
configuration and sibling settings hashes remained unchanged. The separate
`sf2-original-ex-smoke` batch passed 120-frame Original and EX software launches
with captures. These checks establish desktop wiring and persistence, not a
completed SF2 mission, audible acceptance, physical controls or mobile support.


The longer raw probe now reaches the native strategic map: the 8000-frame
Start-confirmation sequence (`sf2-gameplay-start`) restores and replays its
last 4000 frames with identical serialized state, clock 2859608292 and full
framebuffer CRC 79b48480. A 12000-frame sequence (`sf2-gameplay-flight`) also
matches its final 6000-frame replay (clock 4289080284, full framebuffer CRC
63a7fae6), but its inspected capture remains on the map/status display. Despite
the scratch folder name, this does not establish flight or mission-clear coverage.
A-button confirmation alone remained at difficulty selection; the native menu
requires Start. Subsequent destination navigation uses the displayed B prompt.

`tools/fork-sf2-runtime.py --frames N` supports bounded longer desktop checks
(600..12000 frames). `tools/drive-sf2-session.py` accepts bounded JSON-line
commands to advance the actual shared session without restarting it, drain audio
silently and optionally capture a fresh BMP. This tool opens no window/audio
device and writes no battery or emulator-state files; it supports efficient
input-script development, not interactive player acceptance.


The bounded desktop harness also passes at 11000 scripted frames in
`sf2-host-eladard/receipt.json`: clock 3931712274, visible video CRC e4a5d718,
8,787,053 emulated stereo sample frames drained, normal library return, isolated
battery write and normally paced 120-frame reopen. Protected inputs/settings
remain unchanged. Its final capture was inspected and still shows the strategic
map (32 seconds of campaign time, 16% Corneria damage), not an Eladard stage.
The longer run validates the host and progression, not mission entry or clear.
The fresh input sequence is `sf2-gameplay-start/early-eladard.inputs`; future
navigation work must resolve the actual destination/arrival behavior before
adding any flight acceptance claim.


## Verified native space encounter clear

The reproducible [controller fixture](../tests/fixtures/sf2/space-encounter.inputs)
now clears a four-target space encounter using native steering/fire and two
normal special items. The first item leaves one target with 300 points; the
second finishes it. Both the live module and desktop capture show the original
clear-time screen. This supersedes the earlier map-only coverage limit, but is
not an Eladard planet/fortress/boss clear or a full campaign result.

`sf2-combat-confirmed/receipt.json` binds the checked-in fixture to the tested
inputs and records agreement between the original module and desktop host:
12000 display frames, clock 4289133236 and visible video CRC dd10c2ca.
`sf2-host-combat/receipt.json` also passes library return, isolated battery
write, protected-file hashes and the normally paced 120-frame reopen.

The raw probe now accepts an optional checkpoint frame. Taking its private
396318-byte snapshot at frame 10484 (controllable combat) and replaying the last
1516 frames yields identical full serialized state, WRAM a6bbf6f6 and full
framebuffer CRC 47d0d2d2. The final native BMP has the same visible CRC as the
shared module/desktop. A separate 600-frame check restores frame 1, preserves
the frame-300 capture, and rejects checkpoint frames 0 and 600. Those diagnostics
remain private in-memory snapshots, not production save files.

See the [fixture notes](../tests/fixtures/sf2/README.md) for controls, reproduction
and the limits of the general host harness's passed flag. Physical controls,
audible acceptance, mobile integration and full SF2 campaign coverage remain open.
