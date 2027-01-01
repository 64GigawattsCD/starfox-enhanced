"""Inspect the ordinary Android APK without extracting or installing it."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import zipfile


def source_backdrops(root):
    """Read the actual portable resource list, not every obsolete BMP on disk."""
    source = (root / 'CMakeLists.txt').read_text(encoding='utf-8')
    entries = re.findall(r'^\s*--resource "(\d+)=\$\{CMAKE_CURRENT_SOURCE_DIR\}/'
                         r'(assets/enhanced-backdrops/[^"\r\n]+\.(?:bmp|png))"', source, re.M)
    if re.search(r'starfox_enhanced_backdrop_resources\(\s*'
                 r'STARFOX_EMBED_BACKDROP_ARGS\s+STARFOX_EMBED_BACKDROP_FILES\)', source):
        if entries:
            raise ValueError('Mixed manual and shared backdrop resource declarations')
        catalogue = (root / 'include/starfox/render/enhanced_backdrop_library.hpp').read_text(encoding='utf-8')
        declared = re.findall(r'EnhancedBackdropAsset\{\s*"([^"\r\n]+)"', catalogue)
        entries = [(str(200 + index), path) for index, path in enumerate(declared)]
    if not entries:
        raise ValueError('No enhanced backdrop resource declarations found')
    identifiers = [int(identifier) for identifier, _ in entries]
    if len(identifiers) != len(set(identifiers)):
        raise ValueError('Duplicate enhanced backdrop resource IDs')
    paths = []
    for _, relative in entries:
        if not relative.startswith('assets/enhanced-backdrops/') or not relative.endswith(('.bmp', '.png')):
            raise ValueError(f'Invalid declared backdrop path: {relative}')
        path = (root / relative).resolve()
        if not path.is_relative_to((root / 'assets/enhanced-backdrops').resolve()):
            raise ValueError(f'Backdrop escapes asset directory: {relative}')
        if not path.is_file():
            raise ValueError(f'Missing declared backdrop: {relative}')
        paths.append(path)
    if len(paths) != len(set(paths)):
        raise ValueError('Duplicate enhanced backdrop resource paths')
    return paths


def check_load_alignment(library, size, header, abi):
    wide = abi == 'arm64-v8a'
    page_size = 16384 if wide else 4096
    offset = struct.unpack_from('<Q' if wide else '<I', header, 32 if wide else 28)[0]
    entry_size, count = struct.unpack_from('<HH', header, 54 if wide else 42)
    expected_size = 56 if wide else 32
    if (entry_size != expected_size or not 1 <= count <= 256 or
            offset < (64 if wide else 52) or offset + count * entry_size > size):
        raise ValueError('Invalid ELF program header table')
    library.seek(offset)
    table = library.read(count * entry_size)
    loads = 0
    for index in range(count):
        fields = struct.unpack_from('<IIQQQQQQ' if wide else '<IIIIIIII', table, index * entry_size)
        if fields[0] != 1:  # PT_LOAD
            continue
        loads += 1
        file_offset, address = fields[2:4] if wide else fields[1:3]
        file_size, memory_size = fields[5:7] if wide else fields[4:6]
        alignment = fields[7]
        if (alignment < page_size or alignment & (alignment - 1) or
                file_offset % page_size != address % page_size or
                file_size > memory_size or file_offset + file_size > size):
            raise ValueError(f'ELF load segment is not valid for {page_size}-byte pages')
    if not loads:
        raise ValueError('ELF has no loadable segments')


def check(path, backdrops, native_markers=(), abi='arm64-v8a'):
    architectures = {'arm64-v8a': (2, 183), 'armeabi-v7a': (1, 40)}
    if abi not in architectures:
        raise ValueError(f'Unsupported Android ABI: {abi}')
    elf_class, machine = architectures[abi]
    if not backdrops:
        raise ValueError('At least one expected backdrop is required')
    with zipfile.ZipFile(path) as apk:
        entries = apk.infolist()
        names = [entry.filename for entry in entries]
        if len(names) != len(set(names)):
            raise ValueError("APK contains duplicate entry names")
        required = ("AndroidManifest.xml", "classes.dex", f"lib/{abi}/libmain.so",
                    f"lib/{abi}/libSDL3.so", f"lib/{abi}/libc++_shared.so")
        for name in required:
            if name not in names or apk.getinfo(name).file_size == 0:
                raise ValueError(f"Missing/empty runtime entry: {name}")
            if name.endswith('.so'):
                with apk.open(name) as library:
                    header = library.read(64)
                if (len(header) != 64 or header[:6] != b'\x7fELF' + bytes((elf_class, 1)) or
                        struct.unpack_from('<HH', header, 16) != (3, machine)):
                    raise ValueError(f'Runtime is not an {abi} ELF shared object: {name}')
                with apk.open(name) as library:
                    check_load_alignment(library, apk.getinfo(name).file_size, header, abi)
        for name in names:
            lower = name.lower()
            if lower.startswith('lib/') and (not lower.startswith(f'lib/{abi}/') or
                    lower.endswith(('/libandroid.so', '/liblog.so', '/libstarfox_quest.so'))):
                raise ValueError(f'Wrong ABI, VR entry or Android system link stub: {name}')
            if lower.endswith(('.sfc', '.smc', 'starfox-assets.bin', '.p12', '.jks', '.keystore')):
                raise ValueError(f'Private game/signing data in APK: {name}')
            if lower.startswith(("assets/docs/", "docs/")):
                raise ValueError(f"Unexpected development documentation: {name}")
        native = apk.read(f"lib/{abi}/libmain.so")
        for marker in native_markers:
            if not marker or marker.encode('utf-8') not in native:
                raise ValueError(f'Native runtime lacks required build marker: {marker!r}')
        for backdrop_path in backdrops:
            backdrop = backdrop_path.read_bytes()
            if not backdrop.startswith((b"BM", b"\x89PNG\r\n\x1a\n")) or len(backdrop) < 54:
                raise ValueError(f"Expected a nonempty PNG/BMP backdrop: {backdrop_path}")
            if backdrop not in native:
                # Mobile builds keep each asset in bounded compiler units.
                # The generator's round-trip test checks every byte; here we
                # probe the first, middle, and last source chunks in the APK.
                # Scanning a 200+ MB ELF for every 8 KiB chunk would turn
                # package verification into a multi-terabyte search.
                chunk_count = (len(backdrop) + 8191) // 8192
                positions = {0, chunk_count // 2, chunk_count - 1}
                if any(backdrop[index * 8192:(index + 1) * 8192] not in native
                       for index in positions):
                    raise ValueError(
                        f"Native runtime lacks expected backdrop data: {backdrop_path}")
        if apk.testzip():
            raise ValueError('Corrupt APK entry')
    return len(backdrops)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument('--abi', choices=('arm64-v8a', 'armeabi-v7a'), default='arm64-v8a')
    parser.add_argument("--backdrop", type=Path, action="append", default=[],
                        help="Expected embedded BMP; repeat for every bundled backdrop")
    parser.add_argument('--source-root', type=Path,
                        help='Verify every enhanced backdrop in the catalogue used by runtime CMake')
    parser.add_argument('--native-marker', action='append', default=[],
                        help='Require this exact UTF-8 diagnostic in libmain.so; repeat for each build feature')
    args = parser.parse_args()
    backdrops = args.backdrop + (source_backdrops(args.source_root) if args.source_root else [])
    count = check(args.apk, backdrops, args.native_marker, args.abi)
    print(f'Android payload verified: {args.abi} runtimes and ELF page alignment, no system stubs/ROM/BIN/signing files/docs; '
          f'{count} backdrop resources present')
    if args.native_marker:
        print(f'Native build markers verified: {len(args.native_marker)}')
    digest = hashlib.sha256()
    with args.apk.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b''):
            digest.update(block)
    print(f"APK SHA-256: {digest.hexdigest()}")


if __name__ == "__main__":
    main()
