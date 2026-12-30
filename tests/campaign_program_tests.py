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
    def test_component_samples_and_independent_death_bytes(self):
        for slot,current,marker in [(0,0x1102,0x1a29),(1,0x1100,0x1a2a)]:
            p=authored();p.update(defeat_signal=True,boss_meter=100,boss_component=slot)
            symbols=dict(SYMBOLS,PATH_NEXT=[80],P_ALWAYS=[96],TRIGGER_ALWAYS=[0],AL_HP=[42],
                         AL_SBYTE1=[34],MAPVAR4=[0x1a29],P_SETB=[16],P_EXPORTB=[128],P_RETURN=[88],
                         P_IFZEROB=[152],MAPVAR3=[0x1100],MAPVAR2=[0x1102])
            _,code=program.assemble(p,IMAGE,symbols)
            self.assertEqual(code[11:],bytes([128,42])+current.to_bytes(2,'little')+
                bytes([16,228,34,128,34])+(current+1).to_bytes(2,'little')+
                bytes([152,42,43,0,88,16,1,34,128,34])+marker.to_bytes(2,'little')+bytes([88]))
            q=fixture();q['base'].update(size=len(IMAGE),crc32=zlib.crc32(IMAGE));q['missions'][0]['records']=[]
            q['programs']=[p];q['required_mechanics']+=['native-path-program','native-route']
            packed=encode(q,IMAGE,123,symbols)
            self.assertEqual(packed[:8],b'SFECPK06');self.assertEqual(int.from_bytes(packed[-8:-4],'little'),3)
        p=authored();p['boss_component']=0
        with self.assertRaisesRegex(ProjectError,'requires boss_meter'):program.validate(p)
        for bad in (-1,2,True):
            p=authored();p.update(defeat_signal=True,boss_meter=100,boss_component=bad)
            with self.assertRaises(ProjectError):program.validate(p)

    def test_meter_callback_exports_health_and_branches_to_death_cleanup(self):
        p=authored();p.update(defeat_signal=True,boss_meter=100)
        symbols=dict(SYMBOLS,PATH_NEXT=[80],P_ALWAYS=[96],TRIGGER_ALWAYS=[0],AL_HP=[42],
                     AL_SBYTE1=[34],MAPVAR4=[0x1a29],P_SETB=[16],P_EXPORTB=[128],P_RETURN=[88],
                     P_IFZEROB=[152],MAPVAR3=[0x1100],MAPVAR2=[0x1102])
        _,code=program.assemble(p,IMAGE,symbols)
        self.assertEqual(code[:4],bytes([96,27,0,0]))
        self.assertEqual(code[11:],bytes([128,42,0,17,16,167,34,128,34,1,17,152,42,50,0,16,100,34,128,34,2,17,88,
                                        128,42,2,17,16,1,34,128,34,41,26,88]))
        q=fixture();q['base'].update(size=len(IMAGE),crc32=zlib.crc32(IMAGE))
        q['missions'][0]['records']=[];q['programs']=[p]
        q['required_mechanics']+=['native-path-program','native-route']
        packed=encode(q,IMAGE,123,symbols)
        self.assertEqual(packed[:8],b'SFECPK05')
        self.assertEqual(int.from_bytes(packed[-8:-4],'little'),1)
        q['required_mechanics'].remove('native-route')
        with self.assertRaisesRegex(ProjectError,'requires native-route'):encode(q,IMAGE,123,symbols)
        del p['defeat_signal']
        with self.assertRaisesRegex(ProjectError,'requires defeat_signal'):program.validate(p)
        p['defeat_signal']=True;p['commands'][0]={'id':'entry','op':'set-health','value':101}
        with self.assertRaisesRegex(ProjectError,'exceeds boss meter'):program.validate(p)

    def test_weapon_must_dominate_every_firing_path(self):
        p=authored();p['commands'].insert(1,{'id':'shoot','op':'fire-forward'})
        with self.assertRaisesRegex(ProjectError,'initialize a weapon'):program.validate(p)
        p['commands'].insert(0,{'id':'arm','op':'weapon','name':'relslowelaser'})
        symbols=dict(SYMBOLS,PATH_NEXT=[64],P_WEAPON=[78],WEAPON_RELSLOWELASER=[20],P_FIRE=[72])
        _,code=program.assemble(p,IMAGE,symbols)
        self.assertEqual(code[:2],bytes([78,20]))
        p['commands'].insert(0,{'id':'skip-arm','op':'if-health-at-most','value':10,'target':'shoot'})
        with self.assertRaisesRegex(ProjectError,'initialize a weapon'):program.validate(p)

    def test_death_trigger_wraps_program_and_relocates_labels(self):
        p=authored();p['defeat_signal']=True
        symbols=dict(SYMBOLS,PATH_NEXT=[64],P_ALWAYS=[96],TRIGGER_WHENDEAD=[12],
                     AL_SBYTE1=[34],MAPVAR4=[0x1a29],P_SETB=[16],P_EXPORTB=[128],P_RETURN=[88])
        at,code=program.assemble(p,IMAGE,symbols)
        self.assertEqual(code,bytes([96,27,0,12,201,246,202,10,203,22,0,
                                     16,1,34,128,34,0x29,0x1a,88]))
        symbols['PATH_NEXT']=[32]
        with self.assertRaisesRegex(ProjectError,'requires 19 bytes'):program.assemble(p,IMAGE,symbols)
        p['defeat_signal']=False
        with self.assertRaisesRegex(ProjectError,'must be true'):program.validate(p)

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
        p['commands'][0]['value']=128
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
        self.assertEqual(packed[:8],b'SFECPK04')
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
