"""Hidden Tk flight-gate authoring workflow checks."""
import copy
from pathlib import Path
import sys
import tkinter as tk
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
from campaign_project_tests import fixture
from campaign_flight_gates_tests import fixture as gate_fixture
from editor import Document
from route_editor import RouteEditor
from project import ProjectError

class GateEditorUI(unittest.TestCase):
    def setUp(self):
        original=tk.Toplevel
        class Hidden(original):
            def __init__(self,*a,**kw):super().__init__(*a,**kw);self.withdraw()
        patcher=patch.object(tk,'Toplevel',Hidden);patcher.start();self.addCleanup(patcher.stop)
        self.root=tk.Tk();self.root.withdraw();self.addCleanup(self.root.destroy)
        plan,marker,image=gate_fixture();p=fixture();p['base'].update(size=len(image),crc32=zlib.crc32(image))
        p['missions'][0]['records']=marker['records'];p['missions'][0]['records'][0]['fields']=[]
        self.doc=Document(p)
        self.host=SimpleNamespace(tk=tk,doc=self.doc,window=self.root,safe=lambda fn:fn(),populate=lambda:None)
        self.route=RouteEditor(self.host)

    def test_add_pending_errors_apply_reopen_remove_undo(self):
        original=copy.deepcopy(self.doc.project);g=self.route.edit_flight_gates()
        self.assertTrue(str(g.window.state())=='withdrawn')
        g.values['x'].set('20')
        with self.assertRaises(ProjectError):g.store()
        self.assertNotIn('flight_gates',self.route.draft.mission('stage'))
        g.add();g.add();self.assertEqual([v['distance'] for v in g.gates],[500,1000])
        before=copy.deepcopy(g.gates);g.values['distance'].set('500')
        with self.assertRaises(ProjectError):g.add()
        self.assertEqual(g.gates,before);g.values['distance'].set('1500')
        g.store();self.assertEqual(self.doc.project,original)
        self.route.apply();authored=copy.deepcopy(self.doc.project)
        reopened=RouteEditor(self.host);g=reopened.edit_flight_gates()
        self.assertEqual(g.gates,authored['missions'][0]['flight_gates']['gates'])
        g.remove_all();reopened.apply();self.assertNotIn('flight_gates',self.doc.project['missions'][0])
        self.doc.undo();self.assertEqual(self.doc.project,authored)
        self.doc.undo();self.assertEqual(self.doc.project,original)

    def test_completion_exit_roundtrip_and_removed_exit_rejected(self):
        self.route.draft.mission('stage')['exits']['native-11']=None
        self.route.refresh('stage')
        g=self.route.edit_flight_gates();g.add();g.completion_exit.set('native-11');g.store()
        self.route.apply();authored=copy.deepcopy(self.doc.project)
        reopened=RouteEditor(self.host);g=reopened.edit_flight_gates()
        self.assertEqual(g.completion_exit.get(),'native-11');g.close()
        reopened.draft.mission('stage')['exits'].pop('native-11')
        with self.assertRaises(ProjectError):reopened.draft.apply()
        self.assertEqual(self.doc.project,authored)

    def test_update_delete_cancel_and_invalid_origin(self):
        g=self.route.edit_flight_gates();g.add();g.add()
        g.table.selection_set('0');g.select();g.values['half_width'].set('64');g.update()
        self.assertEqual(g.gates[0]['half_width'],64)
        g.table.selection_set('1');g.select();g.delete();self.assertEqual(len(g.gates),1)
        g.record.set('missing')
        with self.assertRaises(ProjectError):g.store()
        self.assertNotIn('flight_gates',self.route.draft.mission('stage'))
        g.close();self.assertNotIn('flight_gates',self.route.draft.mission('stage'))

    def test_authored_wait_picker_and_reference_edit_protection(self):
        p=fixture();image=bytearray(256);image[128]=2
        p['base'].update(size=len(image),crc32=zlib.crc32(image))
        p['missions'][0]['records']=[dict(id='record-000080',offset=128,source='02',fields=[])]
        p['required_mechanics'].append('native-map-program')
        p['map_programs']=[dict(format_version=1,id='approach',mission='stage',target='MAP_TEST',resume_record='record-000080',
            commands=[dict(id='arches-begin',op='wait-distance',distance=1000)])]
        self.doc=Document(p);self.host.doc=self.doc;route=RouteEditor(self.host)
        g=route.edit_flight_gates();self.assertEqual(g.mode.get(),'Encounter wait')
        self.assertEqual(g.command.get(),'arches-begin');g.add();g.store();route.apply()
        authored=copy.deepcopy(self.doc.project)
        self.assertEqual(authored['missions'][0]['flight_gates']['origin_program'],'approach')
        with self.assertRaises(ProjectError):self.doc.replace_programs([],'map_programs')
        self.assertEqual(self.doc.project,authored)

if __name__=='__main__':unittest.main()
