"""Compile a validated campaign project to a checked in-memory patch pack."""
import argparse
from pathlib import Path
import struct
import zlib
from native import read_bundle
from project import load, require, verify_base, compile_patches

def encode(project, image, manifest, symbols=None):
    verify_base(project, image, manifest)
    if symbols is not None:
        for mission in project["missions"]:
            if mission.get('kind')=='arena-sentry':
                continue
            require(len(set(symbols.get(mission["start_symbol"].upper(), []))) == 1,
                    mission["id"], "missing or ambiguous start symbol")
    routed='native-route' in project['required_mechanics']
    mission=next(m for m in project['missions'] if m['id']==project['entry'])
    if mission.get('kind')=='arena-sentry' and symbols is not None:
        require(len(set(symbols.get('LEVEL1_1', [])))==1,mission['id'],'missing arena bootstrap symbol')
    require(len(project['missions'])==1 or routed,'missions','multiple missions require native-route')
    if not routed:
        require(mission['exits']=={'clear':None},'exits','route execution requires native-route')
    base = project["base"]
    metered=any('boss_meter' in p for p in project.get('programs',[]))
    components=any('boss_component' in p for p in project.get('programs',[]))
    arena=any(m.get('kind')=='arena-sentry' for m in project['missions'])
    terrain=any(any(m.get('terrain',[])) for m in project['missions'])
    interior=any(m.get("interior",[]) for m in project["missions"])
    boss=any('boss_program' in m for m in project['missions'])
    patrol=any(isinstance(m.get("boss_program"),dict) and "patrol" in m["boss_program"] for m in project["missions"])
    parts=any(isinstance(m.get("boss_program"),dict) and "weak_points" in m["boss_program"] for m in project["missions"])
    lock_on=any(m.get('lock_on',False) for m in project['missions'])
    output = bytearray(b"SFECPK13" if lock_on else b"SFECPK12" if parts else b"SFECPK11" if patrol else b"SFECPK10" if boss else b"SFECPK09" if interior else b"SFECPK08" if terrain else b"SFECPK07" if arena else b"SFECPK06" if components else b"SFECPK05" if metered else b"SFECPK04")
    output.extend(struct.pack("<5I", manifest, base["crc32"], base["size"],
                              int(base["experience"] == "ex"), project["revision"]))
    output.extend(struct.pack("<I",sum(1 << (count-1) for count in project["players"])))
    for text in (project["id"], project["title"], mission["start_symbol"] or 'LEVEL1_1'):
        encoded = text.encode("utf-8")
        require(b"\0" not in encoded, "metadata", "NUL characters are not supported")
        output.extend(struct.pack("<I", len(encoded)))
        output.extend(encoded)
    patches = compile_patches(project, allow_programs=True)
    owned = []
    def add_program(program, authored, span):
        require(not any(span[0]<end and begin<span[1] for begin,end in owned), program['id'],
                'authored programs overlap the same native slot')
        require(not any(p['offset']<span[1] and span[0]<p['offset']+len(p['expected'])//2 for p in patches),
                program['id'], 'program conflicts with an existing native field edit')
        owned.append(span)
        patches.extend(authored)
    for program in project.get('programs', []):
        require(symbols is not None, 'programs', 'native symbols are required')
        from program import patches as program_patches
        authored, span = program_patches(program, image, symbols)
        add_program(program, authored, span)
    for program in project.get('map_programs', []):
        require(symbols is not None, 'map_programs', 'native symbols are required')
        from mission import patches as mission_patches
        authored, span = mission_patches(program, project, image, symbols)
        add_program(program, authored, span)
    dialogue=[]
    for line in project.get('dialogue',[]):
        require(symbols is not None,'dialogue','native symbols are required')
        from dialogue import patches as dialogue_patches
        authored,span,metadata=dialogue_patches(line,image,symbols)
        add_program(line,authored,span)
        dialogue.append(metadata)
    from pickups import PLAYER_MECHANIC,player_patches,UPGRADES,upgrade_patches
    identity_pickups=PLAYER_MECHANIC in project['required_mechanics']
    if identity_pickups:
        for authored,span in player_patches(project,image,symbols):
            add_program({'id':PLAYER_MECHANIC},authored,span)
    if not identity_pickups and 'ex-bomb-collector' in project['required_mechanics']:
        from pickups import patches as pickup_patches
        authored,span=pickup_patches(project,image,symbols)
        add_program({'id':'ex-bomb-collector'},authored,span)
    for mechanic in UPGRADES:
        if not identity_pickups and mechanic in project['required_mechanics']:
            for authored,span in upgrade_patches(project,image,symbols,mechanic):
                add_program({'id':mechanic},authored,span)
    patches.sort(key=lambda p:p['offset'])
    output.extend(struct.pack("<I", len(patches)))
    for patch in patches:
        expected, replacement = bytes.fromhex(patch["expected"]), bytes.fromhex(patch["replacement"])
        output.extend(struct.pack("<II", patch["offset"], len(expected)))
        output.extend(expected)
        output.extend(replacement)
    output.extend(struct.pack('<I',len(dialogue)))
    for line in dialogue:
        encoded=line['id'].encode('ascii')
        output.extend(struct.pack('<II',line['offset'],len(encoded)))
        output.extend(encoded)
    output.extend(struct.pack('<I',int(routed)))
    if routed:
        indices={m['id']:i for i,m in enumerate(project['missions'])}
        output.extend(struct.pack('<II',indices[project['entry']],len(indices)))
        def text(value):
            encoded=value.encode('ascii')
            output.extend(struct.pack('<I',len(encoded)));output.extend(encoded)
        for m in project['missions']:
            text(m['id'])
            if arena: output.extend(struct.pack('<I',int(m.get('kind')=='arena-sentry')))
            if terrain or interior or boss or lock_on:
                heights=m.get('terrain',[])
                output.extend(struct.pack('<I',81 if any(heights) else 0))
                if any(heights):output.extend(struct.pack('<81I',*heights))
            if interior or boss or lock_on:
                solids=sorted(m.get('interior',[]),key=lambda s:s['id'])
                output.extend(struct.pack('<I',len(solids)))
                for solid in solids:output.extend(struct.pack('<I6i',solid['id'],*solid['minimum'],*solid['maximum']))
            if boss or lock_on:
                from arena_boss import program_phases
                program=m.get('boss_program',[])
                phases=program_phases(program)
                output.extend(struct.pack('<I',len(phases)))
                for phase in phases:
                    output.extend(struct.pack('<8I',*(phase[key] for key in
                        ('id','health','windup','recovery','speed','spread','shots','recovery_only'))))
            if patrol or parts or lock_on:
                motion=program.get('patrol') if isinstance(program,dict) else None
                output.extend(struct.pack('<2I',motion['extent'] if motion else 0,motion['period'] if motion else 0))
            if parts or lock_on:
                points=program.get('weak_points',[]) if isinstance(program,dict) else []
                output.extend(struct.pack('<I',len(points)))
                for point in points:output.extend(struct.pack('<3I3i',point['id'],point['health'],point['radius'],*point['offset']))
            if lock_on:output.extend(struct.pack('<I',int(m.get('lock_on',False))))
            text(m['start_symbol'])
            output.extend(struct.pack('<I',len(m['exits'])))
            for name,target in sorted(m['exits'].items()):
                text(name);output.extend(struct.pack('<I',0xffffffff if target is None else indices[target]))
    if metered or arena:
        output.extend(struct.pack('<I',(3 if components else 1 if metered else 0) | (4 if terrain else 0) | (8 if interior else 0) | (16 if boss else 0) | (32 if lock_on else 0)))
    require(len(output)+4 <= 1024*1024, "pack", "compiled pack exceeds 1 MiB")
    output.extend(struct.pack("<I", zlib.crc32(output)))
    if any('briefing' in m for m in project['missions']):
        # Envelope retains the existing gameplay format without introducing
        # artificial arena/lock-on requirements into native-only briefings.
        framed=bytearray(b'SFECPK14')+struct.pack('<I',len(output))+output
        framed.extend(struct.pack('<I',len(project['missions'])))
        for mission in project['missions']:
            briefing=mission.get('briefing','').encode('ascii')
            framed.extend(struct.pack('<I',len(briefing)));framed.extend(briefing)
        require(len(framed)+4<=1024*1024,'pack','compiled pack exceeds 1 MiB')
        framed.extend(struct.pack('<I',zlib.crc32(framed)));output=framed
    if any('flight_gates' in m for m in project['missions']):
        from flight_gates import bind, bind_authored
        gate_routes=any('completion_exit' in m.get('flight_gates',{}) for m in project['missions'])
        framed=bytearray(b'SFECPK16' if gate_routes else b'SFECPK15')+struct.pack('<I',len(output))+output
        framed.extend(struct.pack('<I',len(project['missions'])))
        for mission in project['missions']:
            plan=mission.get('flight_gates')
            framed.extend(struct.pack('<I',int(plan is not None)))
            if plan is None:continue
            if 'origin_program' in plan:
                require(symbols is not None,'flight gates','authored origins require native symbols')
                bound=bind_authored(plan,mission,project,image,symbols)
            else:
                bound=bind(plan,mission,image,patches=patches,owned_spans=owned)
            framed.extend(struct.pack('<4I',bound['origin_cursor'],bound['origin_wait'],bound['maximum_step'],len(bound['gates'])))
            for gate in bound['gates']:
                framed.extend(struct.pack('<I4i',gate['distance'],gate['x'],gate['y'],gate['half_width'],gate['half_height']))
            if gate_routes:framed.extend(struct.pack('<I',int(plan['completion_exit'][7:]) if 'completion_exit' in plan else 0))
        require(len(framed)+4<=1024*1024,'pack','compiled pack exceeds 1 MiB')
        framed.extend(struct.pack('<I',zlib.crc32(framed)));output=framed
    if any('mechs' in m for m in project['missions']):
        from mechs import FIELDS
        typed=any('ground_entry' in m or any('kind' in site for site in m.get('mechs',[])) for m in project['missions'])
        framed=bytearray(b'SFECPK18' if typed else b'SFECPK17')+struct.pack('<I',len(output))+output
        framed.extend(struct.pack('<I',len(project['missions'])))
        for mission in project['missions']:
            sites=sorted(mission.get('mechs',[]),key=lambda site:site['id'])
            framed.extend(struct.pack('<I',len(sites)))
            for site in sites:
                framed.extend(struct.pack('<I',site['id']))
                if typed:framed.extend(struct.pack('<I',int(site.get('kind')=='tank')))
                framed.extend(struct.pack('<I',site['health']))
                for key in FIELDS:framed.extend(struct.pack('<3i',*site[key]))
                framed.extend(struct.pack('<I',site['capture_half_extent']))
            if typed:
                framed.extend(struct.pack('<I',int('ground_entry' in mission)))
                for point in mission.get('ground_entry',[]):framed.extend(struct.pack('<3i',*(v*256 for v in point)))
        require(len(framed)+4<=1024*1024,'pack','compiled pack exceeds 1 MiB')
        framed.extend(struct.pack('<I',zlib.crc32(framed)));output=framed
    return output

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        project = load(args.project)
        image, symbols, manifest = read_bundle(args.bundle, project["base"]["experience"])
        output = encode(project, image, manifest, symbols)
        args.output.write_bytes(output)
        print(f"Compiled {project['id']}: {len(output)} bytes, {len(project.get('programs', []))+len(project.get('map_programs', []))} authored programs")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")

if __name__ == "__main__":
    main()
