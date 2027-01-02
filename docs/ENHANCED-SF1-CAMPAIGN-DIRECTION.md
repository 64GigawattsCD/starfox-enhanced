# Enhanced SF1 campaign direction

The owner's clarified product target is our own Enhanced SF1. The menu must
also offer Vanilla SF1, Vanilla SF2, and EX as separate choices, with the SF64
demake and new campaigns alongside them. Preserve vanilla rules and separate
progression. EX is not designated DLC; it remains its own menu option.

SF2 contributes mechanics, enemies, locations, vehicles and encounter ideas
that are adapted into proper authored rail stages comparable in ambition and
variety to SF1. This use as expansion material is distinct from offering Vanilla
SF2 itself. The Enhanced SF1 campaign should not reproduce SF2's repetitive
campaign loop. Existing custom strategic interception remains optional; a
faithful Vanilla SF2 menu option is nevertheless an explicit required target.

## Campaign and stage requirements

- Enhanced SF1 has a coherent progression and distinct authored missions,
  incorporating compatible EX capabilities and SF2-derived ideas where they
  improve the stage. Keep each menu choice separate in progression and save
  identity; do not merely relabel the current EX selection.
- Every production rail stage needs a deliberate approach, encounter escalation,
  readable navigation/set pieces, recovery space, secrets or meaningful route
  choices, and a staged climax/boss. Variety comes from authored geometry,
  objectives and enemy behavior, not repeating a short arena with different
  enemy counts or seed values.
- Adapt SF2 material into longer connected rail sequences: for example a
  defended approach into a carrier/fortress, a moving pursuit with rescue
  objectives, or a surface assault that opens access to an interior. These are
  design directions, not claims that such stages or source assets exist here.
- All-range combat, strategic pressure and dockable mech/tank/submarine bodies
  enrich authored stages at appropriate points. They are not a reason to replace
  rail stages with a campaign composed mostly of interchangeable arenas.
- The Arwing docks into and ejects from persistent bodies as described in
  [Dockable vehicles](DOCKABLE-VEHICLES-DESIGN.md). Aquas and Zoness additionally
  require upper Arwing/lower submarine paths with independent co-op transfers.
- Both pilots must contribute throughout rail encounters and bosses. Design
  readability, lane spacing, checkpoints and recovery around two players;
  single-player support must also meet each pack's declared player modes.

## Production gate

For each stage, keep an editable brief covering its identity, route role,
encounter timeline, set pieces, available vehicle bodies, objectives/secrets,
boss and failure/retry behavior. Produce real content in the shared authoring
format, then complete it with two players through both route outcomes where
applicable. Verify checkpoint continuation, timing/renderer parity, safe vehicle
transfers and no progression softlocks. Inspect captures and conduct human
handling/pacing review against the intended SF1 quality target before declaring
the stage production-complete. More generated variants or green unit tests do
not establish content variety or comparable stage quality.

## Current gap and priority

The current generated Sentry Relay and walker/interception prototypes are
integration evidence and reusable systems. They are not the requested Enhanced
SF1 campaign, nor proof of substantial SF2-derived rail content. Build on the
existing rail timeline, gate/route/objective and boss tools to author complete
stages; use the strategic prototype optionally. Preserve the separately tracked
SF64 demake, Vanilla SF1, Vanilla SF2, EX, randomizer, speech, timing, lighting
and mobile deployment requirements.

## Vanilla SF2 menu acceptance

A label alone is insufficient. Integrate a compatible SF2 runtime/content adapter
using authorized local game material, preserve vanilla mechanics and campaign
flow, and provide working launch, controls, save/continue and return-to-menu.
Keep its settings and saves isolated from SF1, EX and Enhanced SF1. Verify on
supported desktop/phone/TV targets. Audit the existing local SF2 assets and
runtime candidates before choosing an adapter; the current SF1/EX companion
does not establish SF2 availability. No downloadable game data is assumed.

Existing custom all-range/walker/interception prototypes are not Vanilla SF2
and must not be presented under that label. The Windows desktop SF2 host now
launches from the campaign library, reaches the original difficulty screen, persists isolated battery data and returns to
the library. See [integration evidence](VANILLA-SF2-INTEGRATION.md). Full
campaign/control acceptance and phone/TV integration remain open.
