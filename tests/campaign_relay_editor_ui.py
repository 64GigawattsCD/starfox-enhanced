"""Opt-in hidden relay creation workflow; no user asset files required."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import tkinter as tk
import unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from campaign_project_tests import fixture
from editor import Editor,Document
from project import ProjectError


class RelayEditorTests(unittest.TestCase):
    def setUp(self):
        self.root=tk.Tk();self.root.withdraw()
        self.addCleanup(lambda:(self.root.update_idletasks(),self.root.destroy()))
        self.editor=Editor(self.root);self.editor.safe=lambda fn:fn()
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.parent=Path(self.temp.name)

    def dialogs(self,budget=0,briefings=False):
        values=[('tkinter.filedialog.askopenfilename','owned-assets.BIN'),
                ('tkinter.simpledialog.askstring','new-relay'),
                ('tkinter.simpledialog.askinteger',0),
                ('tkinter.messagebox.askyesnocancel',briefings),
                ('tkinter.filedialog.askdirectory',str(self.parent))]
        for name,value in values:
            patcher=patch(name,side_effect=[0,budget,0,budget]) if name=='tkinter.simpledialog.askinteger' else patch(name,return_value=value)
            patcher.start();self.addCleanup(patcher.stop)

    def test_create_saves_artifacts_and_opens_project(self):
        self.dialogs();project=fixture();project['id']='new-relay';project['players']=[2]
        source=copy.deepcopy(project);source['id']='relay-source'
        self.editor.resume.set(True)
        with patch('relay_example.build',return_value=(source,project,b'example pack',{'seed':0})) as builder:
            menu=self.root.nametowidget(self.root['menu'])
            recipes=self.root.nametowidget(menu.entrycget(1,'menu'))
            recipes.invoke(0)
            builder.assert_called_once_with(Path('owned-assets.BIN'),'new-relay',0)
        output=self.parent/'new-relay'
        self.assertEqual(self.editor.path,output/'project.json')
        self.assertEqual(json.loads((output/'source.json').read_text()),source)
        self.assertEqual(json.loads((output/'project.json').read_text()),project)
        self.assertEqual((output/'campaign.sfcp').read_bytes(),b'example pack')
        self.assertEqual(json.loads((output/'report.json').read_text()),{'seed':0})
        self.assertEqual(self.editor.player_count.get(),'2')
        self.assertFalse(self.editor.resume.get());self.assertFalse(self.editor.doc.dirty)
        self.assertEqual(self.root.state(),'withdrawn')

    def test_budget_is_forwarded_and_cancel_or_invalid_preserves_document(self):
        self.dialogs(9);project=fixture();project['id']='new-relay';project['players']=[2]
        source=copy.deepcopy(project);source['id']='relay-source'
        with patch('relay_example.build',return_value=(source,project,b'example pack',{})) as builder:
            self.editor.create_relay()
            builder.assert_called_once_with(Path('owned-assets.BIN'),'new-relay',0,route_budget=9)
        original=self.editor.doc
        for budget in (None,8):
            with patch('tkinter.simpledialog.askinteger',side_effect=[0,budget]),patch('relay_example.build') as builder:
                if budget is None:self.assertIsNone(self.editor.create_relay())
                else:
                    with self.assertRaisesRegex(ProjectError,'choose 9'):self.editor.create_relay()
                builder.assert_not_called()
            self.assertIs(self.editor.doc,original)

    def test_briefings_option_and_cancel(self):
        self.dialogs(9,True);project=fixture();project['id']='new-relay';project['players']=[2]
        source=copy.deepcopy(project);source['id']='relay-source'
        with patch('relay_example.build',return_value=(source,project,b'pack',{})) as builder:
            self.editor.create_relay()
            builder.assert_called_once_with(Path('owned-assets.BIN'),'new-relay',0,route_budget=9,briefings=True)
        original=self.editor.doc
        with patch('tkinter.messagebox.askyesnocancel',return_value=None),patch('relay_example.build') as builder:
            self.assertIsNone(self.editor.create_relay());builder.assert_not_called()
        self.assertIs(self.editor.doc,original)

    def test_existing_folder_and_build_error_preserve_current_document(self):
        self.dialogs();self.editor.doc=Document(fixture());original=self.editor.doc
        with patch.object(self.editor,'discard_ok',return_value=True),patch('relay_example.build',side_effect=ValueError('bad asset')):
            with self.assertRaisesRegex(ValueError,'bad asset'):self.editor.create_relay()
        self.assertIs(self.editor.doc,original);self.assertFalse((self.parent/'new-relay').exists())
        (self.parent/'new-relay').mkdir();marker=self.parent/'new-relay/keep.txt';marker.write_text('keep')
        with patch.object(self.editor,'discard_ok',return_value=True),patch('relay_example.build') as builder:
            with self.assertRaisesRegex(ProjectError,'already exists'):self.editor.create_relay()
            builder.assert_not_called()
        self.assertEqual(marker.read_text(),'keep');self.assertIs(self.editor.doc,original)

    def test_cancel_preserves_unsaved_document(self):
        self.editor.doc=Document(fixture());original=self.editor.doc
        with patch.object(self.editor,'discard_ok',return_value=False),patch('tkinter.filedialog.askopenfilename') as picker:
            self.assertIsNone(self.editor.create_relay());picker.assert_not_called()
        self.assertIs(self.editor.doc,original)


if __name__=='__main__':unittest.main()
