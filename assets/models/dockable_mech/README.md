# Kestrel Dock Chassis

Original low-poly mech body created for this fork, licensed under MIT (LICENSE).
It contains no cartridge mesh or texture data. The Arwing remains a separate
actor loaded from the user-provided game assets; it is never baked into this mesh.

`chassis.json` is the editable source: engine coordinates (+X right, +Y down,
+Z forward), named component ranges, material roles and polygon faces. The
reference collision half extents are (32, 104, 32). The runtime scales to the
authored body bounds; its collision, socket and egress definitions do not change.
Two top rails frame the core docking cradle. Side pods, beveled chest and legs,
stepped feet and rear vents give empty bodies a recognizable silhouette.
The revised Kestrel preset seats the core at (0, -112, 0), with egress at
(0, -224, 0) and capture half extent 48. Legacy projects keep their explicit
(0, -152, 0) socket and capture half extent 16.

The source has 224 vertices and 152 polygons, fan-triangulated to 368 native
triangles. Native face indices remain 8-bit. Materials distinguish neutral,
P1, P2 and wrecked bodies. Triangles have per-face visibility tests and are
ordered by camera depth for the existing painter renderer. Both renderers use
the same mesh. Intersecting polygons retain the existing painter-renderer limits.

Run `python tools/generate_dockable_mech.py` after editing; `--check` detects a
stale native header and validates indices, nondegenerate triangles and bounds.
The source hash uses canonical JSON, so checkout newline conventions do not
change the generated artifact. The source-only baseline includes this check.

For Blender inspection, run the global blender-direct `run.py` with
`tools/dockable_mech_blender.py`, a fresh `--output` blend path and a fresh
`--render` PNG path. It imports exactly the triangulated native source into an
independent background scene and sets a three-quarter orthographic camera.
The Blender mapping is (engine X, engine Z, -engine Y). Workbench previews use
approximate review materials; native palette captures remain authoritative.

This is the first original chassis art pass. Leg/weapon articulation, damage
geometry, in-stage scenery and human readability review remain open. Visual side
pods do not change projectile origins or add weapons. Small authored hulls may
lose detail when scaled to integer native coordinates.
