# Authored path examples

These JSON files contain newly authored commands, not game assets. Load one with
the editor's Authored paths / Load program file, then validate and apply. Compile
against the existing companion to check native symbols and available slot space.

- escort-patrol.program.json replaces EX PATH_FROG1_1 with a player-relative lateral
  patrol, disabling its actor's collision and behind-player removal. This deliberately
  replaces that wingman's prior scripted behavior in the selected pack. The full
  EX first-stage co-op replay passed with this program.
- two-phase-boss.program.json is a tested native path boss prototype. It selects
  a relative slow laser, starts at 120 HP, and switches from 15-tick to 8-tick
  windup/recovery waits at 80 HP. Rotation telegraphs attacks. The native death
  trigger emits its completion signal. The current example includes a 120-HP native HUD meter and occupies 74 bytes
  of PATH_MINICASTANETLR.
  Pair it with authored-path-boss.encounter.json, native-path-program,
  native-map-program and native-route. The mission must have clear, native-11
  and native-12 exits (null ends the test). Import MAP1_1B including record-0313b8.
  The encounter uses the existing BOSS_A_1 turret shape with new path behavior;
  it is not a complete bespoke boss model or multipart weak-point system.
  Native and software/GPU two-player runs clear at tick 596.


Programs replace the selected path entry for all native callers in that pack.
The compiler does not relocate callers into the middle of an old path. Choose a
binding deliberately and test the affected mission. It refuses to overwrite the
next exported path entry or conflict with existing native-field edits.

opening-patrol.encounter.json is a map_programs entry for an EX project importing
MAP1_1B and its record-031362 continuation. Load it through Encounters, or place
it in the map_programs array and add native-map-program to required_mechanics.
It places four actors and resumes the existing Corneria boss. The full encounter
and boss clear with two players in matching software/GPU replays at tick 1752.
It replaces the opening prefix, rather than adding a complete standalone route.

native-boss-objective.encounter.json extends that encounter with an explicit
BOSS7 spawn and wait-native-boss objective, then resumes record-0313b8. Native
and desktop two-player validation clears at tick 1752. This reuses the native
boss behavior; it is not a newly generated boss or a general death callback.

radio-check.dialogue.json provides an original authored radio line bound to EX
MESSAGES slot 1. Load it through Dialogue, then add a say encounter command
referring to wingmate-check with channel 1 or 2. The slot inspector reports
capacity and the preserved native speaker/sound/colour before editing.

radio-patrol.encounter.json supplies a complete encounter prefix with the radio
trigger, four actors, native BOSS7 and its defeat objective. Load the dialogue
entry first, then this encounter into a project importing MAP1_1B. Its native
continuation is record-0313b8. This is a single mission example. Route outcomes and path-boss objectives are
covered by the newer adapters in the format guide.
