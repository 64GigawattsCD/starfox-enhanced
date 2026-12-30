"""Compile a validated single-mission project to a checked in-memory patch pack."""
import argparse
from pathlib import Path
import struct
import zlib
from native import read_bundle
from project import load, require, verify_base, compile_patches

def encode(project, image, manifest):
    verify_base(project, image, manifest)
    require(len(project["missions"]) == 1, "missions", "runtime route adapter is not implemented yet")
    mission = project["missions"][0]
    require(mission["exits"] == {"clear": None}, "exits", "runtime route adapter is not implemented yet")
    base = project["base"]
    output = bytearray(b"SFECPK01")
    output.extend(struct.pack("<5I", manifest, base["crc32"], base["size"],
                              int(base["experience"] == "ex"), project["revision"]))
    for text in (project["id"], project["title"], mission["start_symbol"]):
        encoded = text.encode("utf-8")
        require(b"\0" not in encoded, "metadata", "NUL characters are not supported")
        output.extend(struct.pack("<I", len(encoded)))
        output.extend(encoded)
    patches = compile_patches(project)
    output.extend(struct.pack("<I", len(patches)))
    for patch in patches:
        expected, replacement = bytes.fromhex(patch["expected"]), bytes.fromhex(patch["replacement"])
        output.extend(struct.pack("<II", patch["offset"], len(expected)))
        output.extend(expected)
        output.extend(replacement)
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
        output = encode(project, image, manifest)
        args.output.write_bytes(output)
        print(f"Compiled {project['id']}: {len(output)} bytes, {len(compile_patches(project))} patches")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")

if __name__ == "__main__":
    main()
