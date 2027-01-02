"""Opt-in hidden Tk workflow check: python tests/campaign_boss_editor_ui.py."""
import copy
from pathlib import Path
import sys
import tkinter as tk
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
from campaign_project_tests import fixture
from arena_boss import pulse_sentry
from editor import Document
from project import ProjectError
from route_editor import RouteEditor


class BossEditorUI(unittest.TestCase):
    def test_mission_brief_dirty_validation_store_reopen_and_undo(self):
        root=tk.Tk();root.withdraw();self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        doc=Document(fixture());host=SimpleNamespace(tk=tk,doc=doc,window=root,safe=lambda fn:fn(),populate=lambda:None)
        route=RouteEditor(host);before=copy.deepcopy(doc.project)
        route.brief.insert('1.0','x'*1001);self.assertTrue(route.dirty())
        with self.assertRaises(ProjectError):route.store()
        self.assertEqual(route.draft.missions,before['missions'])
        route.brief.delete('1.0','end');route.brief.insert('1.0','RELAY\nBreak the blockade together.')
        route.store();route.apply();authored=copy.deepcopy(doc.project)
        reopened=RouteEditor(host);self.assertEqual(reopened.brief.get('1.0','end-1c'),authored['missions'][0]['brief'])
        reopened.window.destroy();doc.undo();self.assertEqual(doc.project,before)
    def test_player_briefing_dirty_validation_revert_store_and_undo(self):
        root=tk.Tk();root.withdraw();self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        doc=Document(fixture());host=SimpleNamespace(tk=tk,doc=doc,window=root,safe=lambda fn:fn(),populate=lambda:None)
        route=RouteEditor(host);before=copy.deepcopy(doc.project)
        route.briefing.insert('1.0','x'*321);self.assertTrue(route.dirty())
        route.mid.set('renamed')
        with self.assertRaises(ProjectError):route.store()
        self.assertEqual(route.draft.missions,before['missions'])
        route.revert();self.assertFalse(route.dirty());self.assertEqual(route.briefing.get('1.0','end-1c'),'')
        route.briefing.insert('1.0','BLOCKADE\nDefeat the commander together.')
        route.store();route.apply();authored=copy.deepcopy(doc.project)
        reopened=RouteEditor(host)
        self.assertEqual(reopened.briefing.get('1.0','end-1c'),authored['missions'][0]['briefing'])
        reopened.briefing.delete('1.0','end');reopened.store();reopened.apply()
        self.assertNotIn('briefing',doc.project['missions'][0]);doc.undo();self.assertEqual(doc.project,authored)
        doc.undo();self.assertEqual(doc.project,before)

    def setUp(self):
        original=tk.Toplevel
        class HiddenWindow(original):
            def __init__(self,*args,**kwargs):
                super().__init__(*args,**kwargs);self.withdraw()
        patcher=patch.object(tk,'Toplevel',HiddenWindow);patcher.start();self.addCleanup(patcher.stop)

    def test_lock_on_checkbox_dirty_store_and_undo(self):
        from editor import Editor
        from route_editor import RouteDraft
        root=tk.Tk();root.withdraw();self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        editor=Editor(root);editor.safe=lambda fn:fn();editor.doc=Document(fixture())
        draft=RouteDraft(editor.doc);mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.apply()
        before=copy.deepcopy(editor.doc.project);route=RouteEditor(editor)
        self.assertEqual(str(route.lock_button['state']),'disabled')
        route.missions.selection_set(mid);route.select();route.lock_on.set(True)
        self.assertTrue(route.dirty());route.store();route.apply()
        self.assertTrue(editor.doc.project['missions'][1]['lock_on'])
        editor.doc.undo();self.assertEqual(editor.doc.project,before)

    def test_boss_pool_editor_and_seeded_review(self):
        import json
        from editor import Editor
        from route_editor import RouteDraft
        from variation_editor import VariationEditor
        from boss_pools import sentry_pool
        root=tk.Tk();root.withdraw();self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        editor=Editor(root);editor.safe=lambda fn:fn();editor.doc=Document(fixture())
        draft=RouteDraft(editor.doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.apply()
        editor.doc.replace_programs([sentry_pool([mid],3)],'boss_pools');editor.populate()
        editor.edit_programs('boss_pools')
        dialog=next(w for w in root.winfo_children() if isinstance(w,tk.Toplevel))
        self.assertEqual(dialog.state(),'withdrawn')
        def descendants(w):
            for child in w.winfo_children():yield child;yield from descendants(child)
        field=next(w for w in descendants(dialog) if isinstance(w,tk.Text))
        field.delete('1.0','end');field.insert('1.0',json.dumps([sentry_pool([mid],1)]))
        apply=next(w for w in descendants(dialog) if w.winfo_class()=='TButton' and w['text']=='Validate and apply')
        apply.invoke();self.assertEqual(editor.doc.project['boss_pools'][0]['max_cost'],1)
        editor.doc.undo();self.assertEqual(editor.doc.project['boss_pools'][0]['max_cost'],3)
        view=VariationEditor(editor)
        self.assertEqual(view.window.state(),'withdrawn')
        view.radius.set('0');view.wait.set('0');view.bosses.set(True);view.review()
        report=view.draft.report
        self.assertEqual(len(report['boss_selections']),1)
        rows=[view.changes.item(i,'values') for i in view.changes.get_children()]
        self.assertTrue(any(row[0]=='boss' for row in rows))
        self.assertTrue(any(row[0]=='boss cost' for row in rows))
        route=report['boss_route_costs']
        self.assertEqual(route['minimum'],report['boss_selections'][0]['cost'])
        self.assertTrue(any(row[0]=='route cost' and row[1]==str(route['minimum']) and row[2]==str(route['maximum']) for row in rows))
        self.assertEqual(str(view.save_button['state']),'normal')
        view.seed.set('1');self.assertEqual(str(view.save_button['state']),'disabled')

    def test_typed_weak_points_and_cancel(self):
        root=tk.Tk();root.withdraw();self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        doc=Document(fixture());before=copy.deepcopy(doc.project);host=SimpleNamespace(tk=tk,doc=doc,window=root,safe=lambda fn:fn(),populate=lambda:None)
        route=RouteEditor(host);route.add('arena-sentry');mid=route.loaded
        route.draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
        replace(pulse_sentry())
        part_dialog,fields,parts,add,delete,store_parts=dialog.edit_weak_points()
        self.assertEqual(part_dialog.state(),'withdrawn')
        add();self.assertEqual(parts.get_children(),('11',))
        with self.assertRaisesRegex(ProjectError,'duplicate'):add()
        fields[0].set('12');fields[3].set('56');add();store_parts();store();route.apply()
        saved=copy.deepcopy(doc.project)
        self.assertEqual([p['id'] for p in saved['missions'][1]['boss_program']['weak_points']],[11,12])
        route=RouteEditor(host);route.refresh(mid)
        dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
        part_dialog,fields,parts,add,delete,store_parts=dialog.edit_weak_points()
        parts.selection_set('11');delete()
        part_dialog.tk.call(part_dialog.protocol('WM_DELETE_WINDOW'))
        store();route.apply();self.assertEqual(doc.project,saved)
        doc.undo();self.assertEqual(doc.project,before)

    def test_phase_form_transactions_and_cancel(self):
        original_toplevel=tk.Toplevel
        class HiddenWindow(original_toplevel):
            def __init__(self,*args,**kwargs):
                super().__init__(*args,**kwargs)
                self.withdraw()
        root=tk.Tk();root.withdraw()
        self.addCleanup(lambda:(root.update_idletasks(),root.destroy()))
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        host=SimpleNamespace(tk=tk,doc=doc,window=root,safe=lambda fn:fn(),populate=lambda:None)
        with patch.object(tk,'Toplevel',HiddenWindow):
            route=RouteEditor(host)
            self.assertEqual(str(route.boss_button['state']),'disabled')
            route.add('arena-sentry');mid=route.loaded
            route.draft.update('stage','stage','LEVEL1_1',{'clear':mid})
            self.assertEqual(str(route.boss_button['state']),'normal')
            dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
            self.assertEqual(dialog.state(),'withdrawn')
            self.assertFalse(table.get_children())
            replace(pulse_sentry())
            self.assertEqual(table.get_children(),('1','2','3'))
            table.selection_set('2');table.event_generate('<<TreeviewSelect>>');root.update()
            self.assertEqual(values[1].get(),'240')
            values[0].set('1')
            with self.assertRaisesRegex(ProjectError,'duplicate'):upsert(True)
            self.assertEqual(table.get_children(),('1','2','3'))
            values[0].set('2');values[2].set('not a number')
            with self.assertRaisesRegex(ProjectError,'whole numbers'):upsert(True)
            values[2].set('13');shield.set(False);upsert(True)
            self.assertEqual(table.item('2','values')[2],'13')
            self.assertEqual(table.item('2','values')[-1],'False')
            self.assertEqual(doc.project,before)
            self.assertNotIn('boss_program',route.draft.mission(mid))
            store();route.apply()
            changed=copy.deepcopy(doc.project)
            self.assertEqual(changed['missions'][1]['boss_program'][1]['windup'],13)
            self.assertFalse(changed['missions'][1]['boss_program'][1]['recovery_only'])
            self.assertEqual(len(doc.undo_stack),1)
            doc.undo();self.assertEqual(doc.project,before);doc.redo()
            route=RouteEditor(host);route.refresh(mid)
            dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
            replace([])
            # Exercise the actual close protocol, which cancels the local phase draft.
            dialog.tk.call(dialog.protocol('WM_DELETE_WINDOW'))
            self.assertEqual(route.draft.mission(mid)['boss_program'],changed['missions'][1]['boss_program'])
            dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
            table.selection_set('2');remove();self.assertEqual(table.get_children(),('1','3'))
            replace([]);store();route.apply()
            self.assertNotIn('boss_program',doc.project['missions'][1])
            doc.undo();self.assertEqual(doc.project,changed)
            route=RouteEditor(host);route.refresh(mid)
            dialog,values,shield,table,upsert,remove,replace,store=route.edit_boss()
            moving,extent,period=dialog.patrol_controls
            moving.set(True);period.set('121')
            with self.assertRaisesRegex(ProjectError,'divisible'):store()
            self.assertEqual(doc.project,changed)
            period.set('120');extent.set('96');store();route.apply()
            self.assertEqual(doc.project['missions'][1]['boss_program']['patrol'],dict(extent=96,period=120))
            doc.undo();self.assertEqual(doc.project,changed)



if __name__=='__main__':unittest.main()
