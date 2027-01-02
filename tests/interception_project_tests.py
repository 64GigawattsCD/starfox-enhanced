import copy
from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from interception_project import example,validate,encode,pressure_report
from project import ProjectError

class InterceptionProjectTests(unittest.TestCase):
    def test_owned_crew_format_validation_and_variants(self):
        from interception_format import prefix_size
        from interception_variation import generate
        source=example();legacy=encode(source,b'fixture',42)
        source['crew']=dict(pilots=['FOX','FALCO'],reserves=[dict(name='PEPPY',ship='sentinel'),dict(name='SLIPPY',ship='interceptor')])
        packed=encode(source,b'fixture',42)
        self.assertEqual(packed[:11],b'SFEINT04'+bytes([0,0,0]))
        self.assertEqual(packed[prefix_size(packed):],legacy[8:])
        self.assertEqual(generate(source,'crew-variant',2,8,True,True)[0]['crew'],source['crew'])
        for name in ('','FOX','lowercase',' NAME','NAME ','TOO-LONG-NAME!'):
            bad=copy.deepcopy(source);bad['crew']['reserves'][0]['name']=name
            with self.assertRaises(ProjectError):validate(bad)
        for size in range(prefix_size(packed)):
            with self.assertRaises(ValueError):prefix_size(packed[:size])
        bad=copy.deepcopy(source);bad['crew']['reserves'][0]['ship']='unknown'
        with self.assertRaises(ProjectError):validate(bad)
        source['lock_on']=True;self.assertEqual(encode(source,b'fixture',42)[10],1)
    def test_lock_on_format_and_variation_preservation(self):
        from interception_variation import generate
        source=example();legacy=encode(source,b'fixture',42)
        source['lock_on']=False;self.assertEqual(encode(source,b'fixture',42),legacy)
        source['lock_on']=True;packed=encode(source,b'fixture',42)
        self.assertEqual(packed[:10],b'SFEINT03'+bytes([0,0]));self.assertEqual(packed[10:],legacy[8:])
        source['ship_classes']=['interceptor','sentinel']
        self.assertEqual(encode(source,b'fixture',42)[:10],b'SFEINT03'+bytes([1,2]))
        variant,report=generate(source,'locked-variant',2,8,True,True)
        self.assertTrue(variant['lock_on']);self.assertIn('lock-on',report['pressure']['scope'])
        for value in (0,1,'true',None,[]):
            source['lock_on']=value
            with self.assertRaises(ProjectError):validate(source)
    def test_seeded_boss_budget_counts_each_threat(self):
        from interception_variation import generate
        source=example();before=copy.deepcopy(source);variants=set()
        for seed in range(32):
            result,report=generate(source,'generated',seed,8,True,True)
            self.assertEqual((result,report),generate(source,'generated',seed,8,True,True))
            self.assertLessEqual(report['budget']['used'],8)
            self.assertEqual(report['budget']['used'],pressure_report(result)['scheduled_boss_cost'])
            self.assertEqual(result['threats'],source['threats'])
            if seed==0:self.assertEqual([c['variant'] for c in report['selections']],['default','pulse'])
            variants.update(choice['variant'] for choice in report['selections'])
        self.assertEqual(variants,{'default','pulse','patrol','shields'});self.assertEqual(source,before)
        result,report=generate(source,'minimum',0,3,True,True)
        self.assertEqual(report['budget']['used'],3);self.assertTrue(all('boss_program' not in m for m in result['missions']))
        for identity,seed,budget in [('interception-demo',0,8),('new',-1,8),('new',0,2),('new',True,8)]:
            with self.assertRaises(ProjectError):generate(source,identity,seed,budget)
    def test_seeded_boss_order_and_unused_preservation(self):
        from interception_variation import generate
        source=example();source['ship_classes']=['sentinel','interceptor'];source['missions'].append(dict(id='unused'))
        result,report=generate(source,'new',7,8,True,True)
        source['threats'].reverse();source['missions'].reverse()
        reordered,repeated=generate(source,'new',7,8,True,True)
        self.assertEqual(report['selections'],repeated['selections'])
        self.assertEqual(result['ship_classes'],source['ship_classes'])
        self.assertEqual(next(m for m in result['missions'] if m['id']=='unused'),dict(id='unused'))
        self.assertEqual(encode(result,b'fixture',42),encode(reordered,b'fixture',42))
    def test_seeded_boss_rejects_incompatible_layout_before_mutation(self):
        from interception_variation import generate
        source=example();source['missions'][0]['interior']=[dict(id=1,minimum=[-60,-280,-244],maximum=[-52,-270,-236])]
        validate(source);before=copy.deepcopy(source)
        with self.assertRaisesRegex(ProjectError,'weak point.*intersects'):generate(source,'new',0,8,True,True)
        self.assertEqual(source,before)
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
