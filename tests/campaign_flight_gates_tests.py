"""Asset-free gate origin authoring checks."""
import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'campaign'))
from flight_gates import bind, validate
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

if __name__ == '__main__': unittest.main()
