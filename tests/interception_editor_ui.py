"""Opt-in hidden Tk checks for scenario editing and pack output."""
import copy
import json
import os
from pathlib import Path
import sys
import tempfile
import tkinter as tk
import unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from interception_editor import Editor,launch_preview
from interception_project import example,encode
from project import ProjectError

class ScenarioUiTests(unittest.TestCase):
    def test_crew_atomic_apply_undo_and_reopen(self):
        e=self.editor;legacy=encode(e.doc.source,b'fixture',42);before=copy.deepcopy(e.doc.source)
        e.crew_fields['enabled'][0].set('enabled');e.crew_fields['p1_reserve'][0].set('FOX')
        self.assertTrue(e.pending)
        with self.assertRaises(ProjectError):e.apply_all()
        self.assertEqual(e.doc.source,before)
        e.crew_fields['p1_reserve'][0].set('PEPPY');e.apply_all()
        self.assertEqual(encode(e.doc.source,b'fixture',42)[:8],b'SFEINT04')
        e.undo();self.assertEqual(encode(e.doc.source,b'fixture',42),legacy)
        e.redo();e.path=self.folder/'crew.json';e.save();e.open_path(e.path)
        self.assertEqual(e.crew_fields['p1_reserve'][0].get(),'PEPPY')
        self.assertEqual(e.crew_fields['enabled'][0].get(),'enabled')
        e.crew_fields['enabled'][0].set('disabled');e.apply_all()
        self.assertEqual(encode(e.doc.source,b'fixture',42),legacy)
    def test_lock_on_apply_undo_compile_and_reopen(self):
        e=self.editor;legacy=encode(e.doc.source,b'fixture',42)
        e.settings['lock_on'][0].set('enabled');self.assertTrue(e.pending)
        e.apply_all();self.assertTrue(e.doc.source['lock_on'])
        self.assertEqual(encode(e.doc.source,b'fixture',42)[:10],b'SFEINT03'+bytes([0,0]))
        e.undo();self.assertEqual(encode(e.doc.source,b'fixture',42),legacy)
        e.redo();e.path=self.folder/'lock.json';e.save();e.open_path(e.path)
        self.assertEqual(e.settings['lock_on'][0].get(),'enabled')
        e.settings['lock_on'][0].set('disabled');e.apply_all()
        self.assertEqual(encode(e.doc.source,b'fixture',42),legacy)
    def setUp(self):
        original=tk.Toplevel
        class HiddenWindow(original):
            def __init__(self,*args,**kwargs):super().__init__(*args,**kwargs);self.withdraw()
        patcher=patch.object(tk,'Toplevel',HiddenWindow);patcher.start();self.addCleanup(patcher.stop)
        self.root=tk.Tk();self.root.withdraw();self.addCleanup(self.root.destroy)
        self.editor=Editor(self.root);self.root.update_idletasks();self.root.update()
        self.temp=tempfile.TemporaryDirectory(dir=os.environ.get('SFE_TEST_SCRATCH'));self.addCleanup(self.temp.cleanup);self.folder=Path(self.temp.name)
    def test_combined_forms_atomic_save_and_reopen(self):
        e=self.editor;e.settings['title'][0].set('Edited patrol');e.settings['p1_ship'][0].set('interceptor');e.settings['p2_ship'][0].set('sentinel');e.threat_fields['damage'][0].set('25')
        e.mission_fields['id'][0].set('escort');e.mission_fields['preset'][0].set('Pulse')
        self.assertTrue(e.pending)
        with self.assertRaises(ProjectError):e.save()
        e.apply_all();self.root.update();self.assertFalse(e.pending)
        self.assertEqual(e.doc.source['ship_classes'],['interceptor','sentinel'])
        self.assertEqual(e.doc.source['threats'][0]['damage'],25)
        self.assertEqual(e.doc.source['threats'][0]['mission'],'escort')
        e.path=self.folder/'scenario.json';e.save();saved=copy.deepcopy(e.doc.source)
        e.doc.edit(lambda s:s.update(home_health=50));e.open_path(e.path)
        self.assertEqual(e.doc.source,saved);self.assertFalse(e.doc.dirty)
        self.assertFalse((self.folder/'scenario.json.saving').exists())
    def test_invalid_forms_and_cancel_selection_preserve_edits(self):
        e=self.editor;before=copy.deepcopy(e.doc.source);e.threat_fields['speed'][0].set('0')
        with self.assertRaises(ProjectError):e.apply_all()
        self.assertEqual(e.doc.source,before)
        with patch('tkinter.messagebox.askokcancel',return_value=False):
            e.threat_list.selection_set('2');e.choose_threat();e.new()
        self.assertEqual(e.threat_list.selection(),('1',));self.assertEqual(e.threat_fields['speed'][0].get(),'0')
        self.assertTrue(e.pending)
    def test_compile_matches_cli_and_preserves_source(self):
        e=self.editor;before=copy.deepcopy(e.doc.source);output=self.folder/'scenario.sfei'
        with patch('tkinter.filedialog.askopenfilename',return_value='owned.BIN'),patch('tkinter.filedialog.asksaveasfilename',return_value=str(output)),patch('native.read_bundle',return_value=(b'fixture',None,42)):
            e.compile()
            with self.assertRaises(ProjectError):e.compile()
        self.assertEqual(output.read_bytes(),encode(before,b'fixture',42));self.assertEqual(e.doc.source,before)
    def test_invalid_open_and_referenced_delete_are_atomic(self):
        e=self.editor;before=copy.deepcopy(e.doc.source)
        with self.assertRaises(ProjectError):e.remove_mission()
        path=self.folder/'invalid.json';path.write_text('{}')
        with self.assertRaises(ProjectError):e.open_path(path)
        self.assertEqual(e.doc.source,before);self.assertIsNone(e.path)
        e.add_mission();e.remove_mission();self.assertEqual(e.doc.source,before)

    def test_preview_launch_isolated_and_no_overwrite(self):
        exe=self.folder/'game.exe';bundle=self.folder/'owned.BIN';pack=self.folder/'draft.sfei'
        for path in (exe,bundle,pack):path.write_bytes(b'fixture')
        with patch('interception_editor.subprocess.Popen') as start,patch.dict(os.environ,{'STARFOX_TEST_INTERCEPTION_VERIFY':'1','STARFOX_CAPTURE_PATH':'unrelated.bmp'}):
            process,outputs=launch_preview(exe,bundle,pack)
            command=start.call_args.args[0];env=start.call_args.kwargs['env']
            self.assertIn('--hidden',command);self.assertEqual(command[-2:],['--ticks','200'])
            self.assertNotIn('--verify-demo',command);self.assertNotIn('--checkpoint',command)
            self.assertNotIn('STARFOX_TEST_INTERCEPTION_VERIFY',env);self.assertNotIn('STARFOX_CAPTURE_PATH',env)
            self.assertEqual(env['SDL_AUDIO_DRIVER'],'dummy')
            with self.assertRaises(ProjectError):launch_preview(exe,bundle,pack)
            self.assertEqual(start.call_count,1)
        self.assertTrue(outputs['log'].is_file())
        other=self.folder/'interactive.sfei';other.write_bytes(b'fixture')
        with patch('interception_editor.subprocess.Popen') as start:
            launch_preview(exe,bundle,other,False,True)
            self.assertNotIn('--hidden',start.call_args.args[0]);self.assertNotIn('--ticks',start.call_args.args[0])
            self.assertIn('--auto-gpu',start.call_args.args[0])

    def test_preview_pending_cancel_and_active_guards(self):
        e=self.editor;e.settings['title'][0].set('Unapplied')
        with self.assertRaises(ProjectError):e.preview()

        e.refresh()
        with patch('tkinter.filedialog.askopenfilename',return_value=''),patch.object(e,'compile') as compile:
            e.preview();compile.assert_not_called()
        from unittest.mock import Mock
        e.preview_process=Mock();e.preview_process.poll.return_value=None
        with self.assertRaises(ProjectError):e.preview()

    def test_pressure_report_readonly_and_pending_guard(self):
        e=self.editor;before=copy.deepcopy(e.doc.source)
        dialog,result=e.report();self.assertEqual(dialog.state(),'withdrawn')
        self.assertEqual(result['scheduled_boss_cost'],8);self.assertEqual(e.doc.source,before)
        dialog.destroy();e.settings['home_health'][0].set('50')
        with self.assertRaises(ProjectError):e.report()

    def test_generate_variant_budget_and_source_isolation(self):
        e=self.editor;before=copy.deepcopy(e.doc.source)
        dialog,fields,patrol,shields,create=e.generate_variant();self.assertEqual(dialog.state(),'withdrawn')
        fields['max_cost'][0].set('2')
        with self.assertRaises(ProjectError):create()
        fields['max_cost'][0].set('8');patrol.set(True);shields.set(True)
        with patch('tkinter.filedialog.asksaveasfilename',return_value=''):self.assertIsNone(create())
        output=self.folder/'variant.json'
        with patch('tkinter.filedialog.asksaveasfilename',return_value=str(output)):result,report=create()
        self.assertEqual(e.doc.source,before);self.assertEqual(json.loads(output.read_text()),result)
        self.assertEqual(json.loads((self.folder/'variant.generation.json').read_text()),report)
        self.assertLessEqual(report['budget']['used'],8)
        from interception_variation import save_variant
        with self.assertRaises(ProjectError):save_variant(output,result,report)
        e.settings['title'][0].set('pending')
        with self.assertRaises(ProjectError):e.generate_variant()

    def test_typed_terrain_store_invalid_and_undo(self):
        e=self.editor;before=copy.deepcopy(e.doc.source)
        dialog,values,store=e.edit_encounter('terrain');self.assertEqual(dialog.state(),'withdrawn')
        values[0].set('513')
        with self.assertRaises(ProjectError):store()
        self.assertEqual(e.doc.source,before)
        values[0].set('16');store()
        self.assertEqual(e.doc.source['missions'][0]['terrain'][0],16)
        self.assertIsNone(self.root.grab_current());e.undo();self.assertEqual(e.doc.source,before)
    def test_typed_interior_store_and_cancel(self):
        from interior import training_room
        e=self.editor;before=copy.deepcopy(e.doc.source)
        dialog,values,table,upsert,remove,replace,store=e.edit_encounter('interior')
        self.assertEqual(dialog.state(),'withdrawn');replace(training_room());store()
        self.assertEqual(e.doc.source['missions'][0]['interior'],training_room());self.assertIsNone(self.root.grab_current())
        e.undo();self.assertEqual(e.doc.source,before)
        dialog,values,table,upsert,remove,replace,store=e.edit_encounter('interior');replace(training_room());dialog.destroy()
        self.assertEqual(e.doc.source,before)
    def test_typed_boss_patrol_and_weak_points(self):
        from arena_boss import pulse_sentry
        e=self.editor;before=copy.deepcopy(e.doc.source)
        dialog,values,shield,table,upsert,remove,replace,store=e.edit_encounter('boss')
        self.assertEqual(dialog.state(),'withdrawn');replace(pulse_sentry())
        moving,extent,period=dialog.patrol_controls;moving.set(True);extent.set('48');period.set('120')
        part_dialog,fields,parts,add,delete,store_parts=dialog.edit_weak_points()
        self.assertEqual(part_dialog.state(),'withdrawn');add();fields[0].set('12');fields[3].set('56');add();store_parts();store()
        program=e.doc.source['missions'][0]['boss_program']
        self.assertEqual(program['patrol'],dict(extent=48,period=120));self.assertEqual(len(program['weak_points']),2)
        self.assertIsNone(self.root.grab_current());e.undo();self.assertEqual(e.doc.source,before)

if __name__=='__main__':unittest.main()
