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
are disabled for vanilla validation. No host audio device or window is opened.

## Reproducible probe

Configure `tests/sf2-runtime` into the existing C: validation scratch area with
CMake/VS2022 x64, then build Release. Run:

```
starfox_sf2_runtime_check EXISTING_ROM EXISTING_CAPTURE_DIRECTORY [FRAMES [INPUT_SCRIPT]]
```

Frames default to 1200 and are bounded to 600..12000. Optional text inputs use
strictly increasing `frame hex_button_mask` lines, held until the next event;
there are at most 1024 events. P2 remains neutral. The probe enforces the known
headerless ROM size/revision, runs original timing, drains audio silently, and
captures frame 300 and the final frame. It snapshots halfway, continues to the
end, restores the trusted in-memory snapshot and repeats the second half.
It compares machine clock, WRAM, framebuffer and serialized runtime bytes.
No snapshot or battery save is written to the source ROM directory.

## Integration boundaries still required

- Connect the verified host-owned lifecycle/reset interface described below to
  the desktop and mobile menu flow.
- Exercise return to the actual campaign library and relaunch without changing
  SF1/EX state; module-level isolation alone does not prove this host behavior.
- Real menu/library entry, local import validation and isolated battery saves.
- Connect host video/audio/input and controller disconnect behavior while
  scheduling the module at its declared original hardware frame rate.
- Bounded, validated, versioned production saves. The upstream raw native
  serializer silently skips truncated reads and is ABI-dependent; trusted
  in-memory checkpoints in this probe are not a safe public save-file interface.
- Actual campaign play, stage completion, save/continue, and phone/TV integration.
  No co-op or enhanced timing claim is made for the vanilla SF2 adapter.

The current headless probe is a runtime integration milestone, not a completed
menu option or full SF2 acceptance.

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
