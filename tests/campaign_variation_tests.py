"""Seeded authoring variations preserve source, identities and route validity."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
from campaign_project_tests import fixture
from project import validate,load,ProjectError
from variation import generate,draw

def source():
    p=fixture()
    p['required_mechanics']+=['native-route','native-map-program','native-path-program']
    p['missions'][0]['exits']={'clear':None,'native-11':'left','native-12':'right'}
    p['missions'] += [dict(id=mid,start_symbol='LEVEL2_1',exits={'clear':None},records=[]) for mid in ('left','right')]
    p['programs']=[dict(format_version=1,id='patrol',target='PATH_PATROL',commands=[
        dict(id='brief',op='wait',ticks=1),dict(id='long',op='wait',ticks=255),dict(id='done',op='end')])]
    p['map_programs']=[dict(format_version=1,id='encounter',mission='stage',target='MAP1_1B',resume_record='actor-1',commands=[
        dict(id='enemy',op='spawn-path',x=32767,y=-32768,z=1600,delay=0,shape='SHIP',path='PATH_PATROL',health=10,damage=2)])]
    return p

OPTIONS=dict(placement_radius=64,wait_percent=25,route_exits=True)

def pooled_source():
    p=source()
    p['enemy_pools']=[dict(id='patrol-choices',op='spawn-path',targets=[dict(encounter='encounter',actor='enemy')],
        variants=[dict(id='standard',shape='SHIP',path='PATH_PATROL',health=10,damage=2),
                  dict(id='light',shape='OTHER_SHIP',path='PATH_PATROL',health=6,damage=1)])]
    return p

class VariationTests(unittest.TestCase):
    def test_shield_pool_budget_and_all_variant_clearance(self):
        from boss_pools import sentry_pool
        p=self.boss_source(7);p['boss_pools']=[sentry_pool(['left','right'],7,True,True)]
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True);seen=set()
        for seed in range(24):
            result,report=generate(p,'shield-seed',seed,options)
            self.assertEqual((result,report),generate(p,'shield-seed',seed,options))
            choices=report['boss_selections'];seen.update(c['variant'] for c in choices)
            self.assertEqual(len(choices),2);self.assertLessEqual(sum(c['cost'] for c in choices),7)
        self.assertEqual(seen,{'default','pulse','patrol','shields'})
        p['required_mechanics'].append('arena-interior')
        p['missions'][1]['interior']=[dict(id=1,minimum=[-60,-280,-244],maximum=[-52,-270,-236])]
        with self.assertRaisesRegex(ProjectError,'weak point.*intersects'):validate(p)

    def test_patrol_choices_reserve_remaining_budget(self):
        from boss_pools import sentry_pool
        p=self.boss_source(6);p['boss_pools']=[sentry_pool(['left','right'],6,True)]
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True)
        seen=set()
        for seed in range(24):
            result,report=generate(p,'patrol-seed',seed,options)
            self.assertEqual((result,report),generate(p,'patrol-seed',seed,options))
            choices=report['boss_selections'];seen.update(c['variant'] for c in choices)
            self.assertEqual(len(choices),2);self.assertLessEqual(sum(c['cost'] for c in choices),6)
            for choice in choices:
                if choice['variant']=='patrol':
                    m=next(m for m in result['missions'] if m['id']==choice['mission'])
                    self.assertEqual(m['boss_program']['patrol'],dict(extent=96,period=120))
        self.assertEqual(seen,{'default','pulse','patrol'})

    def test_all_pool_patrol_choices_must_fit_geometry(self):
        from arena_boss import patrol_sentry
        p=self.boss_source(3)
        p['boss_pools'][0]['variants'][1]['program']=patrol_sentry()
        validate(p)
        target=p['boss_pools'][0]['targets'][0]
        mission=next(m for m in p['missions'] if m['id']==target)
        mission['interior']=[dict(id=1,minimum=[200,-300,-20],maximum=[220,-200,20])]
        p['required_mechanics'].append('arena-interior')
        with self.assertRaisesRegex(ProjectError,'patrol intersects'):validate(p)

    def boss_source(self,budget=4):
        from boss_pools import sentry_pool
        p=source();p['players']=[2];p['required_mechanics']+=['arena-sentry','arena-boss-program']
        for m in p['missions'][1:]:m.update(kind='arena-sentry',start_symbol='')
        p['boss_pools']=[sentry_pool(['left','right'],budget)]
        return p

    def test_route_budget_counts_branches_not_all_assignments(self):
        p=self.boss_source(6);options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,boss_route_budget=3)
        before=copy.deepcopy(p);seen_both=False
        for seed in range(24):
            result,report=generate(p,'route-capped',seed,options)
            self.assertEqual(result['generation']['version'],8)
            self.assertLessEqual(report['boss_route_costs']['maximum'],3)
            self.assertEqual(report['boss_route_costs']['budget'],3)
            seen_both |= sum(c['cost'] for c in report['boss_selections'])==6
            self.assertEqual((result,report),generate(p,'route-capped',seed,options))
        self.assertTrue(seen_both);self.assertEqual(p,before)

    def test_route_budget_reserves_across_pools_and_after_construction(self):
        p=self.boss_source(6)
        from boss_pools import sentry_pool
        p['boss_pools']=[sentry_pool(['left'],3),sentry_pool(['right'],3)]
        p['boss_pools'][1]['id']='second'
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,
                     boss_route_budget=4,campaign_layers=[['opening'],['left'],['right']])
        options['campaign_layers'][0]=[p['entry']]
        for seed in range(24):
            result,report=generate(p,'serial-capped',seed,options)
            self.assertLessEqual(sum(c['cost'] for c in report['boss_selections']),4)
            self.assertEqual(report['boss_route_costs']['maximum'],sum(c['cost'] for c in report['boss_selections']))
            q=copy.deepcopy(p);q['missions'].reverse();q['boss_pools'].reverse()
            for pool in q['boss_pools']:pool['variants'].reverse()
            self.assertEqual(report['boss_selections'],generate(q,'serial-capped',seed,options)[1]['boss_selections'])
        options['boss_route_budget']=1
        with self.assertRaisesRegex(ProjectError,'cheapest'):generate(p,'impossible',0,options)

    def test_route_budget_rejects_unpriced_repeated_and_invalid_costs(self):
        p=self.boss_source(6);options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,boss_route_budget=3)
        q=copy.deepcopy(p);q['boss_pools'][0]['targets']=['left']
        with self.assertRaisesRegex(ProjectError,'every arena'):generate(q,'unpriced',0,options)
        q=copy.deepcopy(p);q['missions'][1]['exits']['clear']=p['entry']
        with self.assertRaisesRegex(ProjectError,'repeatable'):generate(q,'repeat',0,options)
        for value in (0,-1,True,3.5,256001):
            with self.assertRaises(ProjectError):generate(p,'bad-budget',0,options|dict(boss_route_budget=value))
        with self.assertRaisesRegex(ProjectError,'enable boss choices'):generate(p,'disabled',0,options|dict(boss_choices=False))

    def test_boss_seed_budget_reproducibility_and_source_isolation(self):
        from arena_boss import pulse_sentry
        p=self.boss_source();before=copy.deepcopy(p);seen=set()
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True)
        for seed in range(24):
            result,report=generate(p,'boss-seed',seed,options)
            self.assertEqual((result,report),generate(p,'boss-seed',seed,options))
            self.assertEqual(result['generation']['version'],7)
            choices=report['boss_selections'];seen.update(c['variant'] for c in choices)
            self.assertEqual(len(choices),2);self.assertLessEqual(sum(c['cost'] for c in choices),4)
            self.assertEqual(report['boss_budgets'][0]['used'],sum(c['cost'] for c in choices))
            for choice in choices:
                mission=next(m for m in result['missions'] if m['id']==choice['mission'])
                self.assertEqual(mission.get('boss_program'),pulse_sentry() if choice['variant']=='pulse' else None)
            result['boss_pools'][0]['variants'][1]['program'][0]['health']=1
            self.assertEqual(p,before)
        self.assertEqual(seen,{'default','pulse'})

    def test_boss_pool_order_and_unrelated_options_do_not_change_choices(self):
        p=self.boss_source();q=copy.deepcopy(p)
        q['boss_pools'][0]['targets'].reverse();q['boss_pools'][0]['variants'].reverse();q['missions'].reverse()
        opts=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True)
        _,a=generate(p,'boss-a',42,opts);_,b=generate(q,'boss-b',42,dict(opts,placement_radius=64,wait_percent=25))
        self.assertEqual(a['boss_selections'],b['boss_selections'])
        self.assertEqual(a['boss_budgets'],b['boss_budgets'])

    def test_tight_boss_budget_removes_program_and_preserves_pack_layout(self):
        from arena_boss import pulse_sentry
        p=self.boss_source(2);p['missions'][1]['boss_program']=pulse_sentry()
        result,report=generate(p,'default-only',0,dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True))
        self.assertTrue(all(c['variant']=='default' for c in report['boss_selections']))
        self.assertTrue(all('boss_program' not in m for m in result['missions']))
        self.assertTrue(any(c['field']=='boss_program' and c['after'] is None for c in report['changes']))
        self.assertIn('boss_program',p['missions'][1])

    def test_boss_pool_validation_and_unfulfillable_budgets(self):
        p=self.boss_source()
        for field,value in [('max_cost',1),('max_cost',True),('max_cost',256001),('targets',[]),
                            ('targets',['stage']),('targets',['missing']),('targets',['left','left']),('variants',[])]:
            q=copy.deepcopy(p);q['boss_pools'][0][field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ProjectError):validate(q)
        for field,value in [('id','default'),('cost',0),('cost',True),('cost',1001),('program',[]),('program',False)]:
            q=copy.deepcopy(p);q['boss_pools'][0]['variants'][1][field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ProjectError):validate(q)
        q=copy.deepcopy(p);q['boss_pools'].append(copy.deepcopy(q['boss_pools'][0]))
        with self.assertRaises(ProjectError):validate(q)
        q['boss_pools'][1]['id']='other'
        with self.assertRaisesRegex(ProjectError,'more than one'):validate(q)
        q=copy.deepcopy(p);q['required_mechanics'].remove('arena-boss-program')
        with self.assertRaisesRegex(ProjectError,'arena-boss-program'):validate(q)
        with self.assertRaisesRegex(ProjectError,'define boss_pools'):
            generate(source(),'no-pools',1,dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True))

    def test_boss_choice_metadata_and_old_generators_remain_compatible(self):
        p=self.boss_source();opts=dict(placement_radius=1,wait_percent=0,route_exits=False)
        old,old_report=generate(p,'legacy',3,opts)
        disabled,report=generate(p,'disabled',3,dict(opts,boss_choices=False))
        self.assertEqual(old['generation']['version'],1)
        self.assertEqual(old_report['changes'],report['changes'])
        self.assertNotIn('boss_selections',report)
        for value in (None,0,1,'true'):
            with self.assertRaises(ProjectError):generate(p,'invalid',0,dict(opts,boss_choices=value))
        bad=copy.deepcopy(disabled);bad['generation']['options']=None
        with self.assertRaises(ProjectError):validate(bad)

    def test_boss_choices_with_constructed_branches(self):
        p=self.boss_source();p['missions'].append(dict(id='finale',kind='arena-sentry',start_symbol='',records=[],exits={'clear':None}))
        for m in p['missions'][1:3]:m['exits']['clear']='finale'
        p['boss_pools'][0]['targets'].append('finale');p['boss_pools'][0]['max_cost']=5
        result,report=generate(p,'boss-branches',42,dict(placement_radius=0,wait_percent=0,route_exits=False,
            boss_choices=True,campaign_layers=[['stage'],['left','right'],['finale']]))
        self.assertEqual(len(report['boss_selections']),3)
        self.assertEqual(report['campaign_route']['missions_per_route'],3)
        self.assertLessEqual(report['boss_budgets'][0]['used'],5);validate(result)

    def test_campaign_layers_construct_reachable_forward_graph(self):
        p=source();p['missions'].append(dict(id='finale',start_symbol='LEVEL3_1',exits={'clear':None},records=[]))
        for m in p['missions'][1:3]:m['exits']['clear']='finale'
        before=copy.deepcopy(p)
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,campaign_layers=[['stage'],['left','right'],['finale']])
        routes=set()
        for seed in range(16):
            result,report=generate(p,'constructed',seed,options)
            self.assertEqual(result['generation']['version'],6)
            missions={m['id']:m for m in result['missions']}
            self.assertEqual({target for name,target in missions['stage']['exits'].items() if name!='clear'},{'left','right'})
            self.assertEqual(missions['stage']['exits']['clear'],missions['stage']['exits']['native-11'])
            self.assertEqual(missions['left']['exits']['clear'],'finale')
            self.assertEqual(missions['right']['exits']['clear'],'finale')
            self.assertEqual(missions['finale']['exits']['clear'],None)
            self.assertEqual(report['campaign_route']['missions_per_route'],3)
            self.assertEqual(result['map_programs'],p['map_programs'])
            self.assertEqual(result['programs'],p['programs'])
            for old,new in zip(p['missions'],result['missions']):self.assertEqual(old['records'],new['records'])
            routes.add(tuple(sorted(missions['stage']['exits'].items())))
            other,again=generate(p,'constructed',seed,dict(options,campaign_layers=[['stage'],['right','left'],['finale']]))
            self.assertEqual(result['missions'],other['missions']);self.assertEqual(report['campaign_route'],again['campaign_route'])
        self.assertGreater(len(routes),1);self.assertEqual(p,before)
        for layers in ([['stage'],['left']], [['stage'],[],['finale']], [['stage'],['left','stage'],['finale']], [['stage','left'],['right'],['finale']]):
            with self.assertRaises(ProjectError):generate(p,'invalid',0,dict(options,campaign_layers=layers))
        with self.assertRaisesRegex(ProjectError,'construction or exit permutation'):
            generate(p,'invalid',0,dict(options,route_exits=True))
        p['missions'][0]['exits']={'clear':'left','native-11':'right'}
        with self.assertRaisesRegex(ProjectError,'not enough authored exits'):
            generate(p,'invalid',0,options)
        p['missions'][0]['exits']={'clear':'left'};p['missions'][1]['exits']['native-11']='right'
        with self.assertRaisesRegex(ProjectError,'not enough authored exits'):
            generate(p,'invalid',0,options)

    def supply_source(self):
        p=source();p['required_mechanics'].append('ex-bomb-collector')
        p['map_programs'][0]['commands'] += [dict(id='supply-'+str(i),op='spawn-pickup',kind='bomb',
            x=i*100,y=-150,z=1600,delay=100) for i in range(3)]
        p['supply_pools']=[dict(id='supplies',min_count=1,max_count=2,
            targets=[dict(encounter='encounter',actor='supply-'+str(i)) for i in range(3)])]
        return p

    def test_mixed_supply_kinds_are_bounded_stable_and_independent(self):
        p=self.supply_source();p['required_mechanics'].append('ex-player-pickups')
        p['supply_pools'][0]['kinds']=['wireframe','bomb','laser']
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,supply_choices=True)
        seen=set();before=copy.deepcopy(p)
        for seed in range(32):
            result,report=generate(p,'generated',seed,options)
            kinds=[c['kind'] for c in result['map_programs'][0]['commands'][1:]]
            self.assertTrue(1<=sum(k!='none' for k in kinds)<=2)
            self.assertEqual(result['generation']['version'],5);seen.update(kinds)
            reorder=copy.deepcopy(p);reorder['supply_pools'][0]['kinds'].reverse()
            reorder['supply_pools'][0]['targets'].reverse()
            other,again=generate(reorder,'generated',seed,dict(options,placement_radius=64))
            self.assertEqual(report['supply_selections'],again['supply_selections'])
            self.assertEqual(report['supply_budgets'],again['supply_budgets'])
        self.assertEqual(seen,{'bomb','laser','wireframe','none'});self.assertEqual(p,before)
        p['required_mechanics'].remove('ex-player-pickups')
        with self.assertRaisesRegex(ProjectError,'require ex-player-pickups'):validate(p)
        p['required_mechanics'].append('ex-player-pickups')
        for kinds in ([],['laser','laser'],['none'],['health'],[False]):
            p['supply_pools'][0]['kinds']=kinds
            with self.assertRaises(ProjectError):validate(p)

    def test_supply_limits_reproducibility_and_option_independence(self):
        p=self.supply_source();before=copy.deepcopy(p)
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,supply_choices=True)
        seen=set();counts=set()
        for seed in range(64):
            result,report=generate(p,'generated',seed,options)
            supplies=result['map_programs'][0]['commands'][1:]
            count=sum(c['kind']=='bomb' for c in supplies);counts.add(count)
            self.assertTrue(1<=count<=2)
            self.assertEqual(result['generation']['version'],4)
            self.assertEqual(report['supply_budgets'],[dict(pool='supplies',minimum=1,maximum=2,placed=count,slots=3)])
            self.assertEqual(len(report['supply_selections']),3)
            self.assertTrue(all(c['delay']==100 and c['z']==1600 for c in supplies))
            seen.update(c['id'] for c in supplies if c['kind']=='bomb')
            reordered=copy.deepcopy(p);reordered['supply_pools'][0]['targets'].reverse()
            other,again=generate(reordered,'generated',seed,options)
            self.assertEqual(result['map_programs'],other['map_programs'])
            self.assertEqual(report['supply_selections'],again['supply_selections'])
            varied,extra=generate(p,'generated',seed,dict(options,placement_radius=64,wait_percent=25,route_exits=True))
            self.assertEqual(report['supply_selections'],extra['supply_selections'])
        self.assertEqual(counts,{1,2});self.assertEqual(seen,{'supply-0','supply-1','supply-2'})
        self.assertEqual(p,before);self.assertNotIn('enemy_choices',options)
        combined=copy.deepcopy(p);combined['enemy_pools']=pooled_source()['enemy_pools']
        _,both=generate(combined,'generated',42,dict(options,enemy_choices=True))
        enemy_only=dict(placement_radius=0,wait_percent=0,route_exits=False,enemy_choices=True)
        _,enemies=generate(combined,'generated',42,enemy_only)
        self.assertEqual(both['enemy_selections'],enemies['enemy_selections'])
        _,supplies=generate(combined,'generated',42,options)
        self.assertEqual(both['supply_selections'],supplies['supply_selections'])
        for count in (0,3):
            p['supply_pools'][0].update(min_count=count,max_count=count)
            result,report=generate(p,'generated',42,options)
            self.assertEqual(sum(c['kind']=='bomb' for c in result['map_programs'][0]['commands'][1:]),count)

    def test_supply_pool_rejection_and_disabled_option(self):
        for low,high in [(-1,2),(2,1),(0,4),(True,2),(0,False)]:
            p=self.supply_source();p['supply_pools'][0].update(min_count=low,max_count=high)
            with self.subTest(low=low,high=high),self.assertRaises(ProjectError):validate(p)
        for actor in ('missing','enemy'):
            p=self.supply_source();p['supply_pools'][0]['targets'][0]['actor']=actor
            with self.subTest(actor=actor),self.assertRaises(ProjectError):validate(p)
        p=self.supply_source();p['supply_pools'].append(dict(p['supply_pools'][0],id='duplicate-targets'))
        with self.assertRaisesRegex(ProjectError,'assigned more than once'):validate(p)
        p=self.supply_source();p['supply_pools'][0]['targets']=[]
        with self.assertRaisesRegex(ProjectError,'no supply slots'):validate(p)
        options=dict(placement_radius=1,wait_percent=0,route_exits=False)
        p=self.supply_source();result,report=generate(p,'generated',42,options)
        self.assertNotIn('supply_selections',report)
        self.assertTrue(all(c['kind']=='bomb' for c in result['map_programs'][0]['commands'][1:]))
        with self.assertRaisesRegex(ProjectError,'define supply_pools'):
            generate(source(),'generated',42,dict(options,supply_choices=True))

    def test_supply_references_rename_atomically_and_reject_stale_drafts(self):
        from editor import Document
        from step_editor import CommandDraft
        doc=Document(self.supply_source());before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'map_programs','encounter')
        draft.update(1,dict(draft.commands[1],id='first-supply'))
        draft.metadata({'id':'renamed-encounter'});draft.apply()
        targets=doc.project['supply_pools'][0]['targets']
        self.assertEqual(targets[0],dict(encounter='renamed-encounter',actor='first-supply'))
        self.assertTrue(all(t['encounter']=='renamed-encounter' for t in targets))
        doc.undo();self.assertEqual(doc.project,before)
        draft=CommandDraft(doc,'map_programs','encounter');draft.remove(1)
        with self.assertRaisesRegex(ProjectError,'unknown target supply'):draft.apply()
        self.assertEqual(doc.project,before)
        draft=CommandDraft(doc,'map_programs','encounter');draft.update(1,dict(draft.commands[1],id='renamed'))
        pools=copy.deepcopy(doc.project['supply_pools']);pools[0]['max_count']=3
        doc.replace_programs(pools,'supply_pools');changed=copy.deepcopy(doc.project)
        with self.assertRaisesRegex(ProjectError,'Supply pools changed'):draft.apply()
        self.assertEqual(doc.project,changed)

    def test_typed_supply_placement_is_independent_of_enabled_kind(self):
        p=source();p['required_mechanics'].append('ex-bomb-collector')
        p['map_programs'][0]['commands'].append(dict(id='supply',op='spawn-pickup',kind='bomb',x=0,y=-150,z=1600,delay=90))
        original=copy.deepcopy(p)
        options=dict(placement_radius=64,wait_percent=0,route_exits=False)
        result,report=generate(p,'generated',42,options)
        supply=result['map_programs'][0]['commands'][-1]
        self.assertEqual(p,original)
        self.assertEqual((supply['kind'],supply['z'],supply['delay']),('bomb',1600,90))
        self.assertTrue(-64<=supply['x']<=64 and -214<=supply['y']<=-86)
        self.assertTrue(any(c['target'][-1]=='supply' for c in report['changes']))
        p['map_programs'][0]['commands'][-1]['kind']='none'
        other,_=generate(p,'generated',42,options)
        self.assertEqual((other['map_programs'][0]['commands'][-1]['x'],other['map_programs'][0]['commands'][-1]['y']),
                         (supply['x'],supply['y']))

    def test_enemy_budget_fills_all_targets_without_exceeding_limit(self):
        p=pooled_source();pool=p['enemy_pools'][0]
        p['map_programs'][0]['commands'].append(dict(p['map_programs'][0]['commands'][0],id='enemy-two'))
        pool['targets'].append(dict(encounter='encounter',actor='enemy-two'))
        pool['max_cost']=4
        for variant in pool['variants']:variant['cost']=3 if variant['id']=='standard' else 1
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,enemy_choices=True)
        seen=set()
        for seed in range(64):
            result,report=generate(p,'generated',seed,options)
            selected=report['enemy_selections'];used=sum(v['cost'] for v in selected)
            self.assertEqual(len(selected),2);self.assertLessEqual(used,4)
            self.assertEqual(report['enemy_budgets'],[dict(pool='patrol-choices',maximum=4,used=used,targets=2)])
            self.assertEqual(result['generation']['version'],3)
            self.assertTrue(all('cost' not in c for c in result['map_programs'][0]['commands']))
            seen.update(v['variant'] for v in selected)
            reordered=copy.deepcopy(p);reordered['enemy_pools'][0]['targets'].reverse()
            reordered['enemy_pools'][0]['variants'].reverse()
            other,again=generate(reordered,'generated',seed,options)
            self.assertEqual(result['map_programs'],other['map_programs'])
            self.assertEqual(selected,again['enemy_selections'])
        self.assertEqual(seen,{'standard','light'})
        pool['max_cost']=2
        _,report=generate(p,'generated',42,options)
        self.assertEqual([s['variant'] for s in report['enemy_selections']],['light','light'])

    def test_invalid_or_impossible_enemy_budgets_rejected(self):
        for budget,costs in [(0,[1,2]),(1,[2,3]),(True,[1,2]),(512001,[1,2]),(10,[0,2]),(10,[1,1001]),(10,[True,2])]:
            p=pooled_source();pool=p['enemy_pools'][0];pool['max_cost']=budget
            for variant,cost in zip(pool['variants'],costs):variant['cost']=cost
            with self.subTest(budget=budget,costs=costs),self.assertRaises(ProjectError):validate(p)
        p=pooled_source();p['enemy_pools'][0]['variants'][0]['cost']=1
        with self.assertRaises(ProjectError):validate(p)

    def test_enemy_choices_use_complete_variants_and_stable_variant_ids(self):
        p=pooled_source();seen=set()
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,enemy_choices=True)
        for seed in range(32):
            generated,report=generate(p,'generated',seed,options)
            selected=report['enemy_selections'][0]['variant'];seen.add(selected)
            variant=next(v for v in p['enemy_pools'][0]['variants'] if v['id']==selected)
            actor=generated['map_programs'][0]['commands'][0]
            self.assertEqual({k:actor[k] for k in variant if k!='id'},{k:v for k,v in variant.items() if k!='id'})
            self.assertEqual((actor['id'],actor['x'],actor['y'],actor['delay']),('enemy',32767,-32768,0))
            self.assertEqual(generated['generation']['version'],2)
            reversed_source=copy.deepcopy(p);reversed_source['enemy_pools'][0]['variants'].reverse()
            reordered,again=generate(reversed_source,'generated',seed,options)
            self.assertEqual(reordered['map_programs'],generated['map_programs'])
            self.assertEqual(again['enemy_selections'],report['enemy_selections'])
        self.assertEqual(seen,{'standard','light'})

    def test_enemy_pool_references_rename_and_retarget_atomically(self):
        from editor import Document
        from step_editor import CommandDraft
        doc=Document(pooled_source());original=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'map_programs','encounter')
        draft.update(0,dict(draft.commands[0],id='renamed-enemy'))
        draft.metadata({'id':'renamed-encounter'});draft.apply()
        self.assertEqual(doc.project['enemy_pools'][0]['targets'],[dict(encounter='renamed-encounter',actor='renamed-enemy')])
        doc.undo();self.assertEqual(doc.project,original)
        draft=CommandDraft(doc,'programs','patrol');draft.metadata({'target':'PATH_OTHER'});draft.apply()
        self.assertTrue(all(v['path']=='PATH_OTHER' for v in doc.project['enemy_pools'][0]['variants']))
        doc.undo();self.assertEqual(doc.project,original)

    def test_invalid_enemy_pools_rejected_before_generation(self):
        for change in ('missing','duplicate','health','signal','boss'):
            p=pooled_source();pool=p['enemy_pools'][0]
            if change=='missing':pool['targets'][0]['actor']='missing'
            if change=='duplicate':pool['targets']*=2
            if change=='health':pool['variants'][0]['health']=128
            if change=='signal':p['programs'][0]['defeat_signal']=True
            if change=='boss':pool['op']='spawn-path-boss'
            with self.subTest(change=change),self.assertRaises(ProjectError):validate(p)
        with self.assertRaisesRegex(ProjectError,'define enemy_pools'):
            generate(source(),'generated',1,dict(OPTIONS,enemy_choices=True))
        with self.assertRaises(ProjectError):generate(pooled_source(),'generated',1,dict(OPTIONS,enemy_choices=1))

    def test_editor_draft_requires_review_and_preserves_open_document(self):
        from editor import Document
        from variation_editor import VariationDraft
        doc=Document(source());before=copy.deepcopy(doc.project);draft=VariationDraft(doc)
        with tempfile.TemporaryDirectory() as directory:
            output=Path(directory)/'generated'
            with self.assertRaisesRegex(ProjectError,'review'):draft.save(output,'generated',42,OPTIONS)
            self.assertFalse(output.exists())
            report=draft.review('generated',42,OPTIONS)
            with self.assertRaisesRegex(ProjectError,'review'):draft.save(output,'generated',43,OPTIONS)
            draft.save(output,'generated',42,OPTIONS)
            self.assertEqual(load(output/'project.json'),draft.result)
            self.assertEqual(json.loads((output/'report.json').read_text()),report)
            with self.assertRaisesRegex(ProjectError,'never overwritten'):draft.save(output,'generated',42,OPTIONS)
        self.assertEqual(doc.project,before);self.assertFalse(doc.dirty)

    def test_editor_rejects_stale_source_and_generated_source(self):
        from editor import Document
        from variation_editor import VariationDraft
        doc=Document(source());draft=VariationDraft(doc);draft.review('generated',42,OPTIONS)
        doc.change_encounter('encounter','enemy',{'x':0})
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ProjectError,'source changed'):
                draft.save(Path(directory)/'generated','generated',42,OPTIONS)
        with self.assertRaisesRegex(ProjectError,'source changed'):draft.review('generated',42,OPTIONS)
        with self.assertRaisesRegex(ProjectError,'original authoring'):VariationDraft(Document(draft.result))

    def test_version_one_choice_vector(self):
        self.assertEqual([draw(42,['map_programs','encounter','enemy',axis],-64,64)
                          for axis in ('x','y')],[11,6])

    def test_determinism_provenance_and_untouched_source(self):
        original=source();before=copy.deepcopy(original)
        a,report=generate(original,'generated',42,OPTIONS)
        b,again=generate(original,'generated',42,OPTIONS)
        self.assertEqual((a,report),(b,again));self.assertEqual(original,before)
        self.assertEqual(a['generation']['seed'],42)
        self.assertEqual(a['missions'][0]['records'],original['missions'][0]['records'])
        self.assertEqual(a['players'],original['players'])
        self.assertTrue(report['changes'])
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'project.json';path.write_text(json.dumps(a))
            self.assertEqual(load(path),a)
            from editor import Document
            document=Document(a)
            document.change_encounter('encounter','enemy',{'x':0})
            self.assertEqual(document.project['generation'],a['generation'])
            document.undo();self.assertEqual(document.project,a)
            document.save(path);self.assertEqual(load(path),a)

    def test_options_are_independent_and_stable_ids_ignore_list_order(self):
        original=source();a,_=generate(original,'generated',42,OPTIONS)
        b,_=generate(original,'generated',42,dict(OPTIONS,wait_percent=0,route_exits=False))
        self.assertEqual(a['map_programs'],b['map_programs'])
        reordered=copy.deepcopy(original);reordered['missions'].reverse()
        c,_=generate(reordered,'generated',42,OPTIONS)
        self.assertEqual({m['id']:m['exits'] for m in a['missions']},{m['id']:m['exits'] for m in c['missions']})

    def test_many_seeds_keep_bounds_positive_waits_and_graph(self):
        original=source();outcomes=set()
        for seed in range(32):
            p,_=generate(original,'generated',seed,OPTIONS);validate(p)
            actor=p['map_programs'][0]['commands'][0]
            self.assertTrue(32703<=actor['x']<=32767)
            self.assertTrue(-32768<=actor['y']<=-32704)
            waits=p['programs'][0]['commands']
            self.assertEqual(waits[0]['ticks'],1)
            self.assertTrue(192<=waits[1]['ticks']<=255)
            self.assertEqual(p['missions'][0]['exits']['clear'],None)
            outcomes.add(p['missions'][0]['exits']['native-11'])
            self.assertEqual(set(p['missions'][0]['exits'].values()),{None,'left','right'})
        self.assertEqual(outcomes,{'left','right'})

    def test_bad_options_identity_and_stacked_generation_rejected(self):
        for options in [dict(OPTIONS,placement_radius=True),dict(OPTIONS,wait_percent=51),
                        dict(OPTIONS,route_exits=1),dict(placement_radius=0,wait_percent=0,route_exits=False)]:
            with self.assertRaises(ProjectError):generate(source(),'generated',1,options)
        for seed in (-1,2**32,True):
            with self.assertRaises(ProjectError):generate(source(),'generated',seed,OPTIONS)
        with self.assertRaises(ProjectError):generate(source(),'fixture',1,OPTIONS)
        p,_=generate(source(),'generated',1,OPTIONS)
        with self.assertRaises(ProjectError):generate(p,'another',1,OPTIONS)
        for field,value in [('version',2),('source_sha256','no'),('seed',-1)]:
            bad=copy.deepcopy(p);bad['generation'][field]=value
            with self.assertRaises(ProjectError):validate(bad)

if __name__=='__main__':unittest.main()
