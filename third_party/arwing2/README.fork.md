# Project Arwing 2 runtime subset

Upstream: https://github.com/carl0srmz/arwing2
Pin: f683ae57c05277aef1cd7e07ff30c3b6a4358a84
Original author: Carlos Ramirez (2026); see LICENSE.

Only original MIT runtime source and the license are imported. UPSTREAM.json
records each original file's SHA-256. No asm, generated game-specific recompilation,
ROM, extracted graphics/music, launcher resources or installer is imported.
The fork currently compiles the interpreter path with empty recompilation tables
provided by its own host code. Original timing, native resolution and accurate
APU mode are used; optional smoothing, HD and slowdown removal stay disabled.

The headless integration check reads the owner's existing supported ROM directly
and writes only bounded captures under validation scratch. It never writes SRAM
beside that ROM. This is not yet a selectable game, mobile port or production
save-file interface. A fork-owned shared module now isolates runtime globals and exposes six host
session functions, with repeatable cold launch, video/audio/input and byte-level
battery import/export. The host menu, isolated battery files and validated
production checkpoint format remain separate work. See
`docs/VANILLA-SF2-INTEGRATION.md`.
