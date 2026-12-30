"""Native map import tests with authored bytecode, no game assets."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "campaign"))
import native
import project

class NativeImportTests(unittest.TestCase):
    def test_compact_spawn_and_opaque_tail(self):
        data = bytes.fromhex("7001fc03040506ff") + bytes(0x8000-8)
        records, warnings = native.import_records(data, [0x8000])
        self.assertEqual(len(records), 2)
        self.assertEqual({f["id"]:f["value"] for f in records[0]["fields"]},
                         {"delay-distance":16, "x":-16, "y":12, "z-relative":64})
        self.assertEqual(records[1]["source"], "ff")
        self.assertEqual(records[1]["fields"], [])
        self.assertEqual(len(warnings), 1)

    def test_inline_marker_preserved_as_one_opaque_span(self):
        # start_65816; opaque bytes; LDX #next_offset; RTL; mapend
        data = bytes.fromhex("78eaea a207006b 02") + bytes(0x8000-8)
        records, warnings = native.import_records(data, [0x8000])
        self.assertEqual(records[0]["source"], "78eaeaa207006b")
        self.assertEqual(records[0]["fields"], [])
        self.assertEqual(records[1]["offset"], 7)
        self.assertEqual(len(warnings), 1)

    def test_inline_marker_cannot_wrap_to_start_of_bank(self):
        data = bytearray(0x8000)
        data[-5:] = bytes.fromhex("78a200006b")
        records, warnings = native.import_records(data, [0xfffb])
        self.assertEqual(len(records), 1)
        self.assertEqual(records[0]['source'], '78')
        self.assertIn('branch discovery stops', warnings[0])

    def test_loop_is_bounded_and_mid_record_branch_rejected(self):
        # maploop to itself, then mapend
        data = bytes.fromhex("040000020002") + bytes(0x8000-6)
        records, _ = native.import_records(data, [0x8000])
        self.assertEqual(len(records), 2)
        bad = bytes.fromhex("040100020002") + bytes(0x8000-6)
        with self.assertRaisesRegex(project.ProjectError, "middle of record"):
            native.import_records(bad, [0x8000])

    def test_native_calls_follow_callee_and_return_site(self):
        data = bytes.fromhex("2806000002002a") + bytes(0x8000-7)
        records, _ = native.import_records(data, [0x8000])
        self.assertEqual([r["offset"] for r in records], [0, 4, 6])

    def test_corrupt_companion_rejected_and_real_layout_imported(self):
        image = bytes.fromhex("7001fc0304050602") + bytes(0x8000-8)
        symbols = b"LEVEL1_1 $008000\n"
        payloads = [image, symbols, image, symbols]
        header = b"SFOXAS01" + struct.pack("<9I", 123, *(len(x) for x in payloads),
                                          *(zlib.crc32(x) for x in payloads))
        content = header + b"".join(payloads)
        content += struct.pack("<I", zlib.crc32(content))
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "authored.bin"
            path.write_bytes(content)
            imported, warnings = native.import_project(path, "ex", "authored", "LEVEL1_1")
            self.assertFalse(warnings)
            self.assertEqual(project.compile_patches(imported), [])
            path.write_bytes(content[:-1])
            with self.assertRaisesRegex(project.ProjectError, "payload sizes"):
                native.read_bundle(path, "ex")
            corrupt = bytearray(content)
            corrupt[45] ^= 1
            path.write_bytes(corrupt)
            with self.assertRaisesRegex(project.ProjectError, "file checksum"):
                native.read_bundle(path, "ex")
            corrupt[-4:] = struct.pack("<I", zlib.crc32(corrupt[:-4]))
            path.write_bytes(corrupt)
            with self.assertRaisesRegex(project.ProjectError, "payload checksum"):
                native.read_bundle(path, "ex")

    def test_campaign_recipe_merges_shared_source_without_mutation(self):
        import copy
        from campaign_example import merge_records
        a=dict(id='record-a',offset=10,source='aabb',fields=[])
        b=dict(id='record-b',offset=12,source='cc',fields=[])
        left=[a];right=[copy.deepcopy(a),b];before=copy.deepcopy((left,right))
        merged=merge_records(left,right)
        self.assertEqual(merged,[a,b]);self.assertEqual((left,right),before)
        merged[0]['source']='ffff';self.assertEqual((left,right),before)
        with self.assertRaisesRegex(project.ProjectError,'imports disagree'):
            merge_records(left,[dict(a,source='1122')])
        with self.assertRaisesRegex(project.ProjectError,'partially overlap'):
            merge_records(left,[dict(b,offset=11)])

if __name__ == "__main__":
    unittest.main()
