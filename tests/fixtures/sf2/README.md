# Vanilla SF2 encounter replay

`space-encounter.inputs` contains controller masks only. Supply the supported
local SNES Classic SF2 ROM; no game data or saves are included here.

Run 12000 display frames. The sequence goes through Normal difficulty and the
native map, enters a four-target space encounter, steers/fires, and uses two
normal special items. The first item leaves one target and awards 300 points;
the second finishes the encounter. The inspected final frame is the clear-time
screen. This is a space encounter, not an Eladard planet/base/boss clear.

Reference session output at frame 12000: original master clock **4289133236**,
visible 256x224 ARGB video CRC **dd10c2ca**. A checkpoint at **10484** is during
controllable combat, before steering/fire and item use. Use the raw diagnostic
probe's optional checkpoint-frame argument to replay those final 1516 frames.
The snapshot stays private in memory; this does not expose a production save API.

Desktop reproduction:

```
python tools/fork-sf2-runtime.py --exe EXISTING_DESKTOP_EXE --rom EXISTING_ROM --output FRESH_OUTPUT --script tests/fixtures/sf2/space-encounter.inputs --frames 12000
```

The harness checks menu launch/return, isolated battery output and a paced
reopen. Compare its logged clock/video CRC with the reference above and inspect
the final capture when assessing encounter-clear coverage. Its general `passed`
field alone is not an assertion that an arbitrary input script clears a stage.

The earlier map-only scripts selected a nearby travel point. Highlighting a
planet name was insufficient evidence of entering it. The successful sequence
moves the cursor upward another eight display frames before confirming travel.
[Nintendo's map controls](https://www.nintendo.co.jp/clvs/manuals/starfox2/html/USen/operation.html)
also document cancellation with X/Y, which stops the strategy clock during
navigation. Battle controls and objectives are described in the
[official combat manual](https://www.nintendo.co.jp/clvs/manuals/starfox2/html/USen/combat.html).
