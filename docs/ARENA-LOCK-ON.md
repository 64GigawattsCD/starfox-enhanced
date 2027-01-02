# Independent arena lock-on

This opt-in G04 mechanic uses original tuning and the existing arena combat
system. It does not import SF2 code or reproduce its exact weapon balance.

Start a fresh standalone encounter with `--arena LOCAL_ASSETS.BIN --boss
--lock-on`, optionally selecting an authored sentry preset, ship classes,
terrain or the training room. P1 holds B and fires with C; P2 holds G and fires
with Space. Gamepads hold the right shoulder and use the existing fire control.
Releasing lock restores ordinary firing. Saved sessions own the targeting mode;
`--lock-on` cannot override a loaded session. Retry retains the mode.

Each living, connected pilot acquires its own target over ten fixed 20 Hz ticks.
Targets must be within 2048 world units, inside a 30-degree forward cone and
visible through terrain/interior collision queries. Alive shield parts take
priority over the core. Selection chooses the nearest eligible target with a
stable index tie-break and retains it while eligible. Losing visibility, range,
facing, connection or the held lock control resets acquisition. Death and terminal
outcomes clear locks; respawn starts acquisition again.

Holding fire while acquiring suppresses ordinary shots. A ready lock fires one
guided shot, consumes that pilot's charge and begins reacquisition while held.
Guided shots retain their owner and target, travel at 100 units per tick and
steer by a bounded velocity adjustment. A destroyed target leaves the projectile
on its last course. Terrain/interior collisions still stop shots. Guided damage
is 30 instead of the ordinary 10, with the existing shield, vulnerability and
phase-boundary rules still applied. The fixed shot pool and ordinary firing delay
remain in force. Both pilots' target and charge appear in their own HUD.

All targeting, steering and damage run on fixed simulation ticks using bounded
integer calculations. Presentation interpolates continued guided shots without
feeding visual positions back into simulation. Pausing freezes targeting and
projectiles together.

## Save and replay contract

Disabled targeting retains historical arena save versions 1–8 byte-for-byte.
Enabled targeting uses version/rules 9 in boss mode. Its three-byte prefix stores
the underlying version-1–7 layout and both ship classes, followed by the existing
payload. A suffix holds two target/charge pairs and 128 projectile target bytes.
The version implies enabled targeting; flight-only version 9 is rejected.
Restore validates target indices, charge limits, ownership, life and terminal
state before changing live state. Invalid disabled-mode targeting metadata cannot
be silently discarded by encoding. Replay identities append `_LOCK_V1` after any
ship-class suffix. Diagnostic hashes include targeting only when enabled.

Strategic scenarios declare this mode through their source/editor and preserve
it in combined checkpoints; see [strategic integration](STRATEGIC-INTERCEPTION-DESIGN.md).
Native linear/branching campaign formats do not yet declare this mode and reject
injected lock-enabled arena saves. Mobile controls, target reticles and human
balance review remain open.

## Validation

The full desktop build, all 25 baseline suites and the SDL virtual-controller
test pass. Core checks cover separate shield selection, owner-specific release
and fire, pause, restored continuation, wall/terrain occlusion, facing/range,
disconnection, guided steering and invalid-state rejection. Version-9 saves
round-trip charge/live projectiles with Balanced and mixed ship classes; the
existing legacy-format checks remain unchanged. Presentation tests cover a
guided shot changing direction without losing interpolation.

`tools/fork-lock-on-runtime.py` records the hidden/silent actual-asset batch in
`lock-on-runtime/receipt.json` under the local validation directory. Interceptor
P1 and Sentinel P2 clear the shield sentry at tick 133, dealing 220 damage each.
At tick 400, 30/60/120/240 FPS, pause/stalls, retry and fresh-process continuation
from tick 11 all produce state `b4a8f93d6d1803ab`, identical captures and save
SHA-256 `a76c71ebfe538db75f3c817fd88b4572e7156fa0374be3037e2ef7e67e483834`.
The nine-tick acquisition capture shows independently selected parts at 9/10;
software and D3D12 captures/saves match exactly. Ordinary-mode replay rejection
also passes. This short GPU check is not a performance or lighting acceptance.

`lock-on-original-ex/receipt.json` records both native startup checks.
`lock-on-legacy/receipt.json` confirms the existing mixed-class strategic route
still produces its historical final save byte-for-byte. Build/test logs are
`lock-on-game-build.log`, `lock-on-baseline-build.log` and
`lock-on-baseline-tests.log`. Human balance and physical controllers remain open.
