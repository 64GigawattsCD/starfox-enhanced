# Android fork deployment

The phone and TCL TV need different native packages: `arm64-v8a` and
`armeabi-v7a`, respectively. The default Gradle ABI remains ARM64. Select the
TV ABI with `-PstarfoxAbi=armeabi-v7a`; unsupported values fail configuration.
Both builds use application ID `com.starfox.enhanced`. The activity is exposed
to both the normal Android launcher and the TV launcher.

## Reusing an installed toolchain

The app accepts these optional Gradle properties, leaving CI defaults intact:

| Property | Purpose |
| --- | --- |
| `starfoxAbi` | One of `arm64-v8a` or `armeabi-v7a` |
| `starfoxNdkPath` | Existing NDK directory; otherwise use the pinned NDK version |
| `starfoxCmakeVersion` | Installed CMake version, with `cmake.dir` in local.properties |
| `starfoxSdlAar` | Existing verified SDL3 AAR |
| `starfoxBuildDir` | App packaging output directory |
| `starfoxNativeBuildDir` | Native CMake staging directory |

Quest is configured for explicit `:quest` tasks, or with
`-PstarfoxIncludeQuest=true` for IDE use. Ordinary builds do not install its NDK.

Use `--project-cache-dir` and `GRADLE_USER_HOME` to keep new Gradle scratch in
the same validation directory. Build architectures sequentially. The SDL
archive URL and checksum remain pinned in `tools/build_android.sh`.

Validate each APK with `tools/check_android_package.py --abi ABI --source-root
REPO APK`. Validation requires all three native libraries to match the selected
ELF architecture, checks embedded backdrops and rejects private ROM/BIN/signing
files, system stubs and unexpected ABIs. Every load segment must support 16 KiB
pages on ARM64, or 4 KiB on ARMv7. This is package validation, not proof
of gameplay on the device.

## Device acceptance

Normal Android campaign selection/import is tracked in
[Android campaign library](ANDROID-CAMPAIGN-LIBRARY.md). Installed build 23
contains the prototype mechanics but does not expose the desktop library menu.

Recheck the authorized ADB serial, model, ABI, storage and existing package
before installing. Update in place; preserve settings and saves. Import only
the user's local asset bundle through the app's supported storage. Keep TV
on-screen buttons off in saved settings. Test silently, inspect startup and a
two-player stage/boss run, and record the APK hash, source commit, device and
observed result. Physical-controller acceptance remains a separate check.

## Verified deployment, 2027-01-01

Both debug APKs are installed with the existing local asset bundle, verified
byte-for-byte after transfer. The TV's Leanback launcher activity resolves.

| Device | ABI | APK SHA-256 |
| --- | --- | --- |
| Samsung SM-S948U | arm64-v8a | `ecf537f40ff1248e14c2ae6d61817f068f19c308d400f3fac0e14d662983659c` |
| TCL G10 | armeabi-v7a | `d4c3c36700cc539d6446a855149cce8b50937226ca5616984d335db3ba1a4888` |

The initial phone build triggered an ELF-alignment complaint: its main library
used 4 KiB segments while SDL and libc++ already used 16 KiB. The replacement
explicitly links ARM64 with 16 KiB maximum/common page size. All three libraries
pass the new segment check, and Android's `zipalign -c -P 16 4` passes. The phone
currently reports 4 KiB kernel pages; native 16 KiB hardware execution is not
claimed. The eight package-test cases cover architecture and alignment failures.

Authoritative local receipts under the Android validation directory:

- `phone-gameplay-final/receipt.json` and `tv-gameplay-final/receipt.json`:
  Original and EX, 240 preroll ticks and 120 presented frames, software renderer,
  silent audio. Captures are nonblank and identical across devices.
- `phone-software-final/receipt.json` and `tv-software-final/receipt.json`:
  use the **arena case** for the programmed two-player sentry. Earlier short
  startup cases captured the initial black frame and are superseded above.
  Both pilots clear at tick 180 with 180/180 damage and 76/64 health. The final
  tick-240 save and split-screen capture exactly match desktop.
- `device-presets.json`: software renderer, 60 FPS presentation on phone and
  30 FPS on TV; phone touch controls on, TV touch controls off. Normal audio
  volumes remain at 100; test audio used SDL's dummy driver.

`tools/fork-android-runtime.py` provisions the authorized local bundle into an
installed debug app, verifies the transfer, rejects blank smoke captures and
compares the arena save against the desktop receipt. Use `adb push` for uploads;
stdin-based transfers truncated binary data on this host. Runtime overrides
require uppercase `SOFTWARE`; lowercase is ignored by the native launcher.
Finite arena validation uses `--hidden` to avoid focus-change pause input.
Unlock the phone before tests. Test configuration is removed afterward.

These receipts establish software startup and deterministic automated co-op,
not physical-controller play, full native campaign routes, sustained performance
or GPU/lighting acceptance. The TV GPU path remains unvalidated.

The user approved a temporary 5 GiB scratch cap for current Android builds, with at least
20 GiB free on C:. The repository's usual scratch limit remains 1 GiB after this
deployment work. Regenerable desktop DXR headers and completed mobile embedding
sources/intermediates were pruned to bring retained scratch under the temporary cap.

## Phone build 23

The ARM64 phone update is installed in place with settings preserved. It includes
the current campaign/strategy implementation and opt-in owned touch panels.
The full Gradle build passed; package inspection found all 38 expected backdrops
and three current feature markers. Every ELF load segment and APK ZIP alignment
passes the 16 KiB checks. APK SHA-256:
`f3422c51b43f0fa9859956e97970d8bd37fe557e4ac04801fd8e20a04171599b`.

Local receipts are `android/phone-build-23.log`, `phone-package-23.log`,
`phone-before-23.json` and `phone-install-23.json`. The pre/post settings checksum
is identical. The app was not foregrounded before the update and was not launched
afterward: phone runtime checks remain deferred at the user's request. The retained
artifact is `android/StarFoxEnhanced-phone-arm64-v23.apk`; the earlier phone APK
is also retained. This does not update the TV or establish new device gameplay
acceptance.

## TV build 23

The ARMv7 TV update is installed in place, with the exact settings checksum
preserved and touch controls still disabled. The full build passed in 8m30s;
package validation found all 38 backdrops and three current feature markers.
ELF and ZIP alignment checks pass. APK SHA-256:
`81096c6d418dd9db84236fdaa367e8c0fecb7f3bfc9c2b55e71eafa13f51a7f2`.

Local receipts are `android/tv-build-23.log`, `tv-package-23.log`,
`tv-before-23.json` and `tv-install-23.json`. The retained artifact is
`android/StarFoxEnhanced-tv-armv7-v23.apk`. YouTube was foregrounded, so the
update did not launch Star Fox or perform on-screen runtime checks. The earlier
version-21 runtime receipts remain historical evidence, not build-23 acceptance.

The device runner now accepts `--lock-on --ship-classes` with
`--arena-preset shields --arena-ticks 400` to compare the current guided-shot,
Interceptor/Sentinel encounter against `lock-on-runtime/software-60.sfe` and
its image, using `lock-on-runtime/lock.inputs`. This device batch remains pending.

Debug APKs optionally read `files/starfox-validation.json` inside their private
sandbox. It contains `arguments` (an array of native command-line arguments)
and `environment` (string values for `STARFOX_*`, `SDL_AUDIO_DRIVER` or
`SDL_AUDIODRIVER`). It is limited to 64 KiB and 64 arguments. Provision it using
authorized ADB `run-as`, then remove it before normal launch. Release APKs
ignore the file, and exported activity Intent extras cannot configure it.
This permits silent startup and deterministic replay tests without embedding
test inputs or private assets in distributable packages.

## Phone and TV build 24

Version 24 is installed in place on the ARM64 phone and ARMv7 TV. It packages
campaign-library touch navigation, validated native/strategic pack import,
strategic touch-pilot ownership, Android library entry and per-campaign device
preference seeding. Both full Gradle builds passed. Package checks verified all
38 backdrops, four current feature markers, ELF segment alignment and 16 KiB ZIP
alignment. Existing device settings remained byte-identical after installation.

The reusable `tools/fork-android-install.py` checks package/version, target product,
ABI, free space and foreground state before updating. It backs up existing
settings, rejects redundant updates/downgrades, verifies the resulting version
and settings, and writes a receipt. It never launches the app.

Receipts under the validation root:
- `android/phone-build-24.log` and `android/phone-install-24/receipt.json`
- `android/tv-build-24.log` and `android/tv-install-24/receipt.json`

Retained APKs are `android/StarFoxEnhanced-phone-arm64-v24.apk` (SHA-256
`bd879f60f13e538f774166ecadbc22070d553c1594a248f25b00c2694dcda1b3`)
and `android/StarFoxEnhanced-tv-armv7-v24.apk` (SHA-256
`091cb2845723a1693319222dbbbfb83ec3eab4f4adc684018864d484597df106`).
Phone runtime remains deferred at the owner's request; YouTube was foregrounded
on the TV. Neither game was launched. Native document-provider selection, window
lifecycle and on-device campaign save/settings round trips remain unverified.
Post-deployment scratch totals 4.159 GiB including the separate SDK34 footprint,
within the approved temporary 5 GiB cap; C: has 34.28 GiB free.

## Phone and TV build 25

Version 25 is installed on both devices, adding validated speech-sidecar import,
SFECPK14 player-briefing packs and the paginated campaign-library briefing viewer.
Both architecture builds passed. Package validation found all 38 backdrops and
four current feature markers, and ELF/ZIP alignment checks passed. Background
installation preserved each device's exact pregame settings bytes. TV touch
controls remain off. YouTube was active on the TV; the phone's runtime tests
remain user-deferred. Neither Star Fox app was launched.

Receipts: `android/phone-build-25.log`, `android/tv-build-25.log`,
`android/phone-install-25/receipt.json` and `android/tv-install-25/receipt.json`.
The TV native refresh log is separately retained as `tv-native-refresh-25.log`;
the subsequent packaging log records the version-25 build.

Retained artifacts and SHA-256:
- `android/StarFoxEnhanced-phone-arm64-v25.apk`:
  `09488d7e5b2c66492afdc1422b37aa64405e851ddec978bc032c5d826b1cfdd0`
- `android/StarFoxEnhanced-tv-armv7-v25.apk`:
  `76c85716e04ae689ddb1c9d7b2daa9a8ab7af9ef6df4d204b3e7931a22050018`

This supersedes version-24 format incompatibility notes: the new packages contain
the briefing decoder and viewer. Native Android document-provider selection,
window lifecycle and on-device campaign/settings/save round trips still need
runtime acceptance. No generated speech audio or authored campaign pack is
bundled by this update. Final scratch usage is 4.397 GiB including SDK34, below
the approved temporary 5 GiB cap; C: has 34.00 GiB free.

## Playable relay provisioned on both devices

The tested Sentry Relay pack with six player briefings is now present in both
version-25 libraries as `pack-ex-sentry-relay-revision-1.sfcp` (3,472 bytes,
SHA-256 `c915d11a19e3ed04de6c89de7664cb69cd7998338329046fc150936308891328`).
Both libraries were absent before provisioning, and both Star Fox processes
were stopped. The pack was recompiled from its validated project and compared
byte-for-byte before transfer, then verified after installation. Settings remain
byte-identical. Original and EX remain library choices alongside Sentry Relay.
The relay requires two players; it is the short tested encounter campaign, not
completion of the full generated-campaign goal.

`tools/fork-android-campaign-install.py` supports this initial empty-library
provisioning only. It checks the device product and installed version, refuses a
running game or nonempty library, stages verified bytes and uses Toybox's
no-clobber file rename. Unique transfer files are removed afterward. It never
launches the game or writes settings/checkpoints. The initial TV hard-link attempt
was unsupported and left no installed pack or transfer files; the final rename
receipt supersedes it. A repeat attempt against the populated TV library was
rejected before mutation, as intended.

Receipts: `android/tv-relay-install-25-final/receipt.json`,
`android/phone-relay-install-25/receipt.json`, and the expected refusal in
`android/tv-relay-existing-25/receipt.json`. On-device library/gameplay tests remain
deferred; provisioning does not establish Android runtime acceptance or exercise
the native document picker.
