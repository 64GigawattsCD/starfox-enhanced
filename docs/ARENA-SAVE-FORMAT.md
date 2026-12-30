# Arena checkpoint format, version 1

This is the opt-in desktop arena's checkpoint format, separate from native
Original/EX saves and campaign progress. It supports the default two-pilot
flight arena and sentry encounter. It does not serialize native RAM, asset
bytes, renderer resources, controller devices, or raw C++ structs.

All integers are little-endian. Signed fields use their two's-complement bit
representation. Boolean bytes must be exactly zero or one. There is no padding.
The whole file is bounded to 4096 bytes; current flight files are 88 bytes and
combat files are 3600 bytes.

| Offset | Bytes | Header field |
| --- | --- | --- |
| 0 | 8 | ASCII `SFEARENA` |
| 8 | 2 | Format version, currently 1 |
| 10 | 2 | Mode: 0 flight, 1 sentry combat |
| 12 | 4 | Rules revision, currently 1 |
| 16 | 4 | Content ID: asset companion manifest for standalone files |
| 20 | 4 | Payload length, excluding header and checksum |
| 24 | Variable | Payload described below |
| End minus 8 | 8 | FNV-1a 64-bit checksum of all preceding bytes |

The checksum detects accidental corruption; it is not authentication. The
reader rejects other versions, rules, modes, manifests, lengths, checksums,
truncation, trailing data and invalid simulation fields. It validates the whole
replacement before returning it. Any gameplay tuning/semantics change must bump
the rules revision or provide an explicit migration; do not silently load old
physics under new rules. The internal campaign adapter embeds this codec in
the existing game archive, using route identity as the inner content ID; the
outer archive binds the native asset image. Standalone CLI files still require
the asset companion manifest. Configurable encounters will need a compatible
rules/configuration contract before they can reuse this version.

Both payloads begin with a 56-byte flight state: tick counter (u64), then two
pilots in slot order. Each pilot stores position X/Y/Z (three i32, Q8), yaw
(u16), pitch and bank (two i16), speed (i32, Q8 per tick), boost energy (u8),
and active (boolean). The normal simulation range checks apply, with default
arena bounds and two player slots. Tick counters within 100,000 of u64 overflow
are rejected.

Combat appends two 21-byte pilot records: health, invulnerability, respawn
countdown and fire cooldown (four u16); reserves (u8); damage dealt, damage
received and shots fired (three u32). Then come boss health/delay (two u16),
target pilot (u8), clear tick (u64), and team-lost (boolean). Finally all 128
shot slots are stored, including inactive slots: position and velocity (six
i32), remaining life (u16), owner (u8). Retaining inactive slot data preserves
exact state comparisons as well as future active behavior.

## Desktop use

`--save NEW_FILE` writes the state on normal arena exit, including Escape or
completion of a finite replay. Existing destinations are rejected before the
window starts. A failed write is reported; a partial file is not a valid save.
`--load FILE` validates and restores before opening the window. Live loads begin
paused; press P or Start to continue. Controller assignments are discovered
fresh, with no saved pending button presses. R/Start retry after an outcome
starts a fresh encounter, rather than restoring the loaded checkpoint.

For deterministic validation, supply the original full input replay with
`--load`; entries before the saved tick are skipped. `--ticks` remains an
absolute ending tick and must exceed the saved tick. Loaded sessions cannot
record with the existing input-only format or use `--retry-on-clear`, because
those contracts do not carry an initial checkpoint. Save/load does not change
either existing replay identity.

`tools/fork-arena-save.py` checks uninterrupted versus resumed state and final
images, including saves inside both pilots' natural respawn countdowns. The
asset-free codec test checks canonical encoding, signed fields, every truncated
prefix, incompatible identities, corruption, bounds and combat continuation.
