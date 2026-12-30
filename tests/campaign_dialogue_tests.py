"""Native text bounds, identity metadata and authored trigger tests."""
from pathlib import Path
import copy
import sys
import unittest
import zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
import dialogue
import mission
from project import ProjectError, validate, compile_patches
from compile import encode
from campaign_project_tests import fixture

IMAGE=bytearray(0x8000)
IMAGE[0x100:0x10c]=bytes([1,2,14])+b'ORIGINAL'+bytes([0])
IMAGE[0x200:0x202]=(0x8100).to_bytes(2,'little')
SYMBOLS={'LEVEL1_1':[0x8000],'MESSAGES':[0x8200],'NEXT':[0x8202]}
def line():
    return {'id':'check','table':'MESSAGES','index':1,'text':'READY?'}
def project():
    p=fixture();p['base'].update(experience='ex',size=len(IMAGE),crc32=zlib.crc32(IMAGE))
    p['missions'][0]['records']=[];p['required_mechanics'].append('native-dialogue')
    p['dialogue']=[line()]
    return p

class DialogueTests(unittest.TestCase):
    def test_preserves_header_bounds_and_terminates_shorter_text(self):
        patches,span,metadata=dialogue.patches(line(),IMAGE,SYMBOLS)
        self.assertEqual(span,(0x102,0x10c))
        self.assertEqual(metadata,{'id':'check','offset':0x102})
        edited=bytearray(IMAGE)
        patch=patches[0];replacement=bytes.fromhex(patch['replacement'])
        edited[patch['offset']:patch['offset']+len(replacement)]=replacement
        self.assertEqual(edited[0x100:0x103],IMAGE[0x100:0x103])
        self.assertEqual(edited[0x103:0x10c],b'READY?\0\0\0')
        self.assertEqual(edited[:0x103],IMAGE[:0x103])
        self.assertEqual(edited[0x10c:],IMAGE[0x10c:])

    def test_inspector_returns_editable_source_and_capacity(self):
        line,slot=dialogue.inspect_slot(IMAGE,SYMBOLS,'MESSAGES',1)
        self.assertEqual(line['text'],'ORIGINAL')
        self.assertEqual(slot,{'offset':258,'capacity':8,'speaker':1,'sound':2,'colour':14})
        self.assertEqual(dialogue.patches(line,IMAGE,SYMBOLS)[0],[])

    def test_rejects_overflow_control_bytes_and_invalid_binding(self):
        for text in ['TOO MUCH TEXT','BAD\nTEXT','']:
            l=line();l['text']=text
            with self.assertRaises(ProjectError):dialogue.patches(l,IMAGE,SYMBOLS)
        l=line();l['index']=2
        with self.assertRaisesRegex(ProjectError,'bounded table'):dialogue.binding(l,IMAGE,SYMBOLS)
        image=bytearray(IMAGE);image[0x103]=1
        with self.assertRaisesRegex(ProjectError,'control bytes'):dialogue.binding(line(),image,SYMBOLS)
        image=bytearray(IMAGE);image[0x10b]=65
        with self.assertRaisesRegex(ProjectError,'slot allows|control bytes|bounded radio'):dialogue.binding(dict(line(),text='1234567890'),image,SYMBOLS)

    def test_version2_metadata_and_version1_compatibility(self):
        p=project();data=encode(p,IMAGE,123,SYMBOLS)
        self.assertEqual(data[:8],b'SFECPK02')
        self.assertEqual(data[-13:-4],(5).to_bytes(4,'little')+b'check')
        del p['dialogue'];self.assertEqual(encode(p,IMAGE,123,SYMBOLS)[:8],b'SFECPK01')

    def test_project_rejects_duplicate_ids_and_missing_dependencies(self):
        p=project();p['dialogue'].append(line())
        with self.assertRaisesRegex(ProjectError,'duplicate dialogue'):validate(p)
        p=project();p['required_mechanics'].remove('native-dialogue')
        with self.assertRaisesRegex(ProjectError,'requires native-dialogue'):validate(p)
        with self.assertRaisesRegex(ProjectError,'existing asset companion'):compile_patches(project())

    def test_say_resolves_table_and_channel(self):
        from campaign_mission_tests import IMAGE as MAP_IMAGE,SYMBOLS as MAP_SYMBOLS,PROJECT,example
        image=bytearray(MAP_IMAGE);image[0x1000:0x100c]=IMAGE[0x100:0x10c]
        image[0x1100:0x1102]=(0x9000).to_bytes(2,'little')
        symbols=dict(MAP_SYMBOLS,MESSAGES=[0x9100],MESSAGES2=[0x9100],BOUND=[0x9102])
        for table,channel,opcode in [('MESSAGES',1,130),('MESSAGES2',1,142),('MESSAGES',2,144),('MESSAGES2',2,146)]:
            p=example();p['commands']=[{'id':'radio','op':'say','dialogue':'check','channel':channel}]
            pr=copy.deepcopy(PROJECT);pr['dialogue']=[dict(line(),table=table)]
            _,code=mission.assemble(p,pr,image,symbols)
            self.assertEqual(code[:2],bytes([opcode,1]))
        pr['dialogue']=[]
        with self.assertRaisesRegex(ProjectError,'unknown dialogue'):mission.assemble(p,pr,image,symbols)

if __name__=='__main__':unittest.main()
