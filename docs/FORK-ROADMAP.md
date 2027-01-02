# Star Fox fork: goals and existing-mod tracker

Direction updated: 2027-01-02. Enhanced SF1 is the main campaign target; Vanilla SF1, Vanilla SF2 and EX must remain separate menu choices, and SF2 material feeds substantial authored rail stages. See [campaign direction](ENHANCED-SF1-CAMPAIGN-DIRECTION.md). Full-route and human co-op acceptance remain pending.

2027-01-01 Android milestone: ARM64 phone and ARMv7 TCL TV builds are installed.
Original/EX software captures and the programmed two-player sentry replay pass
on both devices, with desktop-identical arena saves/images. The phone's reported
ELF alignment issue is corrected and checked during packaging. See
[deployment receipts and remaining hardware gates](ANDROID-FORK-DEPLOYMENT.md).

## Located project

- Installed port: `E:\NativePorts\StarFoxSNES`; executable: `game\starfox_pc.exe`.
- Local setup records Star Fox Enhanced v0.0.9, release commit `2c3655e79c429bdec48651ce30957de8052cf69d`.
- The installed folder has release binaries, upstream documentation and selected `.reference.cpp/.hpp` files. The development fork is now at `E:\dev\starfox-enhanced`, with origin https://github.com/64GigawattsCD/starfox-enhanced and upstream https://github.com/kandowontu2/starfox-enhanced. Initial source baseline: `05f76d782ce37485504f6a3fd09ddcb84b721d44`.
- Existing backup/customization records: `E:\NativePorts\Customizations\star-fox`.
- Separate SF64 installation: `E:\StarShip`. Do not confuse that engine with the SNES port.
- Existing setup receipts cover Original intro/gameplay smoke tests, not a whole campaign or physical-controller co-op.

## Direction

Use Star Fox Enhanced as the base for our own Enhanced SF1 main campaign. Offer Vanilla SF1, Vanilla SF2 and EX as distinct menu options, and retain the SF64 demake and new campaigns as separately selectable content. Adapt SF2 mechanics and content into substantial, varied SF1-quality rail stages; its repetitive standalone campaign loop is not the main target. Custom strategic interception remains optional; faithful Vanilla SF2 launch/play/save is a separate requirement. See [Enhanced SF1 direction](ENHANCED-SF1-CAMPAIGN-DIRECTION.md).

Assume PC first, SNES visual style, and local two-player co-op first. Online play is a separate extension. These are planning defaults, not final restrictions. SNES-style appearance does not require running the finished fork on real SNES hardware.

## Goal list

| ID | Want | Existing coverage | Work remaining / completion gate |
|---|---|---|---|
| G01 | 2P co-op | EX source has separate human ships, weapons, health, lives and respawn; port routes controller + keyboard input. [Native/desktop stage clear and hotplug validation](EX-COOP-AUDIT.md). Whole-route and other-campaign passes remain pending. | Verify two independently controlled ships, then make co-op work in each supported campaign. Decide camera, player death/respawn, checkpoints, shared resources, score and boss targeting. Complete one full route with two people. |
| G02 | Original and enhanced campaign | Original and EX already ship in Enhanced. The [Vanilla SF2 desktop host](VANILLA-SF2-INTEGRATION.md) launches from the library, clears a native four-target space encounter with matching desktop/module state, saves isolated battery data and returns to the library. Full campaign and mobile acceptance remain open. | Preserve Original rules; author our Enhanced SF1 main campaign with explicit gameplay changes and substantial SF2-derived rail stages. Separate saves/progression; Vanilla SF1, Vanilla SF2 and EX must each be playable menu choices, with a real SF2 runtime adapter. |
| G03 | SF64 campaign demade in SNES style | No ready-to-integrate complete SNES-style SF64 campaign verified in this research. SF64-style HUD mod is a useful visual reference. | Start with Corneria, a boss and alternate exit. Then implement route graph, all-range battles, Star Wolf encounters, dockable Landmaster and Blue-Marine-style bodies with Arwing ejection ([vehicle design](DOCKABLE-VEHICLES-DESIGN.md)), endings and stage-specific objectives. Track every stage individually. |
| G04 | SF2 mechanics | [Authored dockable mech/tank arenas](DOCKABLE-VEHICLES-DESIGN.md) now pass a desktop native-stage-to-boss route, checkpoint continuation and editor roundtrips; mobile and production-stage acceptance remain open. Fork prototypes also cover all-range, walkers/interiors, authored strategic interception, [independent ship handling classes](ARENA-SHIP-CLASSES.md), [independent lock-on](ARENA-LOCK-ON.md) and [owned reserve wingmen](INTERCEPTION-WINGMEN.md), including editor and checkpoint integration. Project Arwing 2 remains a separate SF2 recompilation, not a plug-in; character mods are partial references. | Replace production walker transformation with an Arwing docking into and ejecting from a separate mech ([vehicle design](DOCKABLE-VEHICLES-DESIGN.md)). Integrate SF2 content/mechanics into substantial authored SF1-quality rail stages. Add mobile lock-on and appropriate crew controls; strategic interception remains an optional mode. Human handling/balance review remains pending. |
| G05 | Robust level editing | SFView provides source/asset inspection and map visualization; UltraStarFox-related tools are relevant. Full modern authoring coverage is unverified. | Deliver placement, paths/timeline, triggers, objectives, dialogue, route links and boss-phase authoring; undo/redo, validation, save/load, preview launch and useful errors. Prove an edited stage round-trips without losing unsupported commands. |
| G06 | Randomizer options | The fork's offline variation tool records seed/version/options and varies authored placements, path waits, existing route outcomes, explicit enemy-pool choices and budgeted arena boss programs, including opt-in deterministic patrols and independently damageable shield parts. One generated two-pair stage clears with matching software/GPU co-op traces. EX source hooks and external candidates remain separate [audit leads](MOD-CANDIDATE-AUDIT.md). | Expand enemy/boss variety, independent pickup selection, measured difficulty calibration and broad seed playability; validate generated routes and saves across supported campaigns. Existing graph permutation is not new-level generation. |
| G07 | Optional AI speech with SF64-like delivery | [Offline caches, optional radio treatment, desktop playback and campaign-menu selection](CACHED-SPEECH-DESIGN.md) bind PCM to exact authored subtitles. Silent native replay checks prove selective chatter suppression, volume, stale-text fallback, mid-line Continue and unchanged gameplay/save bytes. 30/60/120 FPS audio matches. | Complete original voice profiles, mobile integration and real spoken-output acceptance. Expand interruption and simultaneous-channel checks. Use original synthetic character voices with energetic radio delivery; exact actor imitation is not needed. Generation must never block simulation. |
| G08 | Synthesize a whole new campaign, complete with bosses | EX and other authored campaigns demonstrate custom content; no end-to-end campaign generator verified. | Generate a campaign graph and mission briefs into the same editable format as G05. Compose tested encounter templates; create bosses from explicit phase/state-machine templates, weak points and telegraphed attacks. Validate paths, objectives, checkpoints and boss reachability. Require human playtest before calling a campaign complete. |
| G09 | Unlocked frame rate and frame-rate-independent physics | Enhanced separates fixed gameplay from interpolated presentation; documented selectable render rates reach 480 FPS. | Verify current cap and add true uncapped/VRR presentation if missing. Preserve deterministic simulation; render FPS must not alter movement, collision, firing, boss timers or RNG. A higher physics tick rate is a separate gameplay change, not a prerequisite. |
| G10 | Fancy lighting where supported | Enhanced already exposes lighting, bloom and optional hardware ray-traced shadows with fallback. | Reuse existing rendering features. Add capability-based presets and per-pack light/material metadata where needed. Test retro/off fallback, visual readability and performance; effects must not change gameplay state. |

## Existing mods and projects to track

Status vocabulary: **installed/documented**, **external candidate**, **reference only**, **not found**. Move to **validated** only with a concrete test receipt. Before importing code, record its commit/tag, license and attribution, engine compatibility, and the actual files being reused. A publicly visible project is not automatically merge-compatible.

| Project | Relevant goals | Integration assessment | Evidence |
|---|---|---|---|
| Star Fox Enhanced / embedded Star Fox EX 1.11.03 | G01, G02, G09, G10 | Installed/documented foundation. Keep its native C++/65C816 boundary in mind when planning new actors and mechanics. | [Repository](https://github.com/kandowontu2/starfox-enhanced), [v0.0.9](https://github.com/kandowontu2/starfox-enhanced/releases/tag/v0.0.9), local UPSTREAM-SETTINGS.md and SETUP-NOTES.md |
| Star Fox EX | G01, G02, G08 | Existing alternate content and mechanics; inventory exactly what its two-player mode supports before extending Original. | [Contributor portfolio](https://sunlitspace542.github.io/romhacks.html), [port controls](https://github.com/kandowontu2/starfox-enhanced/blob/main/docs/SETTINGS-AND-CONTROLS.md) |
| SFView / StarfoxView | G05 | Inspection reference. Unknown map commands are retained on import; no verified authoring/export round-trip or repository-level license found at the inspected pin. | [Pinned audit](MOD-CANDIDATE-AUDIT.md), [source](https://github.com/JDrocks450/StarfoxView) |
| Kando's Star Fox Randomizer | G06 | External candidate; published v1.2 attachment. Inspect patch/source availability and behavior before choosing an integration approach. | [Author release](https://www.patreon.com/Kandowontu/posts/star-fox-92309645) |
| Peppy's Tool | G06, G08 | Research lead for randomized level construction. Compatibility, source availability and licensing not checked. | [Resource listing](https://sites.google.com/site/gamerandomizers/snes/starfox) |
| Project Arwing 2 | G02, G04 | Selected MIT runtime source now powers a headless Vanilla SF2 boot/menu/checkpoint probe. Disassembly and game data are excluded. Host integration remains open; there is no drop-in mechanics API. | [Pinned audit](MOD-CANDIDATE-AUDIT.md), [repository](https://github.com/carl0srmz/arwing2) |
| Miyu and Fay in Star Fox; SF2 Improvement Patch | G04 | Partial character/gameplay references. Neither establishes walker/strategy-map integration in Enhanced. | [Author portfolio](https://sunlitspace542.github.io/romhacks.html) |
| Star Fox 64 Style HUD | G03 | Visual reference or candidate adaptation; does not provide the SF64 campaign. | [Author portfolio](https://sunlitspace542.github.io/romhacks.html) |
| Star Fox CD; The Next Generation | G05, G08 | Author lists custom-campaign projects in development. Track tools and techniques, not promised finished content. | [Author portfolio](https://sunlitspace542.github.io/romhacks.html) |
| Starship Co-op | G01 | SF64-engine reference for co-op behavior/networking, not directly mergeable into the SNES engine. Author labels it pre-alpha; no downloadable release. | [Repository and testing caveats](https://github.com/Clodmony/starship-coop) |

Absence means no suitable implementation was verified in this research, not proof that none exists. No third-party mods were installed or imported during planning.

## Build order

### M0 — Establish the fork and baseline

- [x] Create the source fork/check-out with upstream tracking. Based on upstream main, including the newer Vulkan hard-route fix; installed v0.0.9 remains the comparison build.
- [x] Record upstream/local commit, licenses and asset/tool boundaries; keep generated user assets out of source control. See [dependency inventory](FORK-DEPENDENCIES.md); binary release licensing remains a separate release task.
- [x] Reproduce Original and EX launch from source. MSVC Release, hidden/silent software renderer: both exited 0 with valid gameplay captures. Optional music packaging and legacy D3D11 effect acceleration were OFF; SDL GPU/DXR compilation remained enabled.
- [x] Audit EX 2P, timing and renderer features against G01/G09/G10; tested scope and remaining limits are recorded in FORK-RUNTIME-VALIDATION.md.

### M1 — Two-player playable slice

- [x] Automated two-human-mode EX LEVEL1_1 and boss clear, with separate health/lives and native respawn rules documented. Human whole-route acceptance remains open in G01.
- [x] Identical recorded inputs at 30/60/120/240 FPS; native pause/resume and delayed-presentation replay also matched.
- [x] Full desktop software/Vulkan and effects-off/on clears matched all 59 checkpoints. Virtual P1/P2 disconnect/reconnect tests passed.

### M2 — Content tools and campaign packs

Implementation direction: [campaign tools design](CAMPAIGN-TOOLS-DESIGN.md).

Implemented tools: [native placement, authored paths, encounters, boss objectives and radio dialogue](CAMPAIGN-PROJECT-FORMAT.md).
No-op and edited packs pass EX co-op stage replays. Bounded authored encounters
and native boss objectives also clear; custom radio packs match software/GPU
traces with localized UI. Authored EX routes now execute across mission handoffs,
with route-aware saves and native P2 respawn. Declared player counts now reach
the production launch path and editor; a two-visit boss route is validated;
the desktop campaign library now selects built-ins/packs with New/Continue,
player modes and isolated data. Original launch parity and native EX checkpoint
resume are verified. A distinct LEVEL1_1/LEVEL2_1 route now clears with two players on software/GPU;
input-selected native boss continuations also clear on software/GPU. Authored
conditional special exits now select different next-mission nodes in the same
pack and both routes clear in native and software/GPU replay. A custom single-actor
path boss now has tested attack phases, native damage/death signaling and a serial
objective and native HUD health meter, with software/GPU agreement and mid-fight
state restoration. A paired-component adapter now adds two independently
damageable actors, a shared aggregate meter and a both-dead objective, with
software/GPU agreement and restoration after one component is removed. Two
consecutive pairs also clear with fresh objectives and matching renderer/timing
replays. Enhanced
Original content, parented boss weak points, arbitrary native boss completion
and full authoring coverage remain open.
Typed step drafts now add, reorder, delete and rename path/encounter commands
with reference updates and atomic undo. A boss edited through these controls
clears in native and software/GPU co-op replay. Program creation and metadata
now have typed draft controls, including atomic actor retargeting; recreated
content compiles byte-identically to that tested boss reference. Mission/exit
drafts now preserve source records and update route/encounter references on
rename; both branches of the edited outcome campaign match prior native co-op
replays. The JSON dialogs remain optional bulk editors. These controls do not
close the full authoring gate or the remaining campaign-production work.

- [x] Define version-1 campaign/mission projects and a checked native-map patch adapter. Single-mission previews and a two-visit native route are verified; broader host-encounter adapters remain in the tasks below.
- [ ] Record stable IDs for actors, dialogue, assets, triggers and bosses. Declare required mechanics per pack.
- [x] Evaluate SFView round-trip support; prototype a single editable level with spawn, path, trigger, dialogue and boss phase. The [pinned audit](MOD-CANDIDATE-AUDIT.md) retains SFView as an inspection reference; the fork's [reproducible example](../examples/campaign/README.md) preserves imported records and passes edited native/software/GPU co-op replay. This is the prototype gate, not full G05 acceptance.
- [ ] Provide distinct playable Vanilla SF1, Vanilla SF2, EX and Enhanced SF1 menu choices with isolated configuration/progression. Integrate and verify a faithful SF2 runtime; prototypes do not count. Add content validation and preview launching.

### M3 — Mechanics and SF64 demake slice

The [all-range design and integration plan](ALL-RANGE-DESIGN.md) now has an
experimental deterministic two-pilot movement core connected to an opt-in
sentry campaign arena. Independent software chase views now render native EX ship
models from shared world state in an opt-in desktop prototype with two-player
controls, owned fire, health/respawns and an original sentry encounter. Both
pilots damage and clear the sentry in runtime replays. Input-only software
replays also show each pilot dying and rejoining while its partner stays active;
retry reproduces a fresh encounter. Optional GPU geometry now matches software
combat and lifecycle captures through independent scenes. GPU composition
still uses readback. Versioned desktop checkpoints now preserve both pilots,
combat and respawn countdowns with deterministic continuation. Version-7 packs
now connect native stages and sentry arena missions in the desktop campaign,
with split views, campaign-owned saves and matching checkpoint continuation.
Campaign arena geometry uses software rendering under either window backend.
Typed mission controls now create/connect sentry arenas, preserve kinds in bulk
JSON, and apply required player modes/dependencies with undo. The editor recreates
the tested mixed-route pack exactly.
Lighting, physical-controller validation and broader arena authoring remain open.

Independent walker transformation now runs in the arena: landing/takeoff,
ground forward/reverse motion, turning, dash, stationary aiming and preserved
combat ownership. Version-2 arena saves retain vehicle mode and transform edges.
Two ground pilots defeat the sentry with matching software/GPU and
30/60/120/240-FPS replays, pause/stalls and mid-fight resume. The mixed campaign
also clears through both desktop backends. Flat-floor geometry and diagnostic
walker art remain prototype limitations. Natural walker deaths now preserve the
live partner and return either slot to flight after 60 ticks, with identical
checkpoint continuation and software captures. The original walker now has
deterministic leg/foot motion, independent gun elevation and distinct P1/P2
accents; moving software/GPU frames and checkpoint continuation match.
A terrain preview now integrates deterministic triangular heights with landing,
walking, takeoff, flight and chase-camera clearance, plus version-3 saves.
Two independent walkers match across software/GPU rendering, frame rates and
checkpoint resume. Terrain combat now clips shots at hills, raises the sentry
and respawn points, and preserves the grid through saves/retry. Both walkers
clear with matching runtime traces, and either slot naturally dies/rejoins with
checkpoint continuation. Version-8 packs now carry authored mission terrain,
with a typed height grid, atomic undo, bulk-JSON preservation and checked
campaign saves. A native-to-terrain-walker route clears through the runtime.
Arena presentation now interpolates pilots, walker geometry and continuing shots
without changing simulation/save data. Fractional frames match across software/GPU,
30/60/120/240 FPS, pause/stalls and checkpoint resume; terrain and campaign traces
retain their previous results. GPU geometry now also passes both natural walker
deaths/respawns on raised terrain, with matching software final saves and images.
Flight-to-walker presentation now folds/retracts the ship shell and deploys the
walker chassis/legs, with matching software/GPU and checkpoint continuation.
Normal mode boundaries now smoothly blend pose, camera and deployment, and
native animation-frame vertices correctly retract with the flight shell.
Stationary turning now animates independent counter-stepping feet, with matched
software/GPU captures, four presentation rates, pause and checkpoint continuation.
Broader interior designs and physical handling acceptance remain open. The [interior integration plan](WALKER-INTERIOR-DESIGN.md) now has
tested solid-box sweeps and bounded wall-sliding response for low entrances,
walls and ceilings. Pilot movement and version-4 flight saves now retain the
layout, independent sliding and vertical transformation clearance. Headless
combat now clips shots at walls/terrain, validates entry/respawn sites and
preserves version-4 combat checkpoints. The shared scene now prepares solid
surfaces and retracts obstructed chase cameras, with diagnostic views inspected.
Pilot interpolation now follows validated collision paths, including ground
clearance and transformation boundaries. A standalone two-entrance walker room
now clears with both players, matching software/GPU and saved continuation.
Natural death/respawn and retry preserve player slots and layout. Authored
campaign/editor integration now passes the checks recorded below; human handling
acceptance remains pending.

- [ ] Implement/test independent core-Arwing flight, docking into separate mech bodies and ejection/redocking for both players. The earlier folding-walker prototype does not complete this expanded requirement.
  The campaign simulation owns arena missions and passes headless
  routing/checkpoint/native-handoff checks. An authored native-to-sentry route
  clears with two players in both desktop window backends and after checkpoint
  resume. The fixed sentry adapter does not close the full mechanics item.
- [ ] Build SF64 Corneria in the SNES visual style with one boss and route branch.
  The [Corneria slice contract](SF64-CORNERIA-SLICE.md) now maps the rescue, seven-arch and two-boss requirements. A deterministic ordered flight-gate component passes targeted tests; native integration, content and full slice acceptance remain open.
- [ ] Establish dockable tank and submarine body adapters with Arwing ejection, mixed co-op vehicles and matching stage content before committing the whole SF64 stage list.
- [ ] Author both Aquas and Zoness with a lower submarine route and upper Arwing route; submarine ejection transfers that pilot upward. Support mixed-layer co-op, return docking, linked progression, safe transfers and recovery from losing all sub bodies.
- [ ] Optional mode: develop strategic interception and time pressure separately from the Enhanced SF1 rail campaign.
  The [strategic interception foundation](STRATEGIC-INTERCEPTION-DESIGN.md) now
  has a tested deterministic shared-fleet simulation with timed threats, travel,
  concurrent home impacts during encounters, retreat and scenario-owned snapshots.
  The session adapter now drives real two-player arena encounters with shared
  time pressure, clear/defeat routing and complete in-memory snapshots.
  A versioned combined checkpoint codec now preserves strategy and combat;
  the opt-in `--interception` desktop prototype now has map target selection,
  split-screen fights, continuing home pressure and CLI save/load. Its two-boss
  route matches at 30/60/120 FPS and after a fresh-process resume. Authored scenarios
  now have a graphical schedule/preset editor, validated packs, library selection
  and isolated automatic checkpoints/Continue; the menu-level resumed clear is
  byte-identical. Native-stage encounters, mobile controls, broader scenario design
  and human acceptance remain open for this optional mode; it is not the main Enhanced SF1 content gate.



Authored walker interiors now flow through mission projects, SFECPK09 packs,
Routes editor solid controls and campaign save validation. The native-stage →
two-player room route clears at tick 860 and completes at 861 (damage 130/110).
Hidden software/GPU-window runs match state e9110d8d95717633; checkpoint resume
and fight captures match. Campaign arenas still use software geometry inside
either window backend. The full desktop build, all 21 baseline suites and hidden
editor round-trip/undo checks pass. Existing flat/terrain pack bytes are unchanged.
See [walker integration evidence](WALKER-INTERIOR-DESIGN.md#authored-campaign-interiors)
for receipts and remaining human handling/full-campaign gates.



The [arena boss-program foundation](ARENA-BOSS-AUTHORING.md) now executes bounded
health phases with locked-aim windups, recovery vulnerability and shot fans.
An opt-in three-phase pulse sentry clears with both walkers (180/180 damage),
with exact software/GPU, four-rate, checkpoint and retry comparisons. Version-5
saves retain definitions and attack state; unprogrammed saves and the old room
remain byte-identical. Mission/pack/editor boss records are still pending.
This advances authored boss behavior, not full boss variety or the Corneria slice.

### M4 — Randomization, voices and new campaign generation

Authored strategic interception scenarios now support [seeded boss variants](STRATEGIC-INTERCEPTION-DESIGN.md#seeded-boss-variants)
from the CLI and graphical editor. Budgets count each scheduled threat, including
reused encounters; generated scenarios use distinct IDs, preserve fleet/layouts
and record provenance. Pressure reports expose no-interception deadlines and
unpriced custom bosses. These additions cover template selection and review,
not arbitrary-schedule playability or calibrated human difficulty.

The offline variation foundation now records seed/version/source provenance,
offers independent placement/timing/route-outcome and explicit enemy-pool options,
preserves graph reachability and passes generated co-op stages on software/GPU.
Author-assigned pool cost caps now bound enemy selection without dropping actors.
Typed pickup selection is implemented. Seeded campaign route construction now
connects authored mission layers, with reachable branches and a shared finale;
two generated three-mission routes clear with independent players and native
bosses. Calibrated difficulty, broader enemy coverage and synthesis of new
mission/boss content remain open.

The [pickup adapter audit](PICKUP-ADAPTER-AUDIT.md) identifies three directly
spawnable candidates and source-level reward-ownership differences. Pickup
collection and resource effects must be verified before enabling their options.
The isolated bomb fixture now verifies P1 shared rewards and software/GPU replay,
but exposes a P2 collection failure at close range. Its recorded regression and
source lookup are documented in the audit. The opt-in ex-bomb-collector repair now
passes P1 and P2 collection, state restoration and software/GPU replay. Native
full/mixed inventories and deliberate misses now pass with a two-player boss
clear; normal, capped and missed recordings also pass stalled timing replay.
The native alternate ship and P1 collection during an explicitly injected P2
death/respawn cycle also pass timing replay. Exhausting P2's lives now verifies
actual removal, P1 collection and boss completion, including a reused-slot guard
and a negative removal assertion. Typed bomb/none supply slots now compile and
edit with automatic collector dependencies and undo. The enabled slot reproduces
the verified pack; the disabled slot clears on software/GPU. Seeded placement
supports their coordinates. Supply pools now select bomb/none slots within
author-defined count bounds, with CLI/editor controls, stable references and
review reports. Generated enabled/disabled examples clear; the enabled example
also matches software/GPU. Laser/wireframe have opt-in collection repairs;
ex-player-pickups now resolves P2 by active object identity across transformations.
Controller-driven wireframe-to-bomb and wireframe-to-laser stages collect twice
and clear with matching software/GPU traces. CPU cases reject stale/reused P2
pointers. Laser fixtures now verify double/beam progression, maximum-tier
collection and both players' owned default-weapon projectiles. An explicit P1
wing-health fault now verifies repair by either collector, native tier loss and
subsequent shared laser recovery. Controlled native collision branches now verify
independent shield hit counts, health protection, expiry, post-expiry damage and
restoration of both shields. Repeated wireframe collection now passes for either
player; deliberate laser/wireframe misses preserve upgrade state and clear the
boss. P1 upgrade collection also passes during P2 death delay and after removal,
with matching stalled replay and no ghost player. Native laser/wireframe policy
is reviewed and implemented in typed compiler/editor supplies. Mixed supply
pools now select bomb/laser/wireframe kinds within authored opportunity bounds,
with automatic identity-adapter dependencies and exact legacy seed compatibility.
Natural contact variation and nondefault weapon behavior remain documented limits.
Calibrated campaign resource balance and broader generated-campaign playability
remain open.

- [ ] Seeded randomizer first: legal mission graph, reproducible encounters and boss placement.
- [ ] Optional cached speech with subtitles and original-chatter fallback.
- [x] Generate a small branching campaign with several missions and a final boss from validated templates. The reproducible [campaign recipe](../examples/campaign/README.md) builds four nodes/three visits across two environments with a shared authored two-phase boss. Both branches clear; each visited boss and mid-fight state restore is verified. One route matches software/GPU and stalled replay. Full stage and boss variety remains in M5/G08.
- [ ] Human review in the editor, automated structural checks, then solo and 2P playtests.

### M5 — Full campaign production and polish

- [ ] Expand the SF64 demake and authored Enhanced Original using the proven tools.
- [ ] Adapt SF2 content into complete authored rail stages and expand generated boss variety; extend strategic mechanics only as an optional mode.
- [ ] Tune optional lighting presets on low/high hardware; profile before adding new effects.
- [ ] Publish compatibility and validation tables for every campaign, player count and mechanics combination.

## Recommended first deliverable

A source-built fork with one polished two-player stage and boss, editable through the campaign tools, with verified render-independent gameplay. This proves the foundations needed by almost every later goal before scaling up content.

## Decisions to settle during implementation

- Local-only co-op initially, or is online a release requirement? Shared camera or split-screen for all-range play?
- Does Enhanced Original mean revised encounters/routes, audiovisual upgrades, or both? This plan assumes both, selectable separately from Original.
- Resolved by owner: SF2 content and mechanics feed substantial Enhanced SF1 rail stages; Enhanced SF1 does not need to copy the standalone strategic loop. Custom strategic mode remains optional, while a faithful Vanilla SF2 menu option is required.
- Generated campaigns should initially be authored offline and reviewed. On-demand player generation can follow once validation is reliable.
- Target hardware beyond this PC and minimum acceptable frame rate remain to be chosen.

## Tracking template

For each future mod candidate or implementation: goal IDs; URL; pinned revision; license/credits; installed status; compatible campaigns; implementation notes; test receipt; unresolved gaps; next action; last checked date. Do not label an entire goal complete because one related mod exists.

The dockable mech prototype now connects to the existing arena combat host:
two independently controlled cores can occupy persistent chassis, fight the
existing sentry, eject, and retain separate hull/core damage in version-10 arena
saves. All 33 source-only suites pass. This advances G04; prototype authored campaign/editor integration now passes
through SFECPK17 with identical software/GPU-window route traces (tick 705,
state `5b7ff9ef34e36ca7`). Production campaign content, tank/submarine handling,
production art acceptance and Aquas/Zoness dual routes remain open. The first
original Kestrel mech model now replaces the block placeholder; source/generated
mesh validation, background Blender review and software/GPU runtime checks pass. Shared mech
presentation now smooths stable chassis/core poses with collision checks; 12
hidden desktop cases preserve gameplay and match mid-tick software/GPU views. See [the integration contract](DOCKABLE-VEHICLES-DESIGN.md#existing-arena-combat-and-desktop-integration).

## GitHub goal issues

- [G01](https://github.com/64GigawattsCD/starfox-enhanced/issues/1) — 2P co-op
- [G02](https://github.com/64GigawattsCD/starfox-enhanced/issues/2) — Original and enhanced campaign
- [G03](https://github.com/64GigawattsCD/starfox-enhanced/issues/3) — SF64 campaign demade in SNES style
- [G04](https://github.com/64GigawattsCD/starfox-enhanced/issues/4) — SF2 mechanics
- [G05](https://github.com/64GigawattsCD/starfox-enhanced/issues/5) — Robust level editing
- [G06](https://github.com/64GigawattsCD/starfox-enhanced/issues/6) — Randomizer options
- [G07](https://github.com/64GigawattsCD/starfox-enhanced/issues/7) — Optional AI speech with SF64-like delivery
- [G08](https://github.com/64GigawattsCD/starfox-enhanced/issues/8) — Synthesize a whole new campaign, complete with bosses
- [G09](https://github.com/64GigawattsCD/starfox-enhanced/issues/9) — Unlocked frame rate and frame-rate-independent physics
- [G10](https://github.com/64GigawattsCD/starfox-enhanced/issues/10) — Fancy lighting where supported
