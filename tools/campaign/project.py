"""Versioned, asset-free campaign project validation and native patch compilation.

All offsets are file offsets in the selected in-memory base image, not CPU addresses.
Unknown source records stay opaque. This module never reads or writes a ROM file.
"""
from __future__ import annotations
import argparse
import json
import re
import zlib
from pathlib import Path

VERSION = 1
MAX_BYTES = 4 * 1024 * 1024
ID = re.compile(r"[a-z][a-z0-9_-]{0,63}\Z")
SYMBOL = re.compile(r"[A-Za-z_][A-Za-z0-9_]{0,127}\Z")
CAPABILITIES = {"original": {"native-map", "native-path", "native-path-program", "native-map-program"},
                "ex": {"native-map", "native-path", "native-path-program", "native-map-program", "native-dialogue", "native-route", "ex-two-player", "ex-bomb-collector", "ex-laser-collector", "ex-wireframe-collector", "ex-player-pickups", "arena-sentry", "arena-terrain", "arena-interior", "arena-boss-program", "arena-lock-on", "native-flight-gates", "dockable-mechs", "dockable-ground"}}

class ProjectError(ValueError):
    pass

def require(ok, path, message):
    if not ok:
        raise ProjectError(f"{path}: {message}")

def integer(value, low, high, path):
    require(type(value) is int and low <= value <= high, path,
            f"expected integer in [{low}, {high}]")
    return value

def obj(value, keys, path):
    require(type(value) is dict, path, "expected object")
    require(set(value) == set(keys.split()), path,
            f"expected keys: {keys}; got: {', '.join(sorted(value))}")

def array(value, path, limit=65536):
    require(type(value) is list and len(value) <= limit, path, "expected bounded array")

def ident(value, path):
    require(type(value) is str and ID.fullmatch(value) is not None, path,
            "use a lowercase letter followed by at most 63 letters, digits, _ or -")

def hexbytes(value, path):
    require(type(value) is str and len(value) % 2 == 0 and
            re.fullmatch(r"[0-9a-f]*", value) is not None, path,
            "expected lowercase hexadecimal byte pairs")
    require(len(value) <= MAX_BYTES * 2, path, "source span is too large")
    return bytes.fromhex(value)

def validate(project):
    require(type(project) is dict, 'project', 'expected object')
    keys = "format_version id title revision base required_mechanics players entry missions"
    if 'programs' in project:
        keys += ' programs'
    if 'map_programs' in project:
        keys += ' map_programs'
    if 'dialogue' in project:
        keys += ' dialogue'
    if 'generation' in project:
        keys += ' generation'
    if 'enemy_pools' in project:
        keys += ' enemy_pools'
    if 'supply_pools' in project:
        keys += ' supply_pools'
    if 'boss_pools' in project:
        keys += ' boss_pools'
    obj(project, keys, "project")
    if 'generation' in project:
        from variation import validate_metadata
        validate_metadata(project['generation'])
    require(project["format_version"] == VERSION and type(project["format_version"]) is int,
            "format_version", "unsupported project version")
    ident(project["id"], "id")
    require(type(project["title"]) is str and 0 < len(project["title"]) <= 160,
            "title", "expected 1 to 160 characters")
    integer(project["revision"], 1, 2**32-1, "revision")
    base = project["base"]
    obj(base, "experience manifest crc32 size", "base")
    require(type(base["experience"]) is str and base["experience"] in CAPABILITIES,
            "base.experience", "expected original or ex")
    integer(base["manifest"], 0, 2**32-1, "base.manifest")
    integer(base["crc32"], 0, 2**32-1, "base.crc32")
    integer(base["size"], 1, MAX_BYTES, "base.size")
    mechanics = project["required_mechanics"]
    array(mechanics, "required_mechanics", 32)
    require(all(type(x) is str for x in mechanics), "required_mechanics", "expected strings")
    require(len(mechanics) == len(set(mechanics)), "required_mechanics", "duplicate dependency")
    require("native-map" in mechanics, "required_mechanics", "native-map is required by this adapter")
    for mechanism in mechanics:
        require(mechanism in CAPABILITIES[base["experience"]], "required_mechanics",
                f"adapter unavailable: {mechanism}")
    players = project["players"]
    array(players, "players", 2)
    require(players and all(type(p) is int and p in (1, 2) for p in players)
            and len(players) == len(set(players)), "players", "select unique player counts 1 and/or 2")
    require(2 not in players or "ex-two-player" in mechanics, "players",
            "two players require the ex-two-player adapter")
    missions = project["missions"]
    array(missions, "missions", 256)
    require(missions, "missions", "at least one mission is required")
    routed='native-route' in mechanics
    ids, spans = set(), []
    for mission in missions:
        obj(mission, "id start_symbol exits records" + ''.join(' '+key for key in ('kind','terrain','interior','boss_program','lock_on','brief','briefing','flight_gates','mechs','ground_entry') if key in mission), "mission")
        if 'flight_gates' in mission:
            require(routed and 'native-flight-gates' in mechanics and mission.get('kind','native')=='native',
                    'mission.flight_gates','requires native-route, native-flight-gates and a native mission')
            from flight_gates import validate as validate_gates
            validate_gates(mission['flight_gates'])
        if 'briefing' in mission:
            from mission_briefs import validate_player_briefing
            require(routed,'mission.briefing','player briefings require native-route')
            validate_player_briefing(mission['briefing'])
        if 'brief' in mission:
            from mission_briefs import validate_brief
            validate_brief(mission['brief'])
        kind=mission.get('kind','native')
        require(kind in ('native','arena-sentry'), 'mission.kind', 'unsupported mission adapter')
        if 'lock_on' in mission:
            require(kind=='arena-sentry' and type(mission['lock_on']) is bool,'mission.lock_on','expected a boolean on an arena mission')
            require(not mission['lock_on'] or 'arena-lock-on' in mechanics,'mission.lock_on','requires arena-lock-on capability')
        mid = mission["id"]
        ident(mid, "mission.id")
        require(mid not in ids, mid, "duplicate mission ID")
        ids.add(mid)
        require(type(mission["start_symbol"]) is str and
                (mission['start_symbol']=='' if kind=='arena-sentry' else SYMBOL.fullmatch(mission["start_symbol"])),
                mid, "invalid start symbol")
        require(type(mission["exits"]) is dict and len(mission["exits"]) <= 16, mid, "expected named exits")
        if kind=='arena-sentry':
            require('arena-sentry' in mechanics and routed and players==[2],mid,
                    'arena missions require arena-sentry, native-route and exactly two players')
            require(mission['records']==[] and set(mission['exits'])=={'clear'},mid,
                    'arena missions own their actors and accept only the clear exit')
        if 'terrain' in mission:
            require(kind=='arena-sentry' and 'arena-terrain' in mechanics,mid,
                    'terrain requires an arena mission and arena-terrain capability')
            array(mission['terrain'],mid+'.terrain',81)
            require(len(mission['terrain'])==81,mid+'.terrain','expected 81 heights in row-major order')
            for index,height in enumerate(mission['terrain']):integer(height,0,512,f'{mid}.terrain[{index}]')
        if 'interior' in mission:
            require(kind=='arena-sentry' and 'arena-interior' in mechanics,mid,
                    'interior requires an arena mission and arena-interior capability')
            from interior import validate_layout
            validate_layout(mission['interior'],mission.get('terrain',[0]*81),mid+'.interior')
        if 'boss_program' in mission:
            require(kind=='arena-sentry' and 'arena-boss-program' in mechanics, mid,
                    'boss program requires an arena mission and arena-boss-program capability')
            from arena_boss import validate_program_layout
            validate_program_layout(mission['boss_program'],mission,mid+'.boss_program')
        if 'ground_entry' in mission:require('mechs' in mission,mid,'entry requires ground bodies')
        if 'mechs' in mission:
            array(mission['mechs'],mid+'.mechs',32)
            typed='ground_entry' in mission or any(isinstance(site,dict) and 'kind' in site for site in mission['mechs'])
            capability='dockable-ground' if typed else 'dockable-mechs'
            require(capability in mechanics,mid,'ground bodies require '+capability+' capability')
            from mechs import validate as validate_mechs
            validate_mechs(mission['mechs'],mission,mid+'.mechs')
        if routed:
            allowed={'clear'}|{f'native-{n}' for n in range(1,17) if n not in (8,9,10)}
            require('clear' in mission['exits'] and set(mission['exits'])<=allowed,mid,
                    'routed missions need clear and supported native-N exits')
        for name, target in mission["exits"].items():
            ident(name, mid + ".exit")
            if target is not None:
                ident(target, mid + "." + name)
        records = mission["records"]
        array(records, mid + ".records")
        rids = set()
        for record in records:
            obj(record, "id offset source fields", mid + ".record")
            rid = record["id"]
            ident(rid, mid + ".record.id")
            where = mid + "." + rid
            require(rid not in rids, where, "duplicate record ID")
            rids.add(rid)
            offset = integer(record["offset"], 0, base["size"]-1, where + ".offset")
            source = hexbytes(record["source"], where + ".source")
            require(source and offset + len(source) <= base["size"], where, "source outside base image")
            spans.append((offset, offset + len(source), where))
            fields = record["fields"]
            array(fields, where + ".fields", 64)
            occupied, names = set(), set()
            for field in fields:
                obj(field, "id offset width signed scale value", where + ".field")
                fid = field["id"]
                ident(fid, where + ".field.id")
                require(fid not in names, where, "duplicate field ID")
                names.add(fid)
                at = integer(field["offset"], 0, len(source)-1, where + "." + fid)
                width = integer(field["width"], 1, 3, where + ".width")
                require(type(field["signed"]) is bool, where, "signed must be boolean")
                scale = integer(field["scale"], 1, 65536, where + ".scale")
                positions = set(range(at, at + width))
                require(at + width <= len(source) and not occupied.intersection(positions), where,
                        "field is outside its record or overlaps another field")
                occupied.update(positions)
                value = integer(field["value"], -(2**31), 2**31-1, where + "." + fid)
                lo = -(1 << (8*width-1)) if field["signed"] else 0
                hi = (1 << (8*width - int(field["signed"]))) - 1
                require(value % scale == 0 and lo <= value // scale <= hi, where + "." + fid,
                        f"must be a multiple of {scale} in [{lo*scale}, {hi*scale}]")
    spans.sort()
    for previous, current in zip(spans, spans[1:]):
        require(previous[1] <= current[0], current[2], f"source overlaps {previous[2]}")
    require(type(project["entry"]) is str and project["entry"] in ids, "entry", "unknown entry mission")
    graph = {m["id"]: list(m["exits"].values()) for m in missions}
    for mid, targets in graph.items():
        require(all(t is None or t in ids for t in targets), mid, "exit points to unknown mission")
    reached, pending = set(), [project["entry"]]
    while pending:
        mid = pending.pop()
        if mid in reached:
            continue
        reached.add(mid)
        pending.extend(t for t in graph[mid] if t is not None)
    require(reached == ids, "missions", "unreachable missions: " + ", ".join(sorted(ids-reached)))
    # Every reachable mission must have some route to an explicit campaign ending.
    finishing = {mid for mid, targets in graph.items() if None in targets}
    while True:
        expanded = finishing | {mid for mid, targets in graph.items() if any(t in finishing for t in targets)}
        if expanded == finishing:
            break
        finishing = expanded
    require(finishing == ids, "missions", "missions without a reachable ending: " + ", ".join(sorted(ids-finishing)))
    program_ids = set()
    programs = project.get('programs', [])
    array(programs, 'programs', 128)
    if programs:
        require('native-path-program' in mechanics, 'required_mechanics', 'authored programs require native-path-program')
        from program import validate as validate_program
        for program in programs:
            validate_program(program)
            require('boss_meter' not in program or routed,program['id'],'boss_meter requires native-route')
            require(program['id'] not in program_ids, 'programs', 'duplicate program ID')
            program_ids.add(program['id'])
    map_programs = project.get('map_programs', [])
    array(map_programs, 'map_programs', 128)
    if map_programs:
        require('native-map-program' in mechanics, 'required_mechanics', 'encounters require native-map-program')
        from mission import validate as validate_map_program
        for program in map_programs:
            validate_map_program(program)
            require(program['id'] not in program_ids, 'map_programs', 'duplicate program ID')
            program_ids.add(program['id'])
            require(program['mission'] in ids, program['id'], 'unknown mission')
    from flight_gates import validate_reference as validate_gate_reference
    for mission in missions:
        if 'flight_gates' in mission:validate_gate_reference(mission['flight_gates'],mission,map_programs)
    lines=project.get('dialogue',[])
    array(lines,'dialogue',256)
    if lines:
        require('native-dialogue' in mechanics,'required_mechanics','dialogue requires native-dialogue')
        from dialogue import validate as validate_line
        line_ids=set();bindings=set()
        for line in lines:
            validate_line(line)
            require(line['id'] not in line_ids,line['id'],'duplicate dialogue ID')
            require((line['table'],line['index']) not in bindings,line['id'],'duplicate radio binding')
            line_ids.add(line['id']);bindings.add((line['table'],line['index']))
    line_ids={line['id'] for line in lines}
    for program in map_programs:
        for command in program['commands']:
            if command['op']=='spawn-pickup':
                from supplies import require_adapter
                require_adapter(mechanics,command['kind'],command['id'])
            if command['op'] in ('spawn-path-boss','spawn-boss-component'):
                paths=[p for p in programs if p['target']==command['path']]
                require(len(paths)==1 and paths[0].get('defeat_signal') is True,command['id'],
                        'authored boss requires a unique path program with defeat_signal')
                require(command['health']<=paths[0].get('boss_meter',127),command['id'],
                        'spawn health exceeds boss meter maximum')
                if command['op']=='spawn-boss-component':
                    require(paths[0].get('boss_component')==command['slot'],command['id'],'component path must match its slot')
                else:
                    require('boss_component' not in paths[0],command['id'],'component paths require spawn-boss-component')
            if command['op']=='spawn-path':
                require(not any(p['target']==command['path'] and p.get('defeat_signal') for p in programs),
                        command['id'],'defeat signal paths must spawn as authored bosses')
            if command['op']=='say':
                require(command['dialogue'] in line_ids,command['id'],'unknown dialogue ID')
            if command['op']=='finish-branch':
                require(routed,command['id'],'finish requires native-route')
                exits=next(m['exits'] for m in missions if m['id']==program['mission'])
                require(all('native-'+str(command[key]) in exits for key in ('then_exit','else_exit')),
                        command['id'],'finish outcomes must have explicit mission exits')
            if command['op']=='branch-byte':
                matches=[r for m in missions for r in m['records'] if r['id']==command['then_record']]
                require(len(matches)==1,command['id'],'unknown or ambiguous branch continuation record')
                target=matches[0]
                require(target['id']==f"record-{target['offset']:06x}",command['id'],
                        'branch continuation must be an imported native map record')
                resume=[r for m in missions if m['id']==program['mission'] for r in m['records']
                        if r['id']==program['resume_record']]
                require(len(resume)==1,command['id'],'unknown branch default continuation')
                require(resume[0]['offset']<=target['offset'] and resume[0]['offset']//0x8000==target['offset']//0x8000,
                        command['id'],'branch continuation must follow the authored prefix in the same native map bank')
    if 'enemy_pools' in project:
        from enemy_pools import validate_pools
        validate_pools(project)
    if 'supply_pools' in project:
        from supply_pools import validate_pools
        validate_pools(project)
    if 'boss_pools' in project:
        from boss_pools import validate_pools
        validate_pools(project)
    return project

def compile_patches(project, *, allow_programs=False):
    """Return minimal changed runs with expected original bytes; no-op yields []."""
    validate(project)
    require(allow_programs or not (project.get("programs") or project.get("map_programs") or project.get("dialogue")
            or any(m in project['required_mechanics'] for m in ('ex-bomb-collector','ex-laser-collector','ex-wireframe-collector','ex-player-pickups'))), "programs",
            "authored programs require compilation with the existing asset companion")
    patches = []
    for mission in project["missions"]:
        for record in mission["records"]:
            source = bytes.fromhex(record["source"])
            edited = bytearray(source)
            for field in record["fields"]:
                at, width = field["offset"], field["width"]
                edited[at:at+width] = (field["value"] // field["scale"]).to_bytes(
                    width, "little", signed=field["signed"])
            at = 0
            while at < len(source):
                if source[at] == edited[at]:
                    at += 1
                    continue
                end = at + 1
                while end < len(source) and source[end] != edited[end]:
                    end += 1
                patches.append({"offset": record["offset"] + at,
                                "expected": source[at:end].hex(), "replacement": edited[at:end].hex()})
                at = end
    return sorted(patches, key=lambda p: p["offset"])

def verify_base(project, image, manifest):
    """Check the whole base and every imported span before applying any change."""
    validate(project)
    base = project["base"]
    require(manifest == base["manifest"], "base.manifest", "asset companion does not match")
    require(len(image) == base["size"] and zlib.crc32(image) == base["crc32"],
            "base", "base image size/checksum does not match")
    for mission in project["missions"]:
        for record in mission["records"]:
            expected = bytes.fromhex(record["source"])
            at = record["offset"]
            require(image[at:at+len(expected)] == expected, mission["id"] + "." + record["id"],
                    "imported source bytes do not match the base image")

def load(path):
    require(Path(path).stat().st_size <= 16 * 1024 * 1024, "project", "project file exceeds 16 MiB")
    def unique(pairs):
        result = {}
        for key, value in pairs:
            require(key not in result, key, "duplicate JSON key")
            result[key] = value
        return result
    return validate(json.loads(Path(path).read_text(encoding="utf-8"), object_pairs_hook=unique))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("--patches", type=Path, help="write a reviewable patch plan (not yet a runtime pack)")
    args = parser.parse_args()
    try:
        project = load(args.project)
        patches = compile_patches(project)
        if args.patches:
            args.patches.write_text(json.dumps({"campaign": project["id"], "base": project["base"],
                                               "patches": patches}, indent=2) + "\n", encoding="utf-8")
        print(f"{project['id']}: valid, {len(project['missions'])} missions, {len(patches)} changed spans")
    except (ProjectError, OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")

if __name__ == "__main__":
    main()
