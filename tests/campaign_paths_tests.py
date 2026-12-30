"""Named path decoding tests, including deliberately shifted EX opcode values."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'campaign'))
from paths import import_paths
from project import ProjectError

class PathImportTests(unittest.TestCase):
    def test_shifted_opcodes_and_signed_movement(self):
        symbols = {'PATHS':[0x8000], 'PATH_TEST':[0], 'P_SETVEL':[201], 'P_WAIT':[202], 'P_END':[203]}
        image = bytes([201, 0xf6, 202, 20, 203]) + bytes(0x8000-5)
        records, warnings = import_paths(image, symbols, ['TEST'])
        self.assertFalse(warnings)
        self.assertEqual(len(records), 3)
        self.assertEqual(records[0]['fields'][0]['value'], -10)
        self.assertEqual(records[1]['fields'][0]['value'], 20)
        self.assertEqual(records[0]['source'], 'c9f6')

    def test_branch_targets_are_readonly_and_cycles_bounded(self):
        symbols = {'PATHS':[0x8000], 'PATH_TEST':[0], 'P_DISTLESS':[30], 'P_GOTO':[32], 'P_END':[15]}
        image = bytes([30, 100, 0, 8, 0, 32, 0, 0, 15]) + bytes(0x8000-9)
        records, warnings = import_paths(image, symbols, ['TEST'])
        self.assertFalse(warnings)
        self.assertEqual([r['offset'] for r in records], [0, 5, 8])
        self.assertEqual([f['id'] for f in records[0]['fields']], ['distance-threshold'])
        self.assertFalse(records[1]['fields'])

    def test_overlapping_branch_target_rejected(self):
        symbols = {'PATHS':[0x8000], 'PATH_TEST':[0], 'P_GOTO':[32]}
        with self.assertRaisesRegex(ProjectError, 'enters an instruction'):
            import_paths(bytes([32, 1, 0])+bytes(0x8000-3), symbols, ['TEST'])

    def test_opaque_cpu_code_stops_discovery(self):
        symbols = {'PATHS':[0x8000], 'PATH_TEST':[0], 'P_START65816':[116], 'P_WAIT':[2]}
        records, warnings = import_paths(bytes([116, 2, 50])+bytes(0x8000-3), symbols, ['TEST'])
        self.assertEqual(len(records), 1)
        self.assertFalse(records[0]['fields'])
        self.assertIn('opaque opcode 116', warnings[0])

    def test_lorom_path_base_crosses_banks_linearly(self):
        symbols = {'PATHS':[0xfffe], 'PATH_TEST':[2], 'P_END':[15]}
        image = bytearray(0x10000)
        image[0x8000] = 15
        records, warnings = import_paths(image, symbols, ['PATH_TEST'])
        self.assertFalse(warnings)
        self.assertEqual(records[0]['offset'], 0x8000)

    def test_ambiguous_entry_and_opcode_collision_rejected(self):
        symbols = {'PATHS':[0x8000], 'PATH_TEST':[0, 2], 'P_END':[15]}
        with self.assertRaisesRegex(ProjectError, 'ambiguous path entry'):
            import_paths(bytes(0x8000), symbols, ['TEST'])
        symbols['PATH_TEST'] = [0]
        symbols['P_WAIT'] = [15]
        with self.assertRaisesRegex(ProjectError, 'colliding opcode'):
            import_paths(bytes(0x8000), symbols, ['TEST'])

if __name__ == '__main__':
    unittest.main()
