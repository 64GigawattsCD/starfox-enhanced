"""Hidden variation-editor route-budget review and stale-review protection."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import tkinter as tk
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
import campaign_variation_tests as fixtures
from editor import Editor,Document
from variation_editor import VariationEditor
from project import ProjectError


class RouteBudgetEditorTests(unittest.TestCase):
    def test_review_save_and_invalidation(self):
        root=tk.Tk();root.withdraw()
        self.addCleanup(root.destroy)
        editor=Editor(root);source=fixtures.VariationTests().boss_source(6)
        editor.doc=Document(source);before=copy.deepcopy(source)
        window=VariationEditor(editor)
        window.radius.set('0');window.wait.set('0');window.bosses.set(True);window.route_budget.set('3')
        window.review()
        self.assertEqual(window.draft.report['boss_route_costs']['budget'],3)
        rows=[window.changes.item(row)['values'] for row in window.changes.get_children()]
        self.assertTrue(any('3 cap' in str(row) for row in rows))
        with tempfile.TemporaryDirectory() as temp:
            target=Path(temp)/'reviewed'
            window.draft.save(target,*window.settings())
            saved=json.loads((target/'project.json').read_text())
            self.assertEqual(saved['generation']['options']['boss_route_budget'],3)
            window.route_budget.set('1')
            self.assertEqual(str(window.save_button['state']),'disabled')
            with self.assertRaisesRegex(ProjectError,'review the current'):window.draft.save(Path(temp)/'stale',*window.settings())
            window.review();self.assertLessEqual(window.draft.report['boss_route_costs']['maximum'],1)
            window.route_budget.set('not a number')
            with self.assertRaisesRegex(ValueError,'whole number'):window.settings()
            window.route_budget.set('3');window.bosses.set(False)
            with self.assertRaisesRegex(ProjectError,'enable boss choices'):window.review()
        self.assertEqual(editor.doc.project,before)
        self.assertEqual(window.window.state(),'withdrawn')


if __name__=='__main__':unittest.main()
