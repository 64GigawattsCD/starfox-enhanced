# Fork setup validation — 2026-12-29

- Upstream source baseline: `05f76d782ce37485504f6a3fd09ddcb84b721d44`.
- Windows compiler: Visual Studio 2022, MSVC 19.44.35221.0, x64.
- `tools/fork-dev.ps1 -Action Check`: passed all three executables (timing/input/interpolation, bit-cast/save-state representation, IRQ palette).
- `tools/fork-dev.ps1 -Action Configure`: desktop runtime CMake configuration and generation succeeded, including SDL3 and pinned source dependencies.
- `cmake --list-presets`: fork-windows preset recognized.
- Ignore checks cover local ROM, generated asset BIN, saves, environment files and local CMake settings.
- Optional MSU-1 packaging is OFF. Git LFS content downloading is disabled in the development checkout; dist is excluded through sparse checkout.
- No new full runtime build, full game regression run or physical two-player playtest was performed during repository setup.

Compact local test receipt: `%USERPROFILE%\Documents\ChatGPT\Media\build\validation\starfox-fork\baseline\Testing\Temporary\LastTest.log`.
