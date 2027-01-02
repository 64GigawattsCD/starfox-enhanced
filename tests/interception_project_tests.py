import copy
from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from interception_project import example,validate,encode,pressure_report
from project import ProjectError

class InterceptionProjectTests(unittest.TestCase):
    def test_pressure_deadlines_and_repeated_boss_costs(self):
        source=example();before=copy.deepcopy(source);report=pressure_report(source)
        self.assertEqual([r['arrival_tick'] for r in report['arrivals']],[500,600,1159])
        self.assertEqual(report['no_interception_loss_tick'],1159)
        self.assertEqual(report['minimum_damage_to_prevent'],11)
        self.assertEqual(report['scheduled_boss_cost'],8)
        self.assertEqual(source,before)
        source['threats'].reverse();source['missions'].reverse();self.assertEqual(pressure_report(source),report)
    def test_pressure_tick_boundaries_unknown_cost_and_unused(self):
        source=example();source['threats']=[dict(id=1,mission='guard',start=[-3,2],launch_tick=0,speed=2,damage=99)]
        report=pressure_report(source)
        self.assertEqual(report['arrivals'][0]['arrival_tick'],2)
        self.assertIsNone(report['no_interception_loss_tick']);self.assertEqual(report['no_interception_home_health'],1)
        self.assertEqual(report['minimum_damage_to_prevent'],0);self.assertEqual(report['unused_encounters'],['shield'])
        source['threats'][0].update(launch_tick=1,damage=100)
        self.assertEqual(pressure_report(source)['no_interception_loss_tick'],2)
        source['threats'][0].update(launch_tick=10,speed=64)
        self.assertEqual(pressure_report(source)['no_interception_loss_tick'],10)
        from arena_boss import pulse_sentry
        program=pulse_sentry();program[0]['health']=361;source['missions'][0]['boss_program']=program
        report=pressure_report(source);self.assertIsNone(report['scheduled_boss_cost'])
        self.assertEqual(report['unpriced_encounters'],['guard']);self.assertEqual(report['known_boss_cost_subtotal'],0)
    def test_pressure_simultaneous_impacts_and_future_launches(self):
        source=example();source['threats']=[dict(id=i+1,mission='guard',start=[1,1],launch_tick=0 if i<2 else 1000000,speed=1,damage=50) for i in range(3)]
        report=pressure_report(source);self.assertEqual(report['no_interception_loss_tick'],1)
        self.assertEqual(report['no_interception_end_tick'],1);self.assertEqual(report['scheduled_damage'],150)
        self.assertEqual(report['arrivals'][-1]['arrival_tick'],1000000)
    def test_canonical_order_and_source_isolation(self):
        source=example();before=copy.deepcopy(source);image=b'fixture base'
        packed=encode(source,image,42)
        self.assertEqual(source,before)
        source['missions'].reverse();source['threats'].reverse()
        self.assertEqual(encode(source,image,42),packed)
        self.assertEqual(packed[:8],b'SFEINT01')
        self.assertEqual(packed[30],3)
        self.assertEqual(struct.unpack_from('<HH',packed,31),(1,1))
        self.assertEqual(struct.unpack_from('<HH',packed,71),(3,2))
        size=struct.unpack_from('<I',packed,91)[0]
        self.assertEqual(size,len(packed)-95)
        self.assertEqual(packed[95:103],b'SFECPK12')
    def test_invalid_definitions(self):
        mutations=[lambda s:s.update(home_health=0),lambda s:s.update(fleet_speed=65),
            lambda s:s.update(contact_radius=True),lambda s:s.update(title='bad\0title'),
            lambda s:s.update(home=[4097,0]),lambda s:s.update(missions=[None]),
            lambda s:s.update(threats=[]),lambda s:s['threats'][0].update(mission='missing'),
            lambda s:s['threats'][0].update(start=[0,0]),lambda s:s['threats'][0].update(launch_tick=-1),
            lambda s:s['threats'][1].update(id=1),lambda s:s['missions'].append(copy.deepcopy(s['missions'][0])),
            lambda s:s['missions'][0].update(terrain=[0]*80),lambda s:s['missions'][0].update(records=[])]
        for mutate in mutations:
            with self.subTest(mutation=mutate):
                source=example();mutate(source)
                with self.assertRaises(ProjectError):validate(source)
    def test_ship_classes_and_legacy_encoding(self):
        source=example();legacy=encode(source,b'fixture',42)
        source['ship_classes']=['balanced','balanced'];self.assertEqual(encode(source,b'fixture',42),legacy)
        source['ship_classes']=['interceptor','sentinel'];packed=encode(source,b'fixture',42)
        self.assertEqual(packed[:10],b'SFEINT02'+bytes([1,2]));self.assertEqual(packed[10:],legacy[8:])
        for invalid in ([],['balanced'],['sentinel']*3,['unknown','balanced'],[True,'balanced']):
            source['ship_classes']=invalid
            with self.assertRaises(ProjectError):validate(source)
    def test_maximum_threat_count(self):
        source=example();source['threats']=[dict(id=i+1,mission='guard',start=[4096,-4096],launch_tick=1000000,speed=64,damage=1000) for i in range(64)]
        self.assertEqual(encode(source,b'fixture',1)[30],64)
        source['threats'].append(dict(source['threats'][0],id=65))
        with self.assertRaises(ProjectError):validate(source)

if __name__=='__main__':unittest.main()
