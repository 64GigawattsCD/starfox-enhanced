"""Compile a validated single-mission project to a checked in-memory patch pack."""
import argparse
from pathlib import Path
import struct
import zlib
from native import read_bundle
from project import load, require, verify_base, compile_patches

def encode(project, image, manifest, symbols=None):
    verify_base(project, image, manifest)
    require(len(project["missions"]) == 1, "missions", "runtime route adapter is not implemented yet")
    mission = project["missions"][0]
    require(mission["exits"] == {"clear": None}, "exits", "runtime route adapter is not implemented yet")
    base = project["base"]
    output = bytearray(b"SFECPK02" if project.get("dialogue") else b"SFECPK01")
    output.extend(struct.pack("<5I", manifest, base["crc32"], base["size"],
                              int(base["experience"] == "ex"), project["revision"]))
    for text in (project["id"], project["title"], mission["start_symbol"]):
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
    patches.sort(key=lambda p:p['offset'])
    output.extend(struct.pack("<I", len(patches)))
    for patch in patches:
        expected, replacement = bytes.fromhex(patch["expected"]), bytes.fromhex(patch["replacement"])
        output.extend(struct.pack("<II", patch["offset"], len(expected)))
        output.extend(expected)
        output.extend(replacement)
    if dialogue:
        output.extend(struct.pack('<I',len(dialogue)))
        for line in dialogue:
            encoded=line['id'].encode('ascii')
            output.extend(struct.pack('<II',line['offset'],len(encoded)))
            output.extend(encoded)
    require(len(output)+4 <= 1024*1024, "pack", "compiled pack exceeds 1 MiB")
    output.extend(struct.pack("<I", zlib.crc32(output)))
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
        for mission in project["missions"]:
            require(len(set(symbols.get(mission["start_symbol"].upper(), []))) == 1,
                    mission["id"], "missing or ambiguous start symbol")
        output = encode(project, image, manifest, symbols)
        args.output.write_bytes(output)
        print(f"Compiled {project['id']}: {len(output)} bytes, {len(project.get('programs', []))+len(project.get('map_programs', []))} authored programs")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")

if __name__ == "__main__":
    main()
