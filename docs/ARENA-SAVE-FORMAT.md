# Arena checkpoint format, versions 1 through 4

This is the opt-in desktop arena's checkpoint format, separate from native
Original/EX saves and campaign progress. It supports the default two-pilot
flight arena and sentry encounter. It does not serialize native RAM, asset
bytes, renderer resources, controller devices, or raw C++ structs.

All integers are little-endian. Signed fields use their two's-complement bit
representation. Boolean bytes must be exactly zero or one. There is no padding.
The whole file is bounded to 8192 bytes. Version-1 flight files are 88 bytes and
combat files are 3600 bytes. Vehicle-state version 2 adds four bytes to either.
Version 3 adds an 81-entry terrain grid (162 bytes). Version 4 adds nonempty
interior geometry to flight and sentry-combat simulation.

| Offset | Bytes | Header field |
| --- | --- | --- |
| 0 | 8 | ASCII `SFEARENA` |
| 8 | 2 | Format version: 1, 2, 3 or 4 |
| 10 | 2 | Mode: 0 flight, 1 sentry combat |
| 12 | 4 | Rules revision: equal to format version |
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

Version 2 adds four bytes immediately after this flight state (file offset 80):
for each pilot, vehicle mode (u8: 0 flight, 1 landing, 2 walker, 3 taking off)
and held-transform input (boolean). Ground and transition states use their
mode-specific speed, pose and altitude validation. Retaining the input edge
prevents a held transformation from firing again after resume. Combat records
follow this extension. The writer uses version 2 whenever a pilot is outside
flight mode or has a held transform input; otherwise it emits the original
version-1 bytes. Old saves load with both pilots in flight and transform released.
Flight movement with no transform input retains revision-1 behavior. Older
executables reject version-2 checkpoints rather than interpreting walker data
as native flight. Input recordings with transform actions require this runtime;
their button-mask container is unchanged.

Version 3 includes the version-2 vehicle records, then 81 unsigned 16-bit terrain
heights in row-major 9-by-9 order at file offset 84. Heights are 0..512 world
units. Flight files are 254 bytes; combat files are 3766 bytes. The writer uses
this version for non-flat terrain, retaining version 1 or 2 for flat states.

Version 4 always includes the vehicle records and terrain grid, even when the
grid is flat. At file offset 246 it adds a one-byte solid count (1..32), followed
by count 14-byte records: stable ID (u16), minimum X/Y/Z (three i16) and maximum
X/Y/Z (three i16). Coordinates are world units in -8192..8192, IDs are nonzero,
and every maximum exceeds its corresponding minimum. IDs are strictly
increasing in the file; encoding sorts them without changing collision meaning.
Zero-count version-4 payloads, duplicate/out-of-order IDs and invalid geometry
are rejected. Flight files are 255 + 14*count bytes (269..703 bytes);
combat files are 3767 + 14*count bytes (3781..4215 bytes).

Interior restoration also rejects active pilots intersecting expanded solids,
insufficient ground clearance, and blocked in-progress transformation paths.
Transient last-tick collision waypoints are not saved; the next simulation tick
reconstructs them. Empty-interior states keep canonical version-1/2/3 bytes.
Combat restoration additionally rejects walls overlapping either fixed entry
site, either respawn site, the sentry clearance volume, or an active projectile.
Desktop loads now accept version-4 interior flight/combat checkpoints. The
training-room prototype exercises rendered movement, combat and checkpoint
continuation. Campaign restores accept authored interiors only when their
canonical stable-ID layout matches the current mission. Reordered records are
equivalent; altered or unauthored geometry is rejected.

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
