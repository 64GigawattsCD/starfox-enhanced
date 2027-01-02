# Optional cached radio speech

G07 remains open. Offline cache preparation, a bounded C++ decoder and a
presentation-only PCM mixer are implemented. They do not yet play speech in the
game or suppress native chatter. Original chatter remains unchanged.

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
             "file": "leader/formation.wav", "priority": 2}]
}
```

```text
python tools/campaign/speech_cache.py PROJECT.json MANIFEST.json NEW_CACHE.sfevoice
```

The compiler validates project dialogue IDs, unique profiles/clips, priorities
0–3, WAV layout/duration and paths contained in the manifest directory. It refuses
existing output files and reports dialogue without a clip. Up to 64 profiles and
512 clips fit within a 64 MiB total cache limit. It writes no ROM or soundtrack.

`SFEVOICE1` layout, little endian:

- Nine-byte magic, campaign ID as u16 byte length plus UTF-8 bytes.
- Three u32 values: campaign revision, asset manifest and base CRC32.
- u16 profile count; each profile has length-prefixed ID and description.
- u16 clip count; each clip has length-prefixed dialogue ID, exact subtitle text
  and profile ID, followed by u8 priority, u32 mono frame count and signed i16 PCM.
- Trailing CRC32 of preceding bytes for accidental corruption detection.

Profiles and clips are sorted by ID. Exact text and campaign identity prevent a
future loader from playing a stale line after an author edits its subtitles.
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
Host dialogue-edge integration, audible chatter suppression, speech generation,
selection UI and hardware acceptance remain to be implemented.
