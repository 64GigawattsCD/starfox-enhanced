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
