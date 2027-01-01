"""Negative package fixtures: success must require actual embedded artwork."""
import importlib.util
import hashlib
from pathlib import Path
import struct
import tempfile
import unittest
import warnings
import zipfile

spec = importlib.util.spec_from_file_location('android_package',
    Path(__file__).resolve().parents[1] / 'tools/check_android_package.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class AndroidPackageTest(unittest.TestCase):
    def fixture(self, root, extra=None, omit='', machine=183, payload=None,
                duplicate=False, native_suffix=b'', abi='arm64-v8a', elf_class=2,
                alignment=None, segment_type=1):
        header = bytearray(120)
        header[:6] = b'\x7fELF' + bytes((elf_class, 1))
        struct.pack_into('<HH', header, 16, 3, machine)
        wide = elf_class == 2
        struct.pack_into('<Q' if wide else '<I', header, 32 if wide else 28, 64)
        struct.pack_into('<HHH', header, 52 if wide else 40, 64 if wide else 52,
                         56 if wide else 32, 1)
        page = alignment if alignment is not None else (16384 if wide else 4096)
        fields = ((segment_type, 5, 0, 0, 0, 120, 120, page) if wide else
                  (segment_type, 0, 0, 0, 120, 120, 5, page))
        struct.pack_into('<IIQQQQQQ' if wide else '<IIIIIIII', header, 64, *fields)
        backdrop = root / 'expected.bmp'
        backdrop.write_bytes(b'BM' + bytes(range(2, 80)))
        entries = {'AndroidManifest.xml': b'manifest', 'classes.dex': b'dex'}
        for library in ('main', 'SDL3', 'c++_shared'):
            entries[f'lib/{abi}/lib{library}.so'] = bytes(header)
        entries[f'lib/{abi}/libmain.so'] += backdrop.read_bytes() if payload is None else payload
        entries[f'lib/{abi}/libmain.so'] += native_suffix
        if extra:
            entries[extra] = b'forbidden'
        entries.pop(omit, None)
        path = root / 'fixture.apk'
        with zipfile.ZipFile(path, 'w') as apk:
            for name, data in entries.items():
                apk.writestr(name, data)
            if duplicate:
                with warnings.catch_warnings():
                    warnings.simplefilter('ignore', UserWarning)
                    apk.writestr('classes.dex', b'other')
        return path, [backdrop]

    def test_tv_architecture(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            options = dict(abi='armeabi-v7a', machine=40, elf_class=1)
            path, backdrops = self.fixture(root, **options)
            self.assertEqual(module.check(path, backdrops, abi='armeabi-v7a'), 1)
            with self.assertRaises(ValueError):
                module.check(path, backdrops)  # TV artifact cannot masquerade as phone APK.
            for change in ({'machine': 183}, {'elf_class': 2},
                           {'omit': 'lib/armeabi-v7a/libSDL3.so'},
                           {'extra': 'lib/arm64-v8a/libmain.so'}):
                path, backdrops = self.fixture(root, **(options | change))
                with self.subTest(change=change), self.assertRaises(ValueError):
                    module.check(path, backdrops, abi='armeabi-v7a')
            with self.assertRaises(ValueError):
                module.check(path, backdrops, abi='unknown')

    def test_phone_page_alignment(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for changes in ({'alignment': 4096}, {'alignment': 24576}, {'segment_type': 0}):
                with self.subTest(changes=changes), self.assertRaises(ValueError):
                    module.check(*self.fixture(root, **changes))
            self.assertEqual(module.check(*self.fixture(root, alignment=65536)), 1)

    def test_runtime_and_private_data(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            self.assertEqual(module.check(*self.fixture(root)), 1)
            for entry in ('lib/arm64-v8a/libstarfox_quest.so', 'lib/arm64-v8a/libandroid.so',
                          'lib/arm64-v8a/liblog.so', 'lib/x86_64/libmain.so', 'assets/game.sfc',
                          'assets/game.smc', 'assets/Starfox-Assets.BIN', 'release.p12',
                          'release.jks', 'release.keystore', 'assets/docs/private.txt'):
                with self.subTest(entry=entry), self.assertRaises(ValueError):
                    module.check(*self.fixture(root, extra=entry))
            for kwargs in ({'omit': 'lib/arm64-v8a/libmain.so'}, {'machine': 62},
                           {'duplicate': True}, {'payload': b'BM'}, {'payload': bytes(range(80))}):
                with self.subTest(kwargs=kwargs), self.assertRaises(ValueError):
                    module.check(*self.fixture(root, **kwargs))
            path, _ = self.fixture(root)
            with self.assertRaises(ValueError):
                module.check(path, [])

    def test_declared_assets_only(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            assets = root / 'assets/enhanced-backdrops'
            assets.mkdir(parents=True)
            (assets / 'current.bmp').write_bytes(b'BM-current')
            (assets / 'obsolete.bmp').write_bytes(b'BM-obsolete')
            declaration = '--resource "200=${CMAKE_CURRENT_SOURCE_DIR}/assets/enhanced-backdrops/current.bmp"\n'
            source = root / 'CMakeLists.txt'
            source.write_text(declaration)
            self.assertEqual(module.source_backdrops(root), [(assets / 'current.bmp').resolve()])
            for content in ('', declaration * 2, declaration.replace('current.bmp', 'missing.bmp'),
                            declaration.replace('current.bmp', '../outside.bmp')):
                source.write_text(content)
                with self.subTest(content=content), self.assertRaises(ValueError):
                    module.source_backdrops(root)

    def test_shared_source_declarations(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            assets = root / 'assets/enhanced-backdrops'
            assets.mkdir(parents=True)
            (assets / 'current.bmp').write_bytes(b'BM-current')
            (assets / 'obsolete.bmp').write_bytes(b'BM-obsolete')
            source = root / 'CMakeLists.txt'
            source.write_text('starfox_enhanced_backdrop_resources(\n'
                              'STARFOX_EMBED_BACKDROP_ARGS STARFOX_EMBED_BACKDROP_FILES)\n')
            header = root / 'include/starfox/render/enhanced_backdrop_library.hpp'
            header.parent.mkdir(parents=True)
            declaration = 'EnhancedBackdropAsset{"assets/enhanced-backdrops/current.bmp", 1}\n'
            header.write_text(declaration)
            self.assertEqual(module.source_backdrops(root), [(assets / 'current.bmp').resolve()])
            for content in ('', declaration * 2, declaration.replace('current.bmp', 'missing.bmp'),
                            declaration.replace('current.bmp', '../outside.bmp'),
                            declaration.replace('current.bmp', 'current.png')):
                header.write_text(content)
                with self.subTest(content=content), self.assertRaises(ValueError):
                    module.source_backdrops(root)
            header.write_text(declaration)
            with source.open('a') as output:
                output.write('--resource "200=${CMAKE_CURRENT_SOURCE_DIR}/assets/enhanced-backdrops/current.bmp"\n')
            with self.assertRaises(ValueError):
                module.source_backdrops(root)

    def test_split_embedded_backdrop(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            backdrop_bytes = b'BM' + b''.join(
                hashlib.sha256(str(index).encode()).digest()
                for index in range(600))
            parts = [backdrop_bytes[offset:offset + 8192]
                     for offset in range(0, len(backdrop_bytes), 8192)]
            path, backdrops = self.fixture(
                root, payload=b'\0'.join(parts))
            backdrops[0].write_bytes(backdrop_bytes)
            self.assertEqual(module.check(path, backdrops), 1)
            missing_path, backdrops = self.fixture(
                root, payload=b'\0'.join(parts[:-1]))
            backdrops[0].write_bytes(backdrop_bytes)
            with self.assertRaises(ValueError):
                module.check(missing_path, backdrops)

    def test_native_build_markers(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            markers = ['EGL window released before Vulkan claim', 'transition \u2013 \u2713']
            path, backdrops = self.fixture(root, native_suffix='\0'.join(markers).encode('utf-8'))
            self.assertEqual(module.check(path, backdrops, markers), 1)
            for required in ([''], ['missing'], [markers[0], 'missing'],
                             [markers[0].lower()]):
                with self.subTest(required=required), self.assertRaises(ValueError):
                    module.check(path, backdrops, required)
            stale, backdrops = self.fixture(root)
            with zipfile.ZipFile(stale, 'a') as apk:
                apk.writestr('assets/stale-build.log', markers[0].encode('utf-8'))
            with self.assertRaises(ValueError):
                module.check(stale, backdrops, [markers[0]])

    def test_embedded_lossless_png(self):
        # Same real 3x2 RGB fixture decoded in backdrop_png_tests.cpp.
        data = bytes((137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,3,0,0,0,2,
                      8,2,0,0,0,18,22,241,77,0,0,0,24,73,68,65,84,120,156,99,248,207,
                      192,192,0,193,255,255,255,231,81,178,96,96,96,0,0,70,161,6,97,3,
                      96,28,182,0,0,0,0,73,69,78,68,174,66,96,130))
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = root / 'expected.png'
            image.write_bytes(data)
            apk, _ = self.fixture(root, payload=data)
            self.assertEqual(module.check(apk, [image]), 1)
            apk, _ = self.fixture(root, payload=data[:-1])
            with self.assertRaises(ValueError):
                module.check(apk, [image])
            image.write_bytes(data[:8])
            with self.assertRaises(ValueError):
                module.check(apk, [image])


if __name__ == '__main__':
    unittest.main()
