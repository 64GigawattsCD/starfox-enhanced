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
    def test_phase_form_transactions_and_cancel(self):
        original_toplevel=tk.Toplevel
        class HiddenWindow(original_toplevel):
            def __init__(self,*args,**kwargs):
                super().__init__(*args,**kwargs)
                self.withdraw()
        root=tk.Tk();root.withdraw()
        self.addCleanup(root.destroy)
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


if __name__=='__main__':unittest.main()
