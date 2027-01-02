# Mod and feature candidate audit

Checked 2026-12-30. Source inspection only; no candidate executable, game data,
soundtrack or source tree was installed. No candidate code has been imported.

## Existing EX randomization — G06

At the fork's EX data pin
`b5e2d837a15a72a532cd019bfe332b7a4b660924`,
[PLANETS.ASM](https://github.com/Sunlitspace542/star-fox-ex/blob/b5e2d837a15a72a532cd019bfe332b7a4b660924/SFES/PLANETS.ASM)
uses RANDOMLEVELS in planet-path selection;
[WORLD.ASM](https://github.com/Sunlitspace542/star-fox-ex/blob/b5e2d837a15a72a532cd019bfe332b7a4b660924/SFES/WORLD.ASM)
uses RANDOMPOS while creating map objects, and
[PSTRATS.ASM](https://github.com/Sunlitspace542/star-fox-ex/blob/b5e2d837a15a72a532cd019bfe332b7a4b660924/SFES/PSTRATS.ASM)
uses RANDOMFIRE to select weapons from a restricted numeric set.
BOOTNMI preserves RANDOMLEVELS and the native RNG state across RAM initialization.

This establishes existing hooks, not a validated seeded campaign generator.
User-selected seed/version recording, independent option streams, valid route
constraints, boss compatibility and co-op reproducibility remain unverified.
Reuse audited native behavior where appropriate, with an explicit adapter and
tests; do not describe random coordinates alone as a solvable generated level.

## Project Arwing 2 — G04

Pinned reference: [carl0srmz/arwing2 at f683ae5](https://github.com/carl0srmz/arwing2/tree/f683ae57c05277aef1cd7e07ff30c3b6a4358a84).

The [README](https://github.com/carl0srmz/arwing2/blob/f683ae57c05277aef1cd7e07ff30c3b6a4358a84/README.md)
describes a static 65816/SuperFX recompiler with interpreter fallback. It is
mechanical translation with largely generated labels, not a library exposing
walker, strategy-map or all-range mechanics as independent components. Its
headless input scripts and per-frame comparison support are useful references.
Running it requires the user's supported SF2 ROM; none was acquired here.

Its [MIT license](https://github.com/carl0srmz/arwing2/blob/f683ae57c05277aef1cd7e07ff30c3b6a4358a84/LICENSE)
covers the author's original tools, runtime, installer, resources and build
scripts, explicitly excluding the disassembly and extracted game data.

Decision: keep as a behavioral/tooling reference. Prototype the fork's all-range
and walker interfaces independently; do not budget an automatic mechanics merge.
Record specific files and their notices before any later reuse.

2027-01-02 update: the explicit Vanilla SF2 menu requirement now warrants a
separate runtime adapter. The same pin remains current. A selected original
MIT interpreter/runtime subset is imported with file hashes and license; no
assembly or game data is imported. The local supported SF2 ROM was located and
verified. This does not change the decision against an automatic mechanics
merge. See [Vanilla SF2 integration](VANILLA-SF2-INTEGRATION.md).


## SFView — G05

Pinned reference: [JDrocks450/StarfoxView at 7774f0f](https://github.com/JDrocks450/StarfoxView/tree/7774f0f508a0ccb3bdc0ef2788f1c5a9a05b81c0).

The [README](https://github.com/JDrocks450/StarfoxView/blob/7774f0f508a0ccb3bdc0ef2788f1c5a9a05b81c0/README.md)
documents assembly, map and asset inspection with WPF. Its advertised shape
export is not evidence of a level-authoring round-trip.

The [map importer](https://github.com/JDrocks450/StarfoxView/blob/7774f0f508a0ccb3bdc0ef2788f1c5a9a05b81c0/StarFox.Interop/MAP/MAPImporter.cs)
recognizes object/path spawns, calls, variable changes, waits, initialization,
backgrounds, loops and endings. Its fallback retains an unknown command as a
`MAPUnknownEvent`, which is useful for inspection. The inspected map types and
repository paths did not establish a matching map exporter, undo/redo, boss
authoring or lossless save/preview pipeline. No repository-level license file
was found in the pinned tree; this is not permission to copy its implementation.

Decision: retain as an inspection/reference tool, not the completed G05 editor.
Our editor needs an opaque-command representation and a demonstrated untouched
command round-trip, plus explicit campaign and boss schemas. A runnable SFView
round-trip comparison remains unverified.
