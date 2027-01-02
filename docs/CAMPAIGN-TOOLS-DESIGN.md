# Campaign packs and editing tools

Implementation direction for M2, following the verified EX two-player slice.
This document is a design contract, not a list of completed features.

## Authoring and runtime boundaries

Use a versioned JSON project as the editable source and a compact compiled pack
as the runtime input. Projects refer to the user's existing asset companion by
base experience and checksum. Packs contain authored changes and metadata, not
complete ROMs, copied companion files or soundtracks. Original remains available
without any pack applied.

The first adapter edits existing native maps using checked, bounded patches.
Every patch declares its expected source bytes; compilation rejects overlap,
wrong base identity and changed source spans. Unrecognized instructions remain
opaque and byte-identical. Import followed by export with no edits must produce
no patches. This establishes a useful editor without guessing the meaning or
length of unsupported commands.

New host-controlled encounters and mechanics will use separate adapters behind
the same project format. Required mechanics are explicit. A pack requiring an
unimplemented walker, all-range or vehicle adapter must fail validation instead
of silently launching an incomplete mission.

## Project data

- A stable campaign ID, display title, format version, revision and base identity.
- Stable mission, actor, path, dialogue, trigger, objective and boss IDs.
- An entry mission and named route exits, with reachability validation.
- Mission background/start symbols and a source-span inventory for native maps.
- Editable placement and timeline records with their native source locations.
- Paths, triggers, dialogue and boss phases represented explicitly where an
  adapter supports them; unsupported source remains opaque.
- Required mechanics and supported player counts, checked before preview.

Use source logic ticks for timelines, never presentation frame numbers. Rendering
preferences and lighting metadata remain separate from encounter/RNG state.
Randomizer seed, generator version and enabled option groups will be recorded
with generated projects, rather than hidden in global preferences.

## Editor and preview

Build an offline local editor beside the repository tools. Its first usable
vertical slice imports one native mission, edits actor placement, supports
undo/redo and save/load, validates the result, and launches the existing desktop
runtime for preview with the same local assets. No external account is required.

Subsequent editor work adds timeline/path editing, triggers, objectives, dialogue,
route links and boss-phase authoring as their adapters become executable. Keep
unsupported entries visible and preserve them on save. Validation errors must
identify the affected mission/record and explain how to correct it.

## Campaign selection and saves

Keep Original, Enhanced Original, EX, the SF64-style demake and generated
campaigns as separate pack identities. EX is not renamed to Enhanced Original.
Explicit pack launches use separate settings/progression directories keyed by a
validated campaign ID. Ordinary existing launches retain their existing behavior.
Do not migrate or rewrite installed saves as a side effect of editing or preview.

## M2 acceptance sequence

1. Define and test the project schema, stable IDs, dependency checks and route
   validation using small authored fixtures.
2. Import native source spans and demonstrate lossless no-op round-trip.
3. Edit one spawn coordinate, compile only the intended bytes and preview the
   change through the actual runtime with isolated saves.
4. Add interactive placement, undo/redo, validation and preview launch.
5. Expand the same executable format to paths, triggers, dialogue and boss phases.
6. Add campaign selection and prove Original/configuration/progression isolation.

Do not mark G05 complete until the full authoring coverage and round-trip gates
in FORK-ROADMAP.md pass. Human whole-route testing remains a separate G01 gate.


The reproducible campaign_example.py recipe now imports a shared source catalog
and builds a seeded three-visit route across four nodes, using the reviewed two
native environments and authored two-phase boss. Source-record merging is
lossless and checked. The co-op probe verifies each visited authored boss and
state restoration separately across mission handoffs. This advances reusable
campaign construction; it does not close the full new-content or boss-variety
goals.

The recipe's optional `--briefs` now adds original mission objectives and tactics
to the same editable JSON. Routes edits, undo, save/reopen and seeded variants
retain these notes; older bulk route edits preserve omitted briefs. The compiler
validates readable text and leaves gameplay bytes unchanged. Local
`campaign-briefs/receipt.json` verifies a four-node, shield-finale recipe and
editor round-trip with the same 1,617-byte pack as the recipe without briefs.
Sixteen project tests, 42 document tests, five hidden UI checks and all 25
baseline suites pass. These are author briefs, not an in-game briefing/speech
system or proof of complete campaign production.


Authored walker interiors now flow through mission projects, SFECPK09 packs,
Routes editor solid controls and campaign save validation. The native-stage →
two-player room route clears at tick 860 and completes at 861 (damage 130/110).
Hidden software/GPU-window runs match state e9110d8d95717633; checkpoint resume
and fight captures match. Campaign arenas still use software geometry inside
either window backend. The full desktop build, all 21 baseline suites and hidden
editor round-trip/undo checks pass. Existing flat/terrain pack bytes are unchanged.
See [walker integration evidence](WALKER-INTERIOR-DESIGN.md#authored-campaign-interiors)
for receipts and remaining human handling/full-campaign gates.

Mission boss programs now flow through SFECPK10 packs, typed Routes controls and
exact campaign checkpoint ownership. The authored native-stage/pulse-sentry route
completes at tick 828 with 180 damage from each pilot and matching software/GPU
window traces. All 21 suites, the full game/probe build and hidden editor checks
pass. Terrain/interior combinations decode together, and unprogrammed pack bytes
remain unchanged. See [boss authoring evidence](ARENA-BOSS-AUTHORING.md). This adds
phase authoring; distinct boss geometry, weak points and generator selection remain
separate work. Installed Android builds remain the preceding validated milestone.
