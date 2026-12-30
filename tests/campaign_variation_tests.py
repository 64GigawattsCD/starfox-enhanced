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

class VariationTests(unittest.TestCase):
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
