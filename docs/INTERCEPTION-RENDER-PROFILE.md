# Interception rendering profile

Measured 2027-01-01 on the local RTX 3070, Windows driver 32.0.16.1714,
using Direct3D 12 for GPU geometry. The desktop build includes the interception
renderer from `1408130` and the accompanying opt-in profile counters.

## Fixture and measurements

The mixed Interceptor/Sentinel demo resumes its active shield encounter at
strategic tick 400 and ends at 420. Both players use the existing deterministic
verification controls. Rendering is hidden, silent and unpaced. The requested
cadence determines how many presentations are sampled per simulation tick; it
does not establish that the hardware can sustain that cadence in real time.

One run per configuration, with software runs bracketing GPU runs:

| Renderer | Requested cadence | Frames | Measured loop frames/s | First arena frame | Mean arena frame after first |
|---|---:|---:|---:|---:|---:|
| Software | 60 | 60 | 65.51 | 0.81 ms | 6.65 ms |
| Direct3D 12 GPU/readback | 60 | 60 | 5.03 | 2405.54 ms | 152.40 ms |
| Direct3D 12 GPU/readback | 120 | 120 | 9.52 | 1489.04 ms | 85.45 ms |
| Software | 120 | 120 | 97.65 | 0.89 ms | 2.32 ms |

Loop time excludes asset loading, device initialization and final save writes.
Arena frame time includes scene preparation, both pilot views, arena HUD and
copying into the combined framebuffer. First-frame work remains visible in loop
throughput; the last column excludes only that first frame. The GPU performed
exactly two GPU views per frame. Background load, driver caches and scheduling
can affect these short measurements; the variation between runs is not a device
capability rating or a steady-state frame-rate guarantee.

All four measured runs and an unprofiled software reference produce the same
save: state `d54a2a7b85a449f1`, SHA-256
`b96589d9197c864dde0a9a6c4069089b508e49d1a1e2f8ad46ee0451d0fb19d1`.
Instrumentation, backend and presentation cadence leave simulation unchanged.
The full desktop build passes. Local evidence is
`interception-profile/receipt.json` and `interception-profile-build.log`.

## Decision and next work

Keep software as the default for interception and keep automatic GPU previews
opt-in. Device creation alone is insufficient to choose a performant renderer.
The current GPU/readback route is substantially slower in this fixture, even
after excluding its first frame. Adding lighting to this path is premature.

The arena submits and reads back each pilot view in sequence. `GpuScene::readback`
waits for rendering completion, submits a download and waits for that fence.
The current measurement groups command preparation, GPU execution and readback;
it cannot attribute the delay among them. Next, separate submission and readback
timings, then evaluate paired submission and resident composition with the
existing renderer infrastructure. Preserve exact gameplay and software fallback.
Reassess performance before enabling lighting presets by default. Phone/TV,
other GPU backends, broader scenes and real-time input latency remain unmeasured.

## Reproduction

`--interception ... --profile` emits aggregate counters at exit. It is optional
and does not write settings or alter gameplay. Use a finite run for unpaced
measurements. The bounded helper takes existing local inputs and a fresh output
directory:

```powershell
python tools/fork-interception-profile.py --exe PATH_TO_EXE --assets LOCAL_ASSETS.BIN --scenario DEMO.sfei --checkpoint TICK400.sfe --end-tick 420 --output NEW_DIRECTORY --hardware-label "GPU and driver description"
```

The helper rejects a clip that leaves the arena, requires actual GPU views,
compares every final save, and records failed or timed-out runs without treating
them as successful performance measurements. No assets are copied.
