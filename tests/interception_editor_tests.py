import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from interception_project import example
from interception_editor import Document,preset_name
from project import ProjectError

class InterceptionEditorTests(unittest.TestCase):
    def test_atomic_rename_and_undo_redo(self):
        source=example();doc=Document(source);doc.encounter('guard','escort','Pulse')
        self.assertEqual([t['mission'] for t in doc.source['threats']],['escort','escort','shield'])
        self.assertEqual(preset_name(doc.source['missions'][0]),'Pulse');self.assertTrue(doc.dirty)
        changed=copy.deepcopy(doc.source);doc.undo();self.assertEqual(doc.source,source);self.assertFalse(doc.dirty)
        doc.redo();self.assertEqual(doc.source,changed);self.assertEqual(source,example())
    def test_invalid_edit_preserves_document_and_history(self):
        doc=Document(example());before=copy.deepcopy(doc.source)
        with self.assertRaises(ProjectError):doc.encounter('guard','shield','Patrol')
        with self.assertRaises(ProjectError):doc.edit(lambda s:s.update(missions=s['missions'][1:]))
        with self.assertRaises(ProjectError):doc.threat(1,dict(doc.source['threats'][0],speed=0))
        self.assertEqual(doc.source,before);self.assertFalse(doc.undo_stack)
    def test_layout_and_custom_program_preserved(self):
        source=example();source['missions'][0]['terrain']=[0]*81
        doc=Document(source);doc.encounter('guard','guard','Shield')
        self.assertEqual(doc.source['missions'][0]['terrain'],[0]*81)
        program=copy.deepcopy(doc.source['missions'][0]['boss_program']);doc.encounter('guard','guard2','Custom')
        self.assertEqual(doc.source['missions'][0]['boss_program'],program)
    def test_new_edit_clears_redo(self):
        doc=Document(example());doc.encounter('guard','guard','Pulse');doc.undo()
        doc.edit(lambda s:s.update(home_health=90));self.assertFalse(doc.redo_stack)

if __name__=='__main__':unittest.main()
