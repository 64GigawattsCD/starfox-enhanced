"""Native encounter layout and continuation checks with authored fixture data."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
import mission
from project import ProjectError

IMAGE=bytearray(0x8000)
IMAGE[0x100:0x102]=(0x1234).to_bytes(2,'little')
IMAGE[0x400:0x403]=(0x028000).to_bytes(3,'little')
IMAGE[0x404:0x407]=(0x028100).to_bytes(3,'little')
SYMBOLS={'MAP_TEST':[0x8000],'SHAPES':[0x8100],'ISTRATS':[0x8400],
         'SHIP':[0x1234,0x123456],'ENEMY_ISTRAT':[0x028000],'PATH_ISTRAT':[0x028100],
         'PATH_PATROL':[20],'AL_HP':[42],'AL_AP':[43]}
PROJECT={'missions':[{'id':'stage','records':[{'id':'record-000080','offset':128,'source':'02','fields':[]}]}]}
def example():
    return {'format_version':1,'id':'encounter','mission':'stage','target':'MAP_TEST',
            'resume_record':'record-000080','commands':[
                {'id':'enemy','op':'spawn-path','shape':'SHIP','path':'PATH_PATROL',
                 'x':-100,'y':-200,'z':3000,'delay':1000,'health':20,'damage':8}]}

class MissionTests(unittest.TestCase):
    def test_typed_bomb_matches_native_binding_without_mutating_source(self):
        import copy
        p=example()
        p['commands']=[dict(id='supply',op='spawn-pickup',kind='bomb',x=10,y=-150,z=1600,delay=777)]
        before=copy.deepcopy(p)
        project=dict(PROJECT,required_mechanics=['ex-bomb-collector'])
        symbols=dict(SYMBOLS,ITEM_5=[0x1234],ITEM5_ISTRAT=[0x028000])
        typed=mission.assemble(p,project,IMAGE,symbols)
        raw=copy.deepcopy(p)
        raw['commands'][0].pop('kind')
        raw['commands'][0].update(op='spawn-native',shape='ITEM_5',strategy='ITEM5_ISTRAT')
        self.assertEqual(typed,mission.assemble(raw,project,IMAGE,symbols))
        project['required_mechanics']=['ex-player-pickups']
        self.assertEqual(typed,mission.assemble(p,project,IMAGE,symbols))
        self.assertEqual(p,before)

    def test_typed_upgrades_match_native_and_require_identity_adapter(self):
        import copy
        from supplies import BINDINGS
        for kind in ('laser','wireframe'):
            p=example();p['commands']=[dict(id='supply',op='spawn-pickup',kind=kind,x=10,y=-150,z=1600,delay=777)]
            before=copy.deepcopy(p);shape,strategy=BINDINGS[kind]
            symbols=dict(SYMBOLS,**{shape:[0x1234],strategy:[0x028000]})
            project=dict(PROJECT,required_mechanics=['ex-player-pickups'])
            typed=mission.assemble(p,project,IMAGE,symbols)
            raw=copy.deepcopy(p);raw['commands'][0].pop('kind')
            raw['commands'][0].update(op='spawn-native',shape=shape,strategy=strategy)
            self.assertEqual(typed,mission.assemble(raw,project,IMAGE,symbols));self.assertEqual(p,before)
            project['required_mechanics']=['ex-'+kind+'-collector']
            with self.assertRaisesRegex(ProjectError,'require ex-player-pickups'):
                mission.assemble(p,project,IMAGE,symbols)

    def test_disabled_supply_preserves_delay_and_continuation(self):
        p=example()
        for delay in (0,777):
            p['commands']=[dict(id='supply',op='spawn-pickup',kind='none',x=10,y=-150,z=1600,delay=delay)]
            _,code=mission.assemble(p,dict(PROJECT,required_mechanics=['ex-bomb-collector']),IMAGE,SYMBOLS)
            expected=(bytes([18])+delay.to_bytes(2,'little') if delay else b'')+bytes([46,128,0,0])
            self.assertEqual(code,expected)
            self.assertEqual(p['commands'][0]['id'],'supply')

    def test_typed_pickup_rejects_unknown_kind_and_missing_adapter(self):
        p=example()
        p['commands']=[dict(id='supply',op='spawn-pickup',kind='bomb',x=0,y=0,z=0,delay=0)]
        with self.assertRaisesRegex(ProjectError,'require ex-bomb-collector'):
            mission.assemble(p,PROJECT,IMAGE,SYMBOLS)
        for kind in ('health','invalid',None,False):
            p['commands'][0]['kind']=kind
            with self.subTest(kind=kind),self.assertRaisesRegex(ProjectError,'unsupported pickup kind'):
                mission.validate(p)

    def test_spawn_initializes_path_health_and_damage_before_wait(self):
        start,code=mission.assemble(example(),PROJECT,IMAGE,SYMBOLS)
        self.assertEqual(start,0)
        self.assertEqual(code[0:3],bytes([134,0,0]))
        self.assertEqual(int.from_bytes(code[3:5],'little',signed=True),-100)
        self.assertEqual(code[9:14],bytes.fromhex('3412008102'))
        self.assertEqual(code[14:25],bytes([140,20,0,54,42,0,20,54,43,0,8]))
        self.assertEqual(code[25:28],bytes([18,232,3]))
        self.assertEqual(code[28:],bytes([46,128,0,0]))

    def test_unknown_bindings_and_shape_ids_rejected(self):
        p=example();p['commands'][0]['shape']='MISSING'
        with self.assertRaisesRegex(ProjectError,'missing or ambiguous'):
            mission.assemble(p,PROJECT,IMAGE,SYMBOLS)
        p=example();symbols=dict(SYMBOLS,SHIP=[0x5555])
        with self.assertRaisesRegex(ProjectError,'shape is not'):
            mission.assemble(p,PROJECT,IMAGE,symbols)

    def test_continuation_must_bound_prefix_and_program_must_fit(self):
        p=example();p['resume_record']='missing'
        with self.assertRaisesRegex(ProjectError,'unknown continuation'):
            mission.assemble(p,PROJECT,IMAGE,SYMBOLS)
        p=example();p['resume_record']='record-000010'
        project={'missions':[{'id':'stage','records':[{'id':'record-000010','offset':16}]}]}
        with self.assertRaisesRegex(ProjectError,'available prefix is 16'):
            mission.assemble(p,project,IMAGE,SYMBOLS)
        symbols=dict(SYMBOLS,MAP_TEST=[0x8100]);p=example()
        with self.assertRaisesRegex(ProjectError,'continuation must follow'):
            mission.assemble(p,PROJECT,IMAGE,symbols)

    def test_duplicate_actor_ids_and_invalid_delay_rejected(self):
        p=example();p['commands']*=2
        with self.assertRaisesRegex(ProjectError,'duplicate actor'):
            mission.validate(p)
        p=example();p['commands'][0]['delay']=-1
        with self.assertRaisesRegex(ProjectError,'expected integer'):
            mission.validate(p)

class BossObjectiveTests(unittest.TestCase):
    def boss(self):
        p=example()
        p['commands']=[{'id':'boss','op':'spawn-native','shape':'SHIP',
            'strategy':'BOSS7_ISTRAT','x':0,'y':0,'z':2000,'delay':1000},
            {'id':'defeat','op':'wait-native-boss','boss':'boss'}]
        return p

    def test_false_condition_yields_and_rechecks_true_skips_loop(self):
        symbols=dict(SYMBOLS,BOSS7_ISTRAT=[0x028000],CHKBOSSDEAD=[0x028200])
        start,code=mission.assemble(self.boss(),PROJECT,IMAGE,symbols)
        # 14-byte spawn + 3-byte distance wait. mapif success skips 10 bytes.
        self.assertEqual(code[17:27],bytes([44,0,130,2,27,0,46,17,0,0]))
        self.assertEqual(code[27:],bytes([46,128,0,0]))

    def test_objective_requires_prior_supported_boss_and_single_consumption(self):
        p=self.boss();p['commands'].reverse()
        with self.assertRaisesRegex(ProjectError,'must follow'):
            mission.validate(p)
        p=self.boss();p['commands'][0]['strategy']='ENEMY_ISTRAT'
        with self.assertRaisesRegex(ProjectError,'must follow'):
            mission.validate(p)
        p=self.boss();p['commands'].append({'id':'again','op':'wait-native-boss','boss':'boss'})
        with self.assertRaisesRegex(ProjectError,'only once'):
            mission.validate(p)

    def test_concurrent_boss_flags_cannot_be_attributed(self):
        p=self.boss();other=dict(p['commands'][0],id='another')
        p['commands'].insert(1,other)
        with self.assertRaisesRegex(ProjectError,'sequential'):
            mission.validate(p)

class BranchTests(unittest.TestCase):
    def fixture(self):
        p=example()
        p['commands'].append({'id':'rescue-route','op':'branch-byte','field':'falco-health',
                              'equals':0,'then_record':'record-000090'})
        project={'missions':[{'id':'stage','records':[
            {'id':'record-000080','offset':128}, {'id':'record-000090','offset':144}]}]}
        return p,project,dict(SYMBOLS,COCK=[0x1234])

    def test_exact_byte_branch_then_default_continuation(self):
        p,project,symbols=self.fixture()
        _,code=mission.assemble(p,project,IMAGE,symbols)
        self.assertEqual(code[-11:],bytes([128,0x34,0x12,0,0,144,0,46,128,0,0]))

    def test_branch_is_terminal_and_fields_are_explicit(self):
        p,project,symbols=self.fixture();p['commands'].append({'id':'later','op':'wait-distance','distance':1})
        with self.assertRaisesRegex(ProjectError,'final encounter command'):mission.validate(p)
        p,project,symbols=self.fixture();p['commands'][-1]['field']='arbitrary-memory'
        with self.assertRaisesRegex(ProjectError,'unsupported branch field'):mission.validate(p)
        p,project,symbols=self.fixture();p['commands'][-1]['equals']=256
        with self.assertRaisesRegex(ProjectError,'expected integer'):mission.validate(p)

    def test_branch_cannot_enter_authored_prefix_or_another_bank(self):
        for at in (64,0x8000):
            p,project,symbols=self.fixture();name=f'record-{at:06x}'
            project['missions'][0]['records'].append({'id':name,'offset':at})
            p['commands'][-1]['then_record']=name
            with self.assertRaisesRegex(ProjectError,'follow the authored prefix'):
                mission.assemble(p,project,IMAGE,symbols)

    def test_branch_can_reuse_a_unique_imported_continuation_from_another_mission(self):
        p,project,symbols=self.fixture()
        target=project['missions'][0]['records'].pop()
        project['missions'].append({'id':'other','records':[target]})
        _,code=mission.assemble(p,project,IMAGE,symbols)
        self.assertEqual(code[-6:-4],bytes([144,0]))
        project['missions'][0]['records'].append(target)
        with self.assertRaisesRegex(ProjectError,'ambiguous branch continuation'):
            mission.assemble(p,project,IMAGE,symbols)

    def test_branch_requires_imported_record_and_low_wram_binding(self):
        p,project,symbols=self.fixture();p['commands'][-1]['then_record']='missing'
        with self.assertRaisesRegex(ProjectError,'unknown branch continuation'):mission.assemble(p,project,IMAGE,symbols)
        p,project,symbols=self.fixture();symbols['COCK']=[0x808000]
        with self.assertRaisesRegex(ProjectError,'low WRAM'):mission.assemble(p,project,IMAGE,symbols)
        p,project,symbols=self.fixture();project['missions'][0]['records'][1]['id']='named-record'
        p['commands'][-1]['then_record']='named-record'
        with self.assertRaisesRegex(ProjectError,'imported native map'):mission.assemble(p,project,IMAGE,symbols)

class PathBossTests(unittest.TestCase):
    def fixture(self):
        import copy
        p=example();p['commands'][0]['op']='spawn-path-boss'
        p['commands'].append({'id':'defeat','op':'wait-path-boss','boss':'enemy'})
        project=copy.deepcopy(PROJECT)
        project['programs']=[{'target':'PATH_PATROL','defeat_signal':True}]
        return p,project,dict(SYMBOLS,MAPVAR4=[0x1a29])

    def test_signal_reset_and_wait_yield_until_native_death(self):
        p,project,symbols=self.fixture()
        _,code=mission.assemble(p,project,IMAGE,symbols)
        self.assertEqual(code[:5],bytes([92,0,0x29,0x1a,0]))
        at=33
        self.assertEqual(code[at:at+14],bytes([128,0x29,0x1a,0,1,at+14,0,18,1,0,46,at,0,0]))

    def test_boss_requires_signaled_path_and_matching_serial_objective(self):
        p,project,symbols=self.fixture();project['programs']=[]
        with self.assertRaisesRegex(ProjectError,'unique path program'):mission.assemble(p,project,IMAGE,symbols)
        p,_,_=self.fixture();p['commands'][-1]['op']='wait-native-boss'
        with self.assertRaisesRegex(ProjectError,'type must match'):mission.validate(p)
        p,_,_=self.fixture();p['commands'].insert(1,dict(p['commands'][0],id='other'))
        with self.assertRaisesRegex(ProjectError,'sequential'):mission.validate(p)
        p,_,_=self.fixture();p['commands'][0]['health']=128
        with self.assertRaisesRegex(ProjectError,'expected integer'):mission.validate(p)
        p,_,_=self.fixture();p['commands'].pop()
        with self.assertRaisesRegex(ProjectError,'before native continuation'):mission.validate(p)

class ComponentTests(unittest.TestCase):
    def fixture(self):
        import copy
        p=example();left=dict(p['commands'][0],op='spawn-boss-component',slot=0,delay=0,id='left')
        right=dict(left,slot=1,id='right',path='PATH_SECOND',x=100)
        p['commands']=[left,right,{'id':'defeat','op':'wait-boss-components','left':'left','right':'right'}]
        project=copy.deepcopy(PROJECT)
        project['programs']=[{'target':'PATH_PATROL','defeat_signal':True,'boss_meter':80,'boss_component':0},
                             {'target':'PATH_SECOND','defeat_signal':True,'boss_meter':120,'boss_component':1}]
        symbols=dict(SYMBOLS,PATH_SECOND=[40],MAPVAR1=[0x1a23],MAPVAR2=[0x1a25],MAPVAR3=[0x1a27],MAPVAR4=[0x1a29])
        return p,project,symbols

    def test_pair_initialization_and_both_death_waits(self):
        p,project,symbols=self.fixture();_,code=mission.assemble(p,project,IMAGE,symbols)
        self.assertEqual(len(code),106)
        self.assertEqual(code[:24],bytes([94,0,0,0x25,0x1a,0,94,0,0,0x27,0x1a,0,94,0,0,0x29,0x1a,0,94,0x2b,0xc0,0x23,0x1a,0]))
        self.assertEqual(code[74:102],bytes([128,0x29,0x1a,0,1,88,0,18,1,0,46,74,0,0,
                                           128,0x2a,0x1a,0,1,102,0,18,1,0,46,74,0,0]))

    def test_incomplete_delayed_or_mismatched_groups_are_rejected(self):
        import copy
        p,project,symbols=self.fixture()
        cases=[]
        bad=copy.deepcopy(p);bad['commands'][0]['delay']=1;cases.append(bad)
        bad=copy.deepcopy(p);bad['commands'][1]['slot']=0;cases.append(bad)
        bad=copy.deepcopy(p);bad['commands'].pop();cases.append(bad)
        bad=copy.deepcopy(p);bad['commands'][-1]['left']='right';cases.append(bad)
        bad=copy.deepcopy(p);bad['commands'].insert(1,{'id':'gap','op':'wait-distance','distance':1});cases.append(bad)
        for bad in cases:
            with self.assertRaises(ProjectError):mission.validate(bad)
        project['programs'][1]['boss_component']=0
        with self.assertRaisesRegex(ProjectError,'component path'):mission.assemble(p,project,IMAGE,symbols)

    def test_later_group_cannot_reuse_completed_objective_references(self):
        import copy
        p,_,_=self.fixture()
        second=copy.deepcopy(p['commands'])
        for command in second:command['id']='second-'+command['id']
        second[-1].update(left='second-left',right='second-right')
        p['commands']+=second
        mission.validate(p)
        p['commands'][-1]['left']='left'
        with self.assertRaisesRegex(ProjectError,'pending component slots'):mission.validate(p)

class FinishTests(unittest.TestCase):
    def fixture(self):
        p,project,symbols=BranchTests().fixture()
        p['commands'][-1]={'id':'route-choice','op':'finish-branch','field':'falco-health',
                          'equals':0,'then_exit':11,'else_exit':12}
        project['required_mechanics']=['native-route']
        project['missions'][0]['exits']={'clear':None,'native-11':None,'native-12':None}
        symbols['LEVELFINISHED']=[0x1000]
        return p,project,symbols

    def test_native_outcome_blocks_set_word_then_stop(self):
        p,project,symbols=self.fixture()
        _,code=mission.assemble(p,project,IMAGE,symbols)
        at=len(code)-21
        self.assertEqual(code[at:at+7],bytes([128,0x34,0x12,0,0,at+14,0]))
        self.assertEqual(code[-14:],bytes([94,12,0,0,0x10,0,2,94,11,0,0,0x10,0,2]))

    def test_finish_requires_explicit_route_and_both_outcomes(self):
        p,project,symbols=self.fixture();project['required_mechanics']=[]
        with self.assertRaisesRegex(ProjectError,'requires native-route'):
            mission.assemble(p,project,IMAGE,symbols)
        p,project,symbols=self.fixture();del project['missions'][0]['exits']['native-12']
        with self.assertRaisesRegex(ProjectError,'explicit mission exits'):
            mission.assemble(p,project,IMAGE,symbols)

    def test_reserved_equal_and_unresolved_boss_outcomes_rejected(self):
        for value in (0,1,7,8,9,10,17,12):
            p,_,_=self.fixture();p['commands'][-1]['then_exit']=value
            with self.assertRaises(ProjectError):mission.validate(p)
        p,_,_=self.fixture();p['commands'].insert(0,BossObjectiveTests().boss()['commands'][0])
        with self.assertRaisesRegex(ProjectError,'unresolved native boss'):
            mission.validate(p)

if __name__=='__main__':
    unittest.main()
