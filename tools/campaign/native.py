"""Import native maps from a local companion in memory; never extract ROM files.

Unknown commands stop discovery. Inline code stays opaque; only the native
self-identifying end_65816 fall-through marker permits discovery to continue. All source
outside discovered records stays untouched in the base image during compilation.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import zlib
from project import require, verify_base, compile_patches

# MapVm::execute_ready_records and spawn helpers define these fixed lengths.
LENGTHS = {0:11, 2:1, 4:5, 6:1, 8:1, 10:16, 12:5, 14:1, 16:3, 18:3,
           20:2, 22:1, 24:1, 26:1, 28:2, 30:1, 32:1, 34:1, 36:1, 38:12,
           40:4, 42:1, 44:6, 46:4, 48:2, 50:2, 52:2, 54:4, 56:5, 58:6,
           60:4, 62:5, 64:6, 66:1, 68:1, 70:6, 72:6, 74:4, 76:1, 78:1,
           80:1, 82:1, 84:1, 86:1, 88:1, 90:1, 92:5, 94:6, 96:7, 98:4,
           100:1, 102:1, 104:6, 106:6, 108:1, 110:1, 112:7, 116:10,
           118:6, 122:4, 124:7, 126:7, 128:7, 130:2, 132:1, 134:14,
           136:2, 138:2, 140:3, 142:2, 144:2, 146:2}

def read_bundle(path, experience):
    require(experience in ("original", "ex"), "experience", "expected original or ex")
    path = Path(path)
    require(48 <= path.stat().st_size <= 64*1024*1024, "bundle", "invalid size")
    data = path.read_bytes()
    require(data[:8] == b"SFOXAS01", "bundle", "unsupported companion format")
    manifest, *header = struct.unpack_from("<9I", data, 8)
    sizes, checksums = header[:4], header[4:]
    require(48 + sum(sizes) == len(data), "bundle", "invalid payload sizes")
    require(zlib.crc32(data[:-4]) == struct.unpack_from("<I", data, len(data)-4)[0],
            "bundle", "file checksum mismatch")
    payloads, at = [], 44
    for size, checksum in zip(sizes, checksums):
        payload = memoryview(data)[at:at+size]
        require(zlib.crc32(payload) == checksum, "bundle", "payload checksum mismatch")
        payloads.append(payload)
        at += size
    selected = 0 if experience == "original" else 2
    image = bytes(payloads[selected])
    symbols = {}
    for line in bytes(payloads[selected+1]).decode("utf-8").splitlines():
        match = re.match(r"^(\S+)\s+\$([0-9a-fA-F]+)(?:\s|$)", line)
        if match:
            symbols.setdefault(match[1].upper(), []).append(int(match[2], 16))
    require(image and len(image) % 0x8000 == 0, "bundle", "invalid base image")
    return image, symbols, manifest

def offset(address, size):
    require(0 <= address <= 0xffffff and address & 0x8000, "map", "address outside LoROM window")
    at = ((address >> 16) & 0x7f)*0x8000 + (address & 0x7fff)
    require(at < size, "map", "address outside base image")
    return at

def fields_for(raw):
    op = raw[0]
    fields = []
    def field(name, at, width=1, signed=False, scale=1):
        fields.append({"id": name, "offset": at, "width": width, "signed": signed,
                       "scale": scale, "value": int.from_bytes(raw[at:at+width], "little", signed=signed)*scale})
    if op in (0, 10, 38, 116, 134):
        field("delay-distance", 1, 2, True)
        for name, at in (("x", 3), ("y", 5), ("z-relative", 7)):
            field(name, at, 2, True)
    elif op in (112, 118):
        field("delay-distance", 1, scale=16)
        field("x", 2, signed=True, scale=4)
        field("y", 3, signed=True, scale=4)
        field("z-relative", 4, scale=16)
    elif op == 18:
        field("delay-distance", 1, 2, True)
    elif op == 138:
        field("delay-distance", 1, scale=16)
    elif op in (48, 50, 52):
        field({48:"rotation-x", 50:"rotation-y", 52:"rotation-z"}[op], 1)
    # Strategy pointers, native CPU routines and music references stay opaque.
    return fields

def import_records(image, roots):
    pending = list(roots)
    records, warnings, covered = {}, [], {}
    while pending:
        address = pending.pop()
        at = offset(address, len(image))
        if at in records:
            continue
        require(at not in covered, "map", f"branch enters the middle of record at {covered.get(at)}")
        require(len(records) < 65536, "map", "record discovery limit exceeded")
        op = image[at]
        length = LENGTHS.get(op, 1)
        inline_end = None
        if op == 120:
            # Same conservative marker as MapVm::skip_inline_65816. This does
            # not disassemble CPU instructions or discover their other branches.
            bank_end = min(len(image), (at // 0x8000 + 1) * 0x8000)
            for candidate in range(at + 1, bank_end - 3):
                if image[candidate] == 0xa2 and image[candidate+3] == 0x6b:
                    target = int.from_bytes(image[candidate+1:candidate+3], "little") & 0x7fff
                    if candidate + 4 < bank_end and target == (candidate + 4) % 0x8000:
                        inline_end = candidate + 4
                        length = inline_end - at
                        break
        require((address & 0xffff) + length <= 0x10000 and at + length <= len(image),
                "map", "record crosses a bank or image boundary")
        require(all(i not in covered for i in range(at, at+length)), "map", "overlapping instruction spans")
        raw = image[at:at+length]
        records[at] = {"id": f"record-{at:06x}", "offset": at, "source": raw.hex(),
                       "fields": fields_for(raw) if op in LENGTHS else []}
        covered.update((i, at) for i in range(at, at+length))
        if inline_end is not None:
            warnings.append(f"0x{address:06x}: preserved {length} opaque inline bytes; CPU branch targets not imported")
            pending.append(address + length)
            continue
        if op not in LENGTHS:
            warnings.append(f"0x{address:06x}: opaque opcode {op}; branch discovery stops here")
            continue
        if op in (2, 42):
            continue
        if op in (40, 46):
            target = int.from_bytes(raw[1:4], "little") | 0x8000
            pending.append(target)
            if op == 46:
                continue
        if op in (4, 44, 124, 126, 128):
            pos = 1 if op == 4 else 4 if op == 44 else 5
            target = (address & 0xff0000) | 0x8000 | (int.from_bytes(raw[pos:pos+2], "little") & 0x7fff)
            pending.append(target)
        pending.append(address + length)
    return [records[at] for at in sorted(records)], warnings

def import_project(bundle, experience, campaign_id, start, roots=(), path_roots=()):
    image, symbols, manifest = read_bundle(bundle, experience)
    addresses = []
    for name in [start, *roots]:
        values = set(symbols.get(name.upper(), []))
        require(len(values) == 1, name, "missing or ambiguous map symbol")
        addresses.append(values.pop())
    records, warnings = import_records(image, addresses)
    if path_roots:
        from paths import import_paths
        path_records, path_warnings = import_paths(image, symbols, path_roots)
        records.extend(path_records)
        records.sort(key=lambda r:r['offset'])
        warnings.extend(path_warnings)
    result = {"format_version": 1, "id": campaign_id, "title": campaign_id.replace("-", " ").title(),
              "revision": 1, "base": {"experience": experience, "manifest": manifest,
              "crc32": zlib.crc32(image), "size": len(image)},
              "required_mechanics": ["native-map"] + (["ex-two-player"] if experience == "ex" else []),
              "players": [1, 2] if experience == "ex" else [1], "entry": "stage",
              "missions": [{"id": "stage", "start_symbol": start.upper(), "exits": {"clear": None},
                            "records": records}]}
    if path_roots:
        result["required_mechanics"].append("native-path")
    verify_base(result, image, manifest)
    require(not compile_patches(result), "import", "no-op import generated changes")
    return result, warnings

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--report", type=Path, help="write discovery limitations as JSON")
    parser.add_argument("--experience", choices=("original", "ex"), default="ex")
    parser.add_argument("--id", default="ex-edit")
    parser.add_argument("--start", default="LEVEL1_1")
    parser.add_argument("--path", action="append", default=[], help="native PATH_ entry name to import")
    parser.add_argument("--root", action="append", default=[], help="additional known map entry symbol")
    args = parser.parse_args()
    try:
        result, warnings = import_project(args.bundle, args.experience, args.id, args.start, args.root, args.path)
        args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(f"Imported {len(result['missions'][0]['records'])} records; no-op compiled to zero patches")
        print(f"{len(warnings)} opaque inline/unknown boundaries; discovery is partial")
        if args.report:
            args.report.write_text(json.dumps(warnings, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")

if __name__ == "__main__":
    main()
