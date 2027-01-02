# Fork source and asset inventory

Recorded 2026-12-29 from this checkout's CMake configuration, credits and notices.
This is an inventory, not a replacement license for inherited work.

## Baseline

- Upstream: `kandowontu2/starfox-enhanced`, commit
  `05f76d782ce37485504f6a3fd09ddcb84b721d44`.
- Fork setup: `64GigawattsCD/starfox-enhanced`, commit
  `26c8d699b3beaf90bd6989ff781caacc11f25abf`.
- EX source-data reference: `Sunlitspace542/star-fox-ex`, commit
  `b5e2d837a15a72a532cd019bfe332b7a4b660924`.
- Preserve [credits](../CREDITS.md) and
  [third-party notices](../THIRD_PARTY_NOTICES.md). There is no top-level
  `LICENSE` file in this baseline; do not invent a blanket license covering
  the game's data or third-party components. Resolve release licensing before
  publishing a binary package.

## Desktop build dependencies

| Component | Pinned version/revision | Recorded license |
|---|---|---|
| RetroCPU | `ea9049ab25084334f7cc1907b3a98bf1c2604a03` | MIT |
| snes_spc | `ec8ee2bbe30451614c1d02a83f7af1c97d497d45` | LGPL-2.1-or-later |
| dr_libs / dr_flac | `b55a0d9a30b91ad8901f89ecf05f76a33186c185` | MIT No Attribution choice |
| xBRZ | `93c54433fa0df37c689c919e8152fb0b9136584a` | GPLv3; see combined-work notice |
| SDL | 3.4.14, archive digest pinned by CMake | zlib; inherited local modifications are documented |
| LodePNG | `7735153f542e54e94285dc5c1e7f196b02e15385` | zlib |
| FSR1 | `a21ffb8f6c13233ba336352bdff293894c706575` | MIT |

Other vendored shader, font and optional-platform terms remain in the notices
and adjacent license files. The fork preset disables VR, DisplayXR, Leia SR and
optional MSU-1 packaging. It does not download a soundtrack or initialize ROM
source submodules. Dependency pins are updated deliberately, not on each build.

## Local inputs and outputs

- The installed `Starfox-Assets.BIN` is a user-local input. Development builds
  may read it through `STARFOX_ASSET_BUNDLE`; never commit or upload it.
- The existing supported ROM is a local import input, not a repository asset.
- Saves, settings, captures, compiled binaries and generated bundles remain
  outside tracked source. Smoke tests use their own settings directory.
- Selected EX assembly references under ignored `local/ex-reference` are for
  inspection. No external mod code has been merged by this audit.
- Original music already present in the user's bundle is not a new soundtrack
  source. Tests run silently; remote soundtrack packaging stays disabled.

Before reusing a mod, record its exact revision, files, attribution, license,
engine compatibility and tests in the roadmap's candidate tracker.

## Vanilla SF2 runtime subset (2027-01-02)

Selected original MIT runtime source from `carl0srmz/arwing2` at
`f683ae57c05277aef1cd7e07ff30c3b6a4358a84` is now vendored under
`third_party/arwing2`. Its `UPSTREAM.json` pins 12 source/header files and the
license by SHA-256. The subset totals 132,496 bytes before fork documentation.
No asm/disassembly, generated game instructions, launcher, installer, game
resources, ROM or extracted assets were imported. The fork's interpreter tables
are empty and both recompilers are disabled for this first adapter check.
The standalone `tests/sf2-runtime` CMake project builds the isolated static
runtime and headless probe, not the desktop game or Android application.

The user's existing `F:/Roms/SNES/Star Fox 2.sfc` matches the upstream supported
SNES Classic release (1 MiB; SHA-1 `1135a2a6cb786ac7523e81dd553dc81aaa266f51`).
It is read directly without copying it or writing battery saves beside it.
Runtime integration evidence and remaining work are recorded in
[VANILLA-SF2-INTEGRATION.md](VANILLA-SF2-INTEGRATION.md).
