"""Authored path assembly, bounded placement and non-yielding cycle checks."""
import copy
from pathlib import Path
import sys
import unittest
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'campaign'))
import program
from project import ProjectError, compile_patches
from compile import encode
from campaign_project_tests import fixture

def authored():
    return {'format_version':1, 'id':'patrol', 'target':'PATH_TEST', 'commands':[
        {'id':'entry','op':'velocity','value':-10},
        {'id':'pause','op':'wait','ticks':10},
        {'id':'repeat','op':'jump','target':'pause'}]}

SYMBOLS={'LEVEL1_1':[0x8000],'PATHS':[0x8000], 'PATH_TEST':[16], 'PATH_NEXT':[32],
         'P_SETVEL':[201], 'P_WAIT':[202], 'P_GOTO':[203], 'P_END':[204]}
IMAGE=bytes(0x8000)

class ProgramTests(unittest.TestCase):
    def test_named_steps_resolve_to_native_path_offsets(self):
        at, code=program.assemble(authored(),IMAGE,SYMBOLS)
        self.assertEqual(at,16)
        self.assertEqual(code,bytes([201,246,202,10,203,18,0]))
        patches,span=program.patches(authored(),IMAGE,SYMBOLS)
        self.assertEqual(span,(16,23))
        self.assertEqual(patches,[{'offset':16,'expected':'000000000000','replacement':'c9f6ca0acb12'}])

    def test_health_phase_uses_native_hp_binding_and_label_offsets(self):
        p={'format_version':1,'id':'phase','target':'PATH_TEST','commands':[
            {'id':'check','op':'if-health-at-most','value':40,'target':'finish'},
            {'id':'pause','op':'wait','ticks':10},
            {'id':'repeat','op':'jump','target':'check'},
            {'id':'finish','op':'end'}]}
        symbols=dict(SYMBOLS,P_IFBETWEENB=[58],AL_HP=[42])
        at,code=program.assemble(p,IMAGE,symbols)
        self.assertEqual(code[:6],bytes([58,42,0,40,27,0]))
        p['commands'][0]['value']=0
        with self.assertRaisesRegex(ProjectError,'expected integer'):
            program.validate(p)

    def test_busy_loop_including_zero_wait_is_rejected(self):
        p=authored()
        p['commands'][1]['ticks']=0
        with self.assertRaisesRegex(ProjectError,'no positive wait'):
            program.validate(p)
        p={'format_version':1,'id':'bad','target':'PATH_TEST','commands':[
            {'id':'spin','op':'jump','target':'spin'}]}
        with self.assertRaisesRegex(ProjectError,'no positive wait'):
            program.validate(p)

    def test_missing_labels_unreachable_steps_and_fallthrough_rejected(self):
        p=authored();p['commands'][2]['target']='missing'
        with self.assertRaisesRegex(ProjectError,'unknown branch target'):
            program.validate(p)
        p=authored();p['commands'].append({'id':'never','op':'end'})
        with self.assertRaisesRegex(ProjectError,'unreachable'):
            program.validate(p)
        p=authored();p['commands'].pop()
        with self.assertRaisesRegex(ProjectError,'fallthrough'):
            program.validate(p)

    def test_slot_size_and_missing_native_opcodes_rejected(self):
        symbols=dict(SYMBOLS,PATH_NEXT=[20])
        with self.assertRaisesRegex(ProjectError,'slot allows 4'):
            program.assemble(authored(),IMAGE,symbols)
        symbols=dict(SYMBOLS);del symbols['P_WAIT']
        with self.assertRaisesRegex(ProjectError,'missing or ambiguous'):
            program.assemble(authored(),IMAGE,symbols)

    def test_project_compilation_requires_symbols_and_rejects_conflicting_edits(self):
        p=fixture()
        p['base'].update(size=len(IMAGE),crc32=zlib.crc32(IMAGE))
        p['missions'][0]['records']=[]
        p['required_mechanics'].append('native-path-program')
        p['programs']=[authored()]
        with self.assertRaisesRegex(ProjectError,'existing asset companion'):
            compile_patches(p)
        with self.assertRaisesRegex(ProjectError,'native symbols'):
            encode(p,IMAGE,123)
        packed=encode(p,IMAGE,123,SYMBOLS)
        self.assertEqual(packed[:8],b'SFECPK01')
        p['missions'][0]['records']=[{'id':'conflict','offset':16,'source':'00','fields':[
            {'id':'x','offset':0,'width':1,'signed':False,'scale':1,'value':5}]}]
        with self.assertRaisesRegex(ProjectError,'conflicts'):
            encode(p,IMAGE,123,SYMBOLS)
        p['missions'][0]['records']=[]
        second=copy.deepcopy(authored());second['id']='second'
        p['programs'].append(second)
        with self.assertRaisesRegex(ProjectError,'overlap'):
            encode(p,IMAGE,123,SYMBOLS)

if __name__=='__main__':
    unittest.main()
