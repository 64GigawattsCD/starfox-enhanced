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

## Co-op observations, not acceptance

The initial 6,000-tick LEVEL1_1 probe observed two different active object handles
for 4,983 ticks, reached a boss and observed boss-health decreases. It did not
reach stage results. Player death, exhausted lives, pointer identity, aiming
and boss phases still require stronger checks before any stage-clear claim.

The virtual-controller suite initially stopped in an inherited Unicode-path
fixture: SDL returned UTF-8, while the test treated that filename as an ANSI
filesystem path on Windows. Inspection confirmed the other writer's sentinel
file was intact. The fixture now converts from UTF-8 explicitly. The corrected entire suite passes, including the new hotplug checks.

## Local evidence

One scratch set is kept at
C:/Users/Craig delancy/Documents/ChatGPT/Media/build/validation/starfox-fork.
Key files: smoke/receipt.json, smoke/{original,ex}/final.png, state.log,
controller.log, coop-60.csv, and metal-guard-payloads.json. Private assets and
executables remain outside Git. Gameplay/renderer equivalence and stage/boss
completion remain pending.
