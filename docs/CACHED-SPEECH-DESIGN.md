# Optional cached radio speech

G07 remains open. Offline cache preparation, a bounded C++ decoder and opt-in
desktop playback are implemented. Select a campaign and cache with
`--campaign PACK.sfcp --speech-cache CACHE.sfevoice --speech-volume 100`.
Omitting the cache retains native chatter. Optional offline radio treatment is
available; Android integration and real spoken-output acceptance remain open.

The desktop campaign library discovers a `.sfevoice` file beside an authored
`.sfcp` pack with the same filename stem. Its details page offers radio voice
selection and a separate speech-volume control. Original is the default, and the
choice applies to that launch (New Game or Continue); it is not a saved campaign
rule. Left/right changes the selected option, including volume in 10% steps.
Packs without a sidecar, built-in Original/EX and strategic packs keep the existing
menu. The runtime validates the chosen cache before gameplay. Explicit CLI cache
and volume options take precedence over menu choices.

## Offline preparation

Generate original synthetic character voices before gameplay, using energetic
radio delivery without requiring imitation of a specific actor. Keep profile
descriptions and generation receipts with the source audio. Normalize the result
to uncompressed 32 kHz signed 16-bit mono or stereo WAV, at most 30 seconds per
line. The compiler downmixes stereo with bounded integer averaging; it does not
contact a model, fetch audio, or generate music.

Manifest example, stored beside the referenced WAVs:

```json
{
  "format_version": 1,
  "profiles": [{"id": "leader", "description": "Original brisk radio voice"}],
  "clips": [{"dialogue": "formation-check", "profile": "leader",
             "file": "leader/formation.wav", "priority": 2,
             "treatment": "radio-v1"}]
}
```

```text
python tools/campaign/speech_cache.py PROJECT.json MANIFEST.json NEW_CACHE.sfevoice
```

The compiler validates project dialogue IDs, unique profiles/clips, priorities
0–3, WAV layout/duration and paths contained in the manifest directory. It refuses
existing output files and reports dialogue without a clip. Up to 64 profiles and
512 clips fit within a 64 MiB total cache limit. It writes no ROM or soundtrack.

Each clip may select `dry` (the default) or `radio-v1`. The latter uses fixed
integer filtering and soft peak limiting during compilation: a DC-blocking high
pass and two low-pass sections narrow the voice bandwidth. It adds no noise,
samples or gameplay processing, and preserves duration. Its coefficients are
versioned by name; future tuning must use another treatment name. Keep the source
WAV and manifest so the effect can be changed without generating the voice again.
Explicit `dry` and omitted treatment produce identical cache bytes.

Seven compiler tests pass in `speech-radio-tests.log`, covering silence, decay,
polarity, peak bounds, duration, rejected treatments and frequency response in
addition to the existing validation checks. `speech-radio/receipt.json` verifies
C++ decoder interoperability. Synthetic steady-state energy at 100 Hz and 8 kHz
is respectively 0.199 and 0.019 relative to a same-amplitude 1 kHz test signal.
These are processing checks, not spoken-word intelligibility or listening approval.

`SFEVOICE1` layout, little endian:

- Nine-byte magic, campaign ID as u16 byte length plus UTF-8 bytes.
- Three u32 values: campaign revision, asset manifest and base CRC32.
- u16 profile count; each profile has length-prefixed ID and description.
- u16 clip count; each clip has length-prefixed dialogue ID, exact subtitle text
  and profile ID, followed by u8 priority, u32 mono frame count and signed i16 PCM.
- Trailing CRC32 of preceding bytes for accidental corruption detection.

Profiles and clips are sorted by ID. Exact text and campaign identity prevent a
loader from playing a stale line after an author edits its subtitles.
The cache checksum is not an authentication mechanism.

## Runtime integration contract

1. Load and validate the entire optional cache before starting gameplay. Reject
   malformed data and foreign campaign identity. Missing/stale clips use native
   chatter; never wait for generation or disk I/O from a simulation tick.
2. Observe stable authored dialogue IDs and line activation edges. Preserve the
   existing subtitles, portrait timing and simulation state. Presentation FPS
   must not change the speech trigger or gameplay checksum.
3. Mix cached PCM with explicit speech volume and bounded saturation. Define
   priority/preemption and cancellation on scene changes, retries and load.
   Pausing must stop playback without advancing the speech cursor.
4. Suppress only the matched chatter command when replacement is available.
   The native dialogue routines also issue effect 0x64 to restore BGM attenuation;
   retain that control and unrelated effects. Validate port command ownership
   before enabling suppression. Current music/effect stems are separate, but
   there is no dedicated native speech stem.
   Do not discard the command from the authoritative effects SPC: the game waits
   for its port-3 acknowledgement before dispatching the next queued sound.
   `Spc700Audio::output_ports()` returns that effects-driver acknowledgement.
   Audible suppression must preserve it and the simulation's command sequence.
5. Expose original/cached speech selection and volume, retain original fallback,
   and validate both desktop and Android paths. Test silently with a dummy audio
   device, then separately validate real spoken output and radio readability.

`tests/campaign_speech_tests.py` covers deterministic compilation, exact text and
revision binding, canonical order, missing-line reports, stereo extrema,
unsupported/empty WAVs, duplicate references and path escape rejection. Its tiny
synthetic samples are never played.

`audio/speech_cache.hpp` now decodes bounded canonical caches with exact campaign
identity, checksum, profile references, subtitle text and PCM lengths. `SpeechPlayer`
mixes mono PCM into stereo with volume and saturation, freezes on pause, rejects
lower-priority interruptions, accepts equal/higher priority and cancels explicitly.
It performs no file/network access and mutates no simulation state. Cache storage
must outlive a player referencing its clips. Lookup with changed text returns no
clip, allowing the caller to retain native chatter.

All 27 baseline suites pass (`speech-decoder-tests.log`).
`speech-decoder/receipt.json` verifies a Python-compiled cache in the C++ decoder.
The C++ tests cover every truncated prefix, foreign revision, checksum mismatch,
trailing bytes, malformed text/profile/priority/frame count, pause, interruption,
volume, stereo clipping and cancellation. These are silent synthetic fixtures.
## Desktop playback

The host preloads the cache before gameplay and matches each clip to the patched
ROM's exact authored text. Missing or stale text retains native chatter. A line
starts once when its subtitle becomes visible; leaving the line cancels playback.
Pause freezes the PCM cursor. Loading a save cancels speech and leaves the loaded
line on native fallback until a subsequent line activation. Speech playback state
is deliberately absent from game checkpoints.

The native byte preceding the subtitle is a voice variant, not an SPC command.
The host observes the current speaker and shared `FRIENDS_SOUND` variant, then
indexes `FACESOUNDS` or `FACESOUNDS2` just as EX's opening routine does. These RAM
reads have no bus side effects. Only the currently composited dialogue channel
is eligible for replacement; simultaneous two-channel speech is not implemented.

An audible-only effects SPC is cloned on first replacement and receives filtered
voice commands. The authoritative effects SPC still receives every command and
owns all acknowledgements and serialized state. The audible clone persists after
the line so suppressed voice tails cannot reappear. Upload writes, pause controls
and effect `0x64` are retained. Without a replacement, no clone is allocated.
This adds one effects-emulator workload while cached speech is enabled; hardware
cost and real spoken output remain to be measured.

`tools/fork-speech-runtime.py` runs hidden, dummy-audio comparisons using a supplied
synthetic PCM fixture and existing co-op replay. It checks gameplay/save parity,
activation counts against a native reference, volume, chatter suppression and
exact stale-text fallback. Generate the independent reference with
`STARFOX_TEST_DIALOGUE_EDGES=1` when running `starfox_campaign_arena_check`;
pass its log to the runtime helper's `--dialogue-reference` option.
Synthetic PCM checks do not establish voice quality or hardware acceptance.

The 2027-01-01 desktop batch passed in `speech-desktop/final-runtime/receipt.json`.
Original, cached, muted-cache and stale-text runs each completed the two-player
native/arena route at tick 781, state `f395c16d97ed91a6`, with eight matching
checkpoints and byte-identical full saved state. The independent native probe
observed two activations (ticks 315 and 377), both matched by cached playback.
Muted cache output differs from native chatter, cached PCM differs from muted
output, and stale text preserves exact native audio across 811 blocks.
The fixture is only four PCM samples, not a spoken line. All 27 baseline suites,
the SPC shadow/oracle test and hidden Original/EX startup checks pass.
Earlier `runtime` and `binding-runtime` receipts retain diagnostic failures;
the final receipt supersedes them.

Desktop menu and continuation checks pass in `speech-selection/receipt.json`.
`tools/fork-speech-selection.py` launches through the library, checks default
native audio and a selected cache at 90% volume, then resumes a tick-333 save
during the first line. Continue skips that already-active speech and triggers the
next authored activation once; all five remaining replay checkpoints match.
The 30/60/120 FPS cached runs have identical gameplay traces and audio signatures.
The captured six-row details layout was visually inspected. All 27 baseline
suites pass in `speech-selection-baseline-tests.log`. This remains desktop-only
synthetic-PCM validation, not a listening or mobile acceptance result.
