"""Asset-free gate origin authoring checks."""
import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'campaign'))
from flight_gates import bind, bind_authored, validate
from project import ProjectError


def fixture():
    plan = {'format_version': 1, 'origin_record': 'record-000000', 'maximum_step': 512,
            'gates': [{'distance': 1000, 'x': 0, 'y': 0, 'half_width': 64, 'half_height': 64}]}
    mission = {'records': [{'id': 'record-000000', 'offset': 0, 'source': '120004',
                           'fields': [{'offset': 1, 'width': 2, 'signed': True, 'scale': 1, 'value': 1024}]}]}
    return plan, mission, bytes.fromhex('12000400')


class FlightGatePlanTests(unittest.TestCase):
    def test_origin_and_owned_copy(self):
        p, m, image = fixture(); before = copy.deepcopy((p, m))
        result = bind(p, m, image)
        self.assertEqual(result['origin_cursor'], 0x8003)
        self.assertEqual(result['maximum_step'], 512)
        self.assertEqual(result['origin_wait'], 1024)
        result['gates'][0]['x'] = 1
        self.assertEqual((p, m), before)

    def test_geometry_and_strict_types(self):
        for key, value in [('distance', 0), ('distance', True), ('x', 32769), ('half_width', 0), ('half_height', -1)]:
            p, _, _ = fixture(); p['gates'][0][key] = value
            with self.assertRaises(ProjectError): validate(p)
        for value in [[], [fixture()[0]['gates'][0]] * 65, [fixture()[0]['gates'][0]] * 2]:
            p, _, _ = fixture(); p['gates'] = value
            with self.assertRaises(ProjectError): validate(p)
        for key, value in [('format_version', 2), ('maximum_step', 0), ('maximum_step', 32768)]:
            p, _, _ = fixture(); p[key] = value
            with self.assertRaises(ProjectError): validate(p)

    def test_unobservable_changed_and_ambiguous_origins(self):
        p, m, image = fixture()
        p['maximum_step'] = 1024
        with self.assertRaises(ProjectError): bind(p, m, image)
        for mutate in [lambda m: m.update(kind='arena-sentry'),
                       lambda m: m['records'].clear(),
                       lambda m: m['records'].append(copy.deepcopy(m['records'][0])),
                       lambda m: m['records'][0]['fields'][0].update(value=1025),
                       lambda m: m['records'][0].update(source='120003')]:
            p, m, image = fixture(); mutate(m)
            with self.assertRaises(ProjectError): bind(p, m, image)

    def test_compiled_edits_and_program_ownership(self):
        p, m, image = fixture()
        for options in [{'patches': [{'offset': 1, 'expected': '00'}]}, {'owned_spans': [(0, 3)]}]:
            with self.assertRaises(ProjectError): bind(p, m, image, **options)
        self.assertEqual(bind(p, m, image, owned_spans=[(3, 4)])['origin_cursor'], 0x8003)

    def test_bank_and_image_boundaries(self):
        p, m, image = fixture()
        with self.assertRaises(ProjectError): bind(p, m, image[:3])
        m['records'][0].update(id='record-007ffd', offset=0x7ffd)
        p['origin_record'] = 'record-007ffd'
        with self.assertRaises(ProjectError): bind(p, m, bytes(0x7ffd) + image)

class AuthoredGateOriginTests(unittest.TestCase):
    def fixture(self):
        from campaign_mission_tests import example, IMAGE, SYMBOLS, PROJECT
        p, _, _ = fixture();p.pop('origin_record')
        p.update(origin_program='encounter', origin_command='arches-begin')
        program = example()
        program['commands'].append({'id': 'arches-begin', 'op': 'wait-distance', 'distance': 1024})
        project = copy.deepcopy(PROJECT);project['map_programs'] = [program]
        return p, project['missions'][0], project, IMAGE, SYMBOLS

    def test_compiler_metadata_matches_instruction_and_legacy_bytes(self):
        import mission
        p, m, project, image, symbols = self.fixture();program = project['map_programs'][0]
        before = copy.deepcopy((p, project));markers = {}
        start, code = mission.assemble(program, project, image, symbols, wait_markers=markers)
        self.assertEqual((start, code), mission.assemble(program, project, image, symbols))
        bound = bind_authored(p, m, project, image, symbols)
        at = ((bound['origin_cursor'] >> 16) * 0x8000) + (bound['origin_cursor'] & 0x7fff) - start
        self.assertEqual(code[at-3:at], bytes.fromhex('120004'))
        self.assertEqual(bound['origin_wait'], 1024)
        self.assertEqual(markers['arches-begin']['origin_cursor'], bound['origin_cursor'])
        self.assertEqual((p, project), before)
        # Inserting earlier emitted instructions relocates the bound cursor.
        program['commands'].insert(0, {'id': 'approach', 'op': 'wait-distance', 'distance': 600})
        self.assertEqual(bind_authored(p, m, project, image, symbols)['origin_cursor'], bound['origin_cursor'] + 3)

    def test_invalid_program_origins(self):
        for mutation in [lambda p, m, project: p.update(origin_program='missing'),
                         lambda p, m, project: p.update(origin_command='enemy'),
                         lambda p, m, project: p.update(maximum_step=1024),
                         lambda p, m, project: m.update(kind='arena-sentry'),
                         lambda p, m, project: project['map_programs'][0].update(mission='elsewhere'),
                         lambda p, m, project: project['map_programs'].append(copy.deepcopy(project['map_programs'][0]))]:
            p, m, project, image, symbols = self.fixture();mutation(p, m, project)
            with self.assertRaises(ProjectError): bind_authored(p, m, project, image, symbols)
        p, m, project, image, symbols = self.fixture();p['origin_record'] = 'record-000000'
        with self.assertRaises(ProjectError): validate(p)

    def test_failed_assembly_does_not_publish_partial_markers(self):
        import mission
        p, m, project, image, symbols = self.fixture();program = project['map_programs'][0]
        program['commands'].insert(0, {'id': 'early', 'op': 'wait-distance', 'distance': 600})
        program['commands'][1]['shape'] = 'MISSING'
        markers = {'existing': {'origin_cursor': 123}}
        with self.assertRaises(ProjectError): mission.assemble(program, project, image, symbols, wait_markers=markers)
        self.assertEqual(markers, {'existing': {'origin_cursor': 123}})

class CompiledGatePlanTests(unittest.TestCase):
    def test_project_capability_and_pack_envelope(self):
        import struct, zlib
        from campaign_project_tests import fixture as project_fixture
        import project as project_module
        from compile import encode
        plan, marker, image = fixture();p = project_fixture()
        p['base'].update(size=len(image), crc32=zlib.crc32(image))
        p['missions'][0]['records'] = marker['records'];p['missions'][0]['records'][0]['fields'] = []
        p['required_mechanics'] += ['native-route', 'native-flight-gates']
        legacy = encode(p, image, 123)
        p['missions'][0]['flight_gates'] = plan
        project_module.validate(p);packed = encode(p, image, 123)
        self.assertEqual(packed[:8], b'SFECPK15')
        size = struct.unpack_from('<I', packed, 8)[0]
        self.assertEqual(packed[12:12+size], legacy)
        self.assertEqual(struct.unpack_from('<6I', packed, 12+size), (1, 1, 0x8003, 1024, 512, 1))
        self.assertEqual(struct.unpack_from('<I', packed, len(packed)-4)[0], zlib.crc32(packed[:-4]))
        plan['completion_exit']='native-11'
        with self.assertRaises(ProjectError): project_module.validate(p)
        p['missions'][0]['exits']['native-11']=None
        project_module.validate(p);routed=encode(p,image,123)
        self.assertEqual(routed[:8],b'SFECPK16')
        self.assertEqual(struct.unpack_from('<I',routed,len(routed)-8)[0],11)
        for invalid in ('clear','native-8','native-10','native-17',11,None):
            plan['completion_exit']=invalid
            with self.assertRaises(ProjectError): project_module.validate(p)
        plan['completion_exit']='native-11'
        p['required_mechanics'].remove('native-flight-gates')
        with self.assertRaises(ProjectError): project_module.validate(p)

if __name__ == '__main__': unittest.main()
