"""Editor transaction and save tests; no visible UI or game assets."""
import copy
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'campaign'))
from campaign_project_tests import fixture
from editor import Document
from project import ProjectError, load, compile_patches

class EditorTests(unittest.TestCase):
    def test_mixed_ground_edit_preserve_save_and_undo(self):
        from route_editor import RouteDraft
        from mechs import ground_pair
        doc=Document(fixture());draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        sites,entry=ground_pair();draft.set_ground(mid,sites,entry);draft.apply()
        authored=copy.deepcopy(doc.project);self.assertIn('dockable-ground',authored['required_mechanics'])
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'ground.json';doc.save(path);self.assertEqual(load(path),authored)
        doc.replace_routes('stage',[{k:m[k] for k in ('id','start_symbol','exits')} for m in authored['missions']])
        self.assertEqual(doc.project,authored)
        draft=RouteDraft(doc);bad=copy.deepcopy(entry);bad[0]=bad[1]
        with self.assertRaises(ProjectError):draft.set_ground(mid,sites,bad)
        self.assertEqual(draft.missions,authored['missions'])
        draft.set_mechs(mid,None);draft.apply();self.assertNotIn('ground_entry',doc.project['missions'][1]);doc.undo();self.assertEqual(doc.project,authored)

    def test_kestrel_preset_preserves_legacy_until_applied(self):
        from route_editor import RouteDraft
        from mechs import training_pair,cradle_pair
        doc=Document(fixture());draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.set_mechs(mid,training_pair());draft.apply()
        legacy=copy.deepcopy(doc.project)
        draft=RouteDraft(doc);draft.set_mechs(mid,cradle_pair())
        self.assertEqual(doc.project,legacy)
        draft.apply();self.assertEqual(doc.project['missions'][1]['mechs'],cradle_pair())
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'cradle.json';doc.save(path);self.assertEqual(load(path),doc.project)
        doc.undo();self.assertEqual(doc.project,legacy)

    def test_mech_route_transactions_preserve_and_undo(self):
        from route_editor import RouteDraft
        from mechs import training_pair
        doc=Document(fixture());draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.set_mechs(mid,training_pair());draft.apply()
        authored=copy.deepcopy(doc.project);self.assertIn('dockable-mechs',authored['required_mechanics'])
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'mechs.json';doc.save(path);self.assertEqual(load(path),authored)
        doc.replace_routes('stage',[{'id':m['id'],'start_symbol':m['start_symbol'],'exits':m['exits']} for m in authored['missions']])
        self.assertEqual(doc.project,authored)
        draft=RouteDraft(doc);bad=training_pair();bad[0]['position'][1]=0
        with self.assertRaises(ProjectError):draft.set_mechs(mid,bad)
        self.assertEqual(draft.missions,authored['missions'])
        draft.set_mechs(mid,None);draft.apply();self.assertNotIn('mechs',doc.project['missions'][1]);doc.undo();self.assertEqual(doc.project,authored)

    def test_flight_gates_preserve_rename_remove_save_and_undo(self):
        import zlib
        from campaign_flight_gates_tests import fixture as gate_fixture
        from route_editor import RouteDraft
        plan, marker, image=gate_fixture();p=fixture()
        p['base'].update(size=len(image),crc32=zlib.crc32(image))
        p['missions'][0]['records']=marker['records'];p['missions'][0]['records'][0]['fields']=[]
        doc=Document(p);draft=RouteDraft(doc);draft.set_flight_gates('stage',plan)
        plan['gates'][0]['x']=5;self.assertEqual(draft.mission('stage')['flight_gates']['gates'][0]['x'],0)
        draft.apply();authored=copy.deepcopy(doc.project)
        self.assertIn('native-flight-gates',doc.project['required_mechanics'])
        doc.replace_routes('stage',[dict(id='stage',start_symbol='LEVEL1_1',exits={'clear':None})])
        self.assertEqual(doc.project,authored)
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'gates.json';doc.save(path);self.assertEqual(load(path),authored)
        draft=RouteDraft(doc);invalid=copy.deepcopy(plan);invalid['origin_record']='missing'
        with self.assertRaises(ProjectError):draft.set_flight_gates('stage',invalid)
        self.assertEqual(draft.missions,authored['missions'])
        draft.update('stage','renamed','LEVEL1_1',{'clear':None});draft.apply()
        self.assertIn('flight_gates',doc.project['missions'][0]);doc.undo();self.assertEqual(doc.project,authored)
        draft=RouteDraft(doc);draft.set_flight_gates('stage',None);draft.apply()
        self.assertNotIn('flight_gates',doc.project['missions'][0]);doc.undo();self.assertEqual(doc.project,authored)


    def test_player_briefing_preservation_removal_and_undo(self):
        from route_editor import RouteDraft
        doc=Document(fixture());draft=RouteDraft(doc)
        draft.set_brief('stage','Author notes');draft.set_briefing('stage','BLOCKADE\nDefeat the commander.');draft.apply()
        authored=copy.deepcopy(doc.project)
        doc.replace_routes('stage',[dict(id='stage',start_symbol='LEVEL1_1',exits={'clear':None})])
        self.assertEqual(doc.project,authored)
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'briefing.json';doc.save(path);self.assertEqual(load(path),authored)
        draft=RouteDraft(doc)
        for invalid in ('X'*321,'bad\ttext',chr(128)):
            with self.assertRaises(ProjectError):draft.set_briefing('stage',invalid)
            self.assertEqual(draft.missions,authored['missions'])
        draft.set_briefing('stage','');draft.apply()
        self.assertNotIn('briefing',doc.project['missions'][0]);self.assertEqual(doc.project['missions'][0]['brief'],'Author notes')
        doc.undo();self.assertEqual(doc.project,authored)

    def test_mission_brief_roundtrip_bulk_preservation_and_undo(self):
        from route_editor import RouteDraft
        doc=Document(fixture());draft=RouteDraft(doc);draft.set_brief('stage','RELAY\nClear the blockade together.');draft.apply()
        authored=copy.deepcopy(doc.project)
        doc.replace_routes('stage',[dict(id='stage',start_symbol='LEVEL1_1',exits={'clear':None})])
        self.assertEqual(doc.project,authored)
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'brief.json';doc.save(path);self.assertEqual(load(path),authored)
        draft=RouteDraft(doc)
        with self.assertRaises(ProjectError):draft.set_brief('stage','\x00')
        self.assertEqual(draft.missions,authored['missions'])
        draft.set_brief('stage','');draft.apply();self.assertNotIn('brief',doc.project['missions'][0])
        doc.undo();self.assertEqual(doc.project,authored)
    def test_encounter_symbol_and_objective_controls_validate_and_undo(self):
        from campaign_mission_tests import BossObjectiveTests
        from editor import Editor
        doc=Document(fixture());encounter=BossObjectiveTests().boss()
        doc.replace_programs([encounter],'map_programs')
        original=copy.deepcopy(doc.project)
        doc.change_encounter('encounter','boss',{'shape':'OTHER_SHIP'})
        changed=copy.deepcopy(doc.project)
        for step,values in [('boss',{'shape':'bad symbol'}),('boss',{'strategy':'ENEMY_ISTRAT'}),
                            ('defeat',{'boss':'missing'}),('boss',{'id':'renamed'})]:
            with self.assertRaises(ProjectError):doc.change_encounter('encounter',step,values)
            self.assertEqual(doc.project,changed)
        doc.undo();self.assertEqual(doc.project,original)
        doc.redo();self.assertEqual(doc.project,changed)
        commands=doc.project['map_programs'][0]['commands']
        for command in commands:
            self.assertEqual({f['id'] for f in Editor.encounter_fields(command)},set(command)-{'id','op'})
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,commands[-1],'boss'),(['boss'],True))
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,commands[0],'shape'),(['OTHER_SHIP'],False))

    def test_radio_reference_and_channel_controls_are_transactional(self):
        from campaign_dialogue_tests import project,line
        from campaign_mission_tests import example
        from editor import Editor
        p=project();p['dialogue'].append(dict(line(),id='reply',index=2))
        encounter=example();encounter['commands']=[{'id':'radio','op':'say','dialogue':'check','channel':1}]
        doc=Document(p);doc.replace_programs([encounter],'map_programs')
        original=copy.deepcopy(doc.project)
        doc.change_encounter('encounter','radio',{'dialogue':'reply','channel':2})
        changed=copy.deepcopy(doc.project)
        for values in ({'dialogue':'missing'},{'channel':0},{'dialogue':'check','channel':3}):
            with self.assertRaises(ProjectError):doc.change_encounter('encounter','radio',values)
            self.assertEqual(doc.project,changed)
        doc.undo();self.assertEqual(doc.project,original)
        doc.redo();self.assertEqual(doc.project,changed)
        command=doc.project['map_programs'][0]['commands'][0]
        self.assertEqual({f['id'] for f in Editor.encounter_fields(command)},{'dialogue','channel'})
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,command,'dialogue'),(['check','reply'],True))
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,command,'channel'),([1,2],True))

    def test_authored_boss_weapon_and_signal_contract(self):
        from campaign_mission_tests import PathBossTests
        from editor import Editor
        p=fixture();p['base']['size']=256
        p['required_mechanics']+=['native-map-program','native-path-program']
        p['missions'][0]['records'].append({'id':'record-000080','offset':128,'source':'02','fields':[]})
        encounter,_,_=PathBossTests().fixture()
        path={'format_version':1,'id':'boss-path','target':'PATH_PATROL','defeat_signal':True,'commands':[
            {'id':'arm','op':'weapon','name':'relslowelaser'},
            {'id':'wait','op':'wait','ticks':1},{'id':'loop','op':'jump','target':'wait'}]}
        p['programs']=[path];p['map_programs']=[encounter]
        doc=Document(p)
        self.assertTrue(Editor.path_fields(path['commands'][0])[0]['text'])
        bad=copy.deepcopy(encounter);bad['commands'][0]['op']='spawn-path'
        bad['commands'].pop()
        with self.assertRaisesRegex(ProjectError,'must spawn as authored bosses'):
            doc.replace_programs([bad],'map_programs')
        self.assertEqual(doc.project,p)
        replacement=copy.deepcopy(path);del replacement['defeat_signal']
        with self.assertRaisesRegex(ProjectError,'defeat_signal'):
            doc.replace_programs([replacement])
        self.assertEqual(doc.project,p)
        p['required_mechanics'].append('native-route');p['programs'][0]['boss_meter']=30
        doc=Document(p);doc.change_boss_meter('boss-path',40)
        self.assertEqual(doc.project['programs'][0]['boss_meter'],40)
        doc.undo();self.assertEqual(doc.project,p)
        spawn=doc.project['map_programs'][0]['commands'][0]
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,spawn,'path'),(['PATH_PATROL'],True))
        with self.assertRaisesRegex(ProjectError,'unique path program'):
            doc.change_encounter(encounter['id'],spawn['id'],{'path':'PATH_MISSING'})
        self.assertEqual(doc.project,p)
        with self.assertRaisesRegex(ProjectError,'spawn health exceeds'):
            doc.change_boss_meter('boss-path',19)
        self.assertEqual(doc.project,p)

    def test_undo_redo_invalid_edit_and_branching_history(self):
        doc = Document(fixture())
        doc.change('stage', 'actor-1', 'x', 20)
        changed = copy.deepcopy(doc.project)
        doc.undo()
        self.assertEqual(doc.project, fixture())
        doc.redo()
        self.assertEqual(doc.project, changed)
        with self.assertRaises(ProjectError):
            doc.change('stage', 'actor-1', 'x', 3)
        self.assertEqual(doc.project, changed)
        doc.undo()
        doc.change('stage', 'actor-1', 'x', 24)
        doc.redo()
        self.assertEqual(compile_patches(doc.project)[0]['replacement'], '06')

    def test_placement_is_one_atomic_undo(self):
        p = fixture()
        p['missions'][0]['records'][0]['fields'].append(
            {'id':'y', 'offset':3, 'width':1, 'signed':True, 'scale':4, 'value':8})
        doc = Document(p)
        doc.change_many('stage', 'actor-1', {'x':20, 'y':40})
        self.assertEqual(len(doc.undo_stack), 1)
        doc.undo()
        self.assertEqual(doc.project, p)
        with self.assertRaises(ProjectError):
            doc.change_many('stage', 'actor-1', {'x':20, 'y':9999})
        self.assertEqual(doc.project, p)
        self.assertFalse(doc.undo_stack)

    def test_program_transaction_rolls_back_and_undo_restores_absent_key(self):
        from campaign_program_tests import authored
        doc=Document(fixture())
        program=authored()
        doc.replace_programs([program])
        self.assertIn('native-path-program', doc.project['required_mechanics'])
        self.assertTrue(doc.dirty)
        doc.undo()
        self.assertEqual(doc.project,fixture())
        self.assertFalse(doc.dirty)
        doc.redo()
        self.assertEqual(doc.project['programs'],[program])
        before=copy.deepcopy(doc.project)
        program['commands'][1]['ticks']=0
        with self.assertRaises(ProjectError):
            doc.replace_programs([program])
        self.assertEqual(doc.project,before)
        doc.undo()
        self.assertEqual(doc.project,fixture())

    def test_route_transaction_preserves_source_and_existing_undo(self):
        doc=Document(fixture());doc.change('stage','actor-1','x',20)
        changed=copy.deepcopy(doc.project)
        routes=[{'id':'stage','start_symbol':'LEVEL1_1','exits':{'clear':'next'}},
                {'id':'next','start_symbol':'LEVEL1_2','exits':{'clear':None}}]
        doc.replace_routes('stage',routes)
        self.assertEqual(doc.project['missions'][0]['records'],changed['missions'][0]['records'])
        doc.undo();self.assertEqual(doc.project,changed)
        doc.undo();self.assertEqual(doc.project,fixture())
        doc.redo();doc.redo()
        before=copy.deepcopy(doc.project);routes[1]['exits']={'clear':'stage'}
        with self.assertRaises(ProjectError):doc.replace_routes('stage',routes)
        self.assertEqual(doc.project,before)

    def test_dialogue_edit_dependency_and_undo(self):
        from campaign_dialogue_tests import project,line
        p=project();del p['dialogue'];p['required_mechanics'].remove('native-dialogue')
        doc=Document(p);doc.replace_programs([line()],'dialogue')
        self.assertIn('native-dialogue',doc.project['required_mechanics'])
        edited=copy.deepcopy(doc.project)
        bad=line();bad['text']='bad\ncontrol'
        with self.assertRaises(ProjectError):doc.replace_programs([bad],'dialogue')
        self.assertEqual(doc.project,edited)
        doc.undo();self.assertEqual(doc.project,p)
        doc.redo();self.assertEqual(doc.project,edited)

    def test_direct_path_parameters_and_branch_edits_are_atomic(self):
        from campaign_program_tests import authored
        doc=Document(fixture());doc.replace_programs([authored()])
        doc.change_path('patrol','pause',{'ticks':20})
        changed=copy.deepcopy(doc.project)
        for command,values in [('pause',{'ticks':0}),('repeat',{'target':'repeat'}),
                               ('repeat',{'target':'missing'}),('entry',{'op':'remove'})]:
            with self.assertRaises(ProjectError):
                doc.change_path('patrol',command,values)
            self.assertEqual(doc.project,changed)
        doc.change_path('patrol','repeat',{'target':'entry'})
        doc.undo();self.assertEqual(doc.project,changed)
        doc.redo()
        self.assertEqual(doc.project['programs'][0]['commands'][2]['target'],'entry')

    def test_encounter_edit_and_invalid_objective_roll_back(self):
        from campaign_mission_tests import BossObjectiveTests
        doc=Document(fixture())
        encounter=BossObjectiveTests().boss()
        doc.replace_programs([encounter], 'map_programs')
        before=copy.deepcopy(doc.project)
        doc.change_encounter('encounter','boss',{'x':120,'y':-200})
        doc.undo()
        self.assertEqual(doc.project,before)
        doc.redo()
        self.assertEqual(doc.project['map_programs'][0]['commands'][0]['x'],120)
        changed=copy.deepcopy(doc.project)
        encounter['commands'][1]['boss']='missing'
        with self.assertRaises(ProjectError):
            doc.replace_programs([encounter], 'map_programs')
        self.assertEqual(doc.project,changed)

    def test_encounter_branch_fields_and_undo_reject_missing_destinations(self):
        from campaign_mission_tests import BranchTests
        from editor import Editor
        p=fixture();p['base']['size']=256
        for at in (128,144):
            p['missions'][0]['records'].append({'id':f'record-{at:06x}','offset':at,'source':'02','fields':[]})
        doc=Document(p);encounter,_,_=BranchTests().fixture()
        doc.replace_programs([encounter],'map_programs')
        doc.change_encounter('encounter','rescue-route',{'equals':50,'field':'slippy-health'})
        changed=copy.deepcopy(doc.project)
        for values in ({'equals':256},{'field':'unknown'},{'then_record':'record-000099'}):
            with self.assertRaises(ProjectError):doc.change_encounter('encounter','rescue-route',values)
            self.assertEqual(doc.project,changed)
        doc.undo();self.assertEqual(doc.project['map_programs'][0]['commands'][-1]['equals'],0)
        doc.redo();self.assertEqual(doc.project,changed)
        fields=Editor.encounter_fields(doc.project['map_programs'][0]['commands'][-1])
        self.assertEqual([f['id'] for f in fields],['field','equals','then_record'])
        self.assertEqual([f['text'] for f in fields],[True,False,True])
        self.assertEqual(Editor.encounter_choices(doc.project,encounter,encounter['commands'][-1],'then_record'),
                         (['record-000080','record-000090'],True))

    def test_finish_outcomes_validate_transactionally(self):
        from campaign_mission_tests import FinishTests
        from editor import Editor
        p=fixture();p['base']['size']=256
        p['required_mechanics']+=['native-map-program','native-route']
        p['missions'][0]['exits'].update({'native-11':None,'native-12':None})
        p['missions'][0]['records'].append({'id':'record-000080','offset':128,'source':'02','fields':[]})
        program,_,_=FinishTests().fixture()
        p['map_programs']=[program]
        doc=Document(p)
        for values in ({'then_exit':1},{'then_exit':13},{'else_exit':11}):
            with self.assertRaises(ProjectError):doc.change_encounter('encounter','route-choice',values)
            self.assertEqual(doc.project,p)
        doc.change_encounter('encounter','route-choice',{'equals':64})
        doc.undo();self.assertEqual(doc.project,p)
        doc.redo();self.assertEqual(doc.project['map_programs'][0]['commands'][-1]['equals'],64)
        fields=Editor.encounter_fields(program['commands'][-1])
        self.assertEqual([f['text'] for f in fields],[True,False,False,False])
        self.assertEqual(Editor.encounter_choices(doc.project,program,program['commands'][-1],'then_exit'),([11],True))
        del p['missions'][0]['exits']['native-12']
        with self.assertRaisesRegex(ProjectError,'explicit mission exits'):Document(p)

    def test_save_load_retains_opaque_records_and_recovery_file(self):
        doc = Document(fixture())
        doc.change('stage', 'actor-1', 'x', 20)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'project.json'
            doc.save(path)
            self.assertEqual(load(path), doc.project)
            recovery = path.with_name(path.name + '.tmp')
            recovery.write_text('recovery', encoding='utf-8')
            with self.assertRaises(FileExistsError):
                doc.save(path)
            self.assertEqual(recovery.read_text(encoding='utf-8'), 'recovery')
            self.assertEqual(load(path), doc.project)

class RouteDraftTests(unittest.TestCase):
    def test_boss_pool_targets_follow_atomic_rename_and_reject_stale_draft(self):
        from boss_pools import sentry_pool
        from route_editor import RouteDraft
        doc=Document(fixture());draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.apply()
        before=copy.deepcopy(doc.project)
        doc.replace_programs([sentry_pool([mid],3)],'boss_pools');pooled=copy.deepcopy(doc.project)
        self.assertIn('arena-boss-program',pooled['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before);doc.redo()
        draft=RouteDraft(doc)
        with self.assertRaisesRegex(ProjectError,'boss pools'):draft.remove(mid)
        draft.update(mid,'renamed','',{'clear':None});draft.apply()
        self.assertEqual(doc.project['boss_pools'][0]['targets'],['renamed'])
        doc.undo();self.assertEqual(doc.project,pooled)
        draft=RouteDraft(doc);doc.replace_programs([sentry_pool([mid],1)],'boss_pools')
        with self.assertRaisesRegex(ProjectError,'changed'):draft.apply()
        stable=copy.deepcopy(doc.project)
        bad=sentry_pool(['stage'],3)
        with self.assertRaises(ProjectError):doc.replace_programs([bad],'boss_pools')
        self.assertEqual(doc.project,stable)

    def test_weak_point_authoring_layout_and_pack(self):
        from campaign_project_tests import IMAGE
        from arena_boss import shield_sentry
        from route_editor import RouteDraft
        from compile import encode
        doc=Document(fixture());draft=RouteDraft(doc)
        mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        program=shield_sentry();draft.set_boss_program(mid,program);draft.apply()
        self.assertEqual(encode(doc.project,IMAGE,123)[:8],b'SFECPK12')
        saved=copy.deepcopy(doc.project)
        for key,value in [('radius',97),('health',0),('offset',[0,0,0]),('offset',[-56,300,-240])]:
            bad=shield_sentry();bad['weak_points'][0][key]=value
            with self.assertRaises(ProjectError):RouteDraft(doc).set_boss_program(mid,bad)
        self.assertEqual(doc.project,saved)
        draft=RouteDraft(doc);draft.mission(mid)['terrain']=[0]*81;draft.mission(mid)['terrain'][40]=512
        ridge=shield_sentry();ridge['weak_points']=[dict(id=1,health=40,radius=40,offset=[16,228,16])]
        with self.assertRaisesRegex(ProjectError,'intersects terrain'):draft.set_boss_program(mid,ridge)
        draft=RouteDraft(doc);draft.set_boss_program(mid,None);draft.apply();doc.undo()
        self.assertEqual(doc.project,saved)

    def test_patrol_authoring_validation_and_undo(self):
        from campaign_project_tests import IMAGE
        from route_editor import RouteDraft
        from arena_boss import patrol_sentry
        from compile import encode
        doc=Document(fixture());before=copy.deepcopy(doc.project);draft=RouteDraft(doc)
        mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        draft.set_boss_program(mid,patrol_sentry());draft.apply()
        self.assertEqual(encode(doc.project,IMAGE,123)[:8],b'SFECPK11')
        changed=copy.deepcopy(doc.project)
        doc.undo();self.assertEqual(doc.project,before);doc.redo();self.assertEqual(doc.project,changed)
        draft=RouteDraft(doc)
        for motion in ({'extent':0,'period':120},{'extent':96,'period':121},{'extent':513,'period':32}):
            program=patrol_sentry();program['patrol']=motion
            with self.assertRaises(ProjectError):draft.set_boss_program(mid,program)
        self.assertEqual(draft.mission(mid)['boss_program'],patrol_sentry())
        draft.mission(mid)['interior']=[dict(id=1,minimum=[200,-300,-20],maximum=[220,-200,20])]
        with self.assertRaisesRegex(ProjectError,'patrol intersects'):draft.set_boss_program(mid,patrol_sentry())

    def test_lock_on_draft_rename_bulk_undo_and_disable(self):
        from route_editor import RouteDraft
        from compile import encode
        from campaign_project_tests import IMAGE
        doc=Document(fixture());before=copy.deepcopy(doc.project);draft=RouteDraft(doc)
        mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        with self.assertRaises(ProjectError):draft.set_lock_on('stage',True)
        draft.set_lock_on(mid,True);draft.update(mid,'locked','',{'clear':None});draft.apply()
        changed=copy.deepcopy(doc.project);self.assertTrue(changed['missions'][1]['lock_on'])
        self.assertIn('arena-lock-on',changed['required_mechanics']);self.assertEqual(encode(changed,IMAGE,123)[:8],b'SFECPK13')
        doc.undo();self.assertEqual(doc.project,before);doc.redo()
        doc.replace_routes('stage',[{k:m[k] for k in ('id','start_symbol','exits')} for m in changed['missions']])
        self.assertEqual(doc.project,changed)
        draft=RouteDraft(doc);draft.set_lock_on('locked',False);draft.apply()
        self.assertEqual(encode(doc.project,IMAGE,123)[:8],b'SFECPK07')

    def test_boss_phases_atomic_undo_bulk_and_legacy_preservation(self):
        from route_editor import RouteDraft
        from arena_boss import pulse_sentry
        from interior import training_room
        doc=Document(fixture());before=copy.deepcopy(doc.project);draft=RouteDraft(doc)
        mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        draft.set_interior(mid,training_room());draft.set_terrain(mid,[16]*81)
        phases=pulse_sentry();draft.set_boss_program(mid,phases);phases[0]['health']=1
        saved=copy.deepcopy(draft.missions)
        for bad in ([],phases):
            with self.assertRaises(ProjectError):draft.set_boss_program(mid,bad)
            self.assertEqual(draft.missions,saved)
        with self.assertRaisesRegex(ProjectError,'sentry arena'):draft.set_boss_program('stage',pulse_sentry())
        draft.update(mid,'pulse','',{'clear':None});draft.apply();changed=copy.deepcopy(doc.project)
        self.assertEqual(changed['missions'][1]['boss_program'],pulse_sentry())
        self.assertEqual(changed['missions'][0]['records'],before['missions'][0]['records'])
        self.assertIn('arena-boss-program',changed['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before);doc.redo();self.assertEqual(doc.project,changed)
        rows=[{key:m[key] for key in ('id','start_symbol','exits')} for m in changed['missions']]
        doc.replace_routes('stage',rows);self.assertEqual(doc.project,changed)
        draft=RouteDraft(doc);draft.set_boss_program('pulse',None);draft.apply()
        self.assertNotIn('boss_program',doc.project['missions'][1]);doc.undo();self.assertEqual(doc.project,changed)

    def test_terrain_draft_and_bulk_preservation_are_atomic(self):
        from route_editor import RouteDraft
        from compile import encode
        from campaign_project_tests import IMAGE
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        for bad in ([1]*80,[513]*81,[True]*81):
            with self.assertRaises(ProjectError):draft.set_terrain(mid,bad)
            self.assertNotIn('terrain',draft.mission(mid))
        with self.assertRaises(ProjectError):draft.set_terrain('stage',[128]*81)
        draft.set_terrain(mid,[128]*81);draft.update(mid,'hills','',{'clear':None});draft.apply()
        changed=copy.deepcopy(doc.project);self.assertIn('arena-terrain',changed['required_mechanics'])
        packed=encode(changed,IMAGE,123);self.assertEqual(packed[:8],b'SFECPK08')
        doc.undo();self.assertEqual(doc.project,before);doc.redo();self.assertEqual(doc.project,changed)
        routes=[{k:m[k] for k in ('id','start_symbol','exits')} for m in changed['missions']]
        doc.replace_routes('stage',routes);self.assertEqual(encode(doc.project,IMAGE,123),packed)
        draft=RouteDraft(doc);draft.set_terrain('hills',None);draft.apply()
        self.assertNotIn('terrain',doc.project['missions'][1]);self.assertEqual(encode(doc.project,IMAGE,123)[:8],b'SFECPK07')
        doc.undo();self.assertEqual(encode(doc.project,IMAGE,123),packed)


    def test_arena_creation_rename_dependencies_and_undo_are_atomic(self):
        from route_editor import RouteDraft
        from compile import encode
        from campaign_project_tests import IMAGE
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        draft=RouteDraft(doc);mid=draft.add('arena-sentry')
        with self.assertRaisesRegex(ProjectError,'unreachable'):draft.apply()
        self.assertEqual(doc.project,before);self.assertFalse(doc.undo_stack)
        draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        draft.update(mid,'sentry','',{'clear':None});draft.apply()
        changed=copy.deepcopy(doc.project)
        self.assertEqual(changed['players'],[2])
        self.assertIn('arena-sentry',changed['required_mechanics'])
        self.assertEqual(changed['missions'][0]['records'],before['missions'][0]['records'])
        self.assertEqual(changed['missions'][0]['exits'],{'clear':'sentry'})
        self.assertEqual(changed['missions'][1]['kind'],'arena-sentry')
        self.assertEqual(encode(changed,IMAGE,123)[:8],b'SFECPK07')
        doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)
        for start,exits in [('LEVEL1_1',{'clear':None}),('',{'clear':None,'native-1':None})]:
            draft=RouteDraft(doc);draft.update('sentry','sentry',start,exits)
            with self.assertRaises(ProjectError):draft.apply()
            self.assertEqual(doc.project,changed)

    def test_bulk_routes_retain_arena_kind_and_roundtrip(self):
        from compile import encode
        from campaign_project_tests import IMAGE
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        routes=[dict(id='stage',start_symbol='LEVEL1_1',exits={'clear':'sentry'}),
                dict(id='sentry',kind='arena-sentry',start_symbol='',exits={'clear':None})]
        doc.replace_routes('stage',routes);changed=copy.deepcopy(doc.project)
        packed=encode(changed,IMAGE,123)
        del routes[1]['kind']
        doc.replace_routes('stage',routes)
        self.assertEqual(encode(doc.project,IMAGE,123),packed)
        doc.undo();doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)
        routes[0]['kind']='arena-sentry';routes[0]['start_symbol']=''
        with self.assertRaisesRegex(ProjectError,'own their actors'):doc.replace_routes('stage',routes)
        self.assertEqual(doc.project,changed)

    def test_arena_rejects_original_and_adds_two_player_dependency_for_solo_ex(self):
        from route_editor import RouteDraft
        for experience in ('original','ex'):
            p=fixture();p['base']['experience']=experience;p['players']=[1]
            p['required_mechanics']=['native-map'];doc=Document(p);draft=RouteDraft(doc)
            if experience=='original':
                with self.assertRaisesRegex(ProjectError,'require an EX'):draft.add('arena-sentry')
                self.assertEqual(draft.missions,p['missions']);self.assertEqual(doc.project,p)
            else:
                mid=draft.add('arena-sentry')
                draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.apply()
                self.assertIn('ex-two-player',doc.project['required_mechanics'])
                self.assertEqual(doc.project['players'],[2])
                doc.undo();self.assertEqual(doc.project,p)

    def test_mission_rename_preserves_records_entry_and_encounter_bindings(self):
        from route_editor import RouteDraft
        from campaign_mission_tests import example
        doc=Document(fixture());doc.replace_programs([example()],'map_programs')
        doc.change('stage','actor-1','x',20);before=copy.deepcopy(doc.project)
        draft=RouteDraft(doc)
        draft.update('stage','corneria','LEVEL1_1',{'clear':None})
        draft.apply()
        self.assertEqual(doc.project['entry'],'corneria')
        self.assertEqual(doc.project['missions'][0]['records'],before['missions'][0]['records'])
        self.assertEqual(doc.project['map_programs'][0]['mission'],'corneria')
        doc.undo();self.assertEqual(doc.project,before)
        doc.undo();self.assertEqual(doc.project['missions'][0]['records'],fixture()['missions'][0]['records'])
        doc.redo();doc.redo();self.assertEqual(doc.project['entry'],'corneria')

    def test_new_mission_remains_a_draft_until_reachable(self):
        from route_editor import RouteDraft
        doc=Document(fixture());before=copy.deepcopy(doc.project);draft=RouteDraft(doc)
        mid=draft.add()
        with self.assertRaisesRegex(ProjectError,'unreachable'):draft.apply()
        self.assertEqual(doc.project,before);self.assertFalse(doc.undo_stack)
        draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        draft.update(mid,'asteroids','LEVEL1_2',{'clear':None})
        draft.apply()
        self.assertEqual(doc.project['missions'][0]['exits'],{'clear':'asteroids'})
        self.assertEqual(doc.project['missions'][1]['records'],[])
        doc.undo();self.assertEqual(doc.project,before)

    def test_bad_outcomes_and_nonterminating_routes_roll_back(self):
        from route_editor import RouteDraft
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        for exits in ({'clear':'stage'},{'clear':'missing'},{'clear':None,'native-8':None}):
            draft=RouteDraft(doc);draft.update('stage','stage','LEVEL1_1',exits)
            with self.assertRaises(ProjectError):draft.apply()
            self.assertEqual(doc.project,before)

    def test_deletion_does_not_drop_bound_encounters_or_rewrite_incoming_links(self):
        from route_editor import RouteDraft
        from campaign_mission_tests import example
        from campaign_route_tests import routed
        p=routed();doc=Document(p);doc.replace_programs([example()],'map_programs')
        draft=RouteDraft(doc)
        with self.assertRaisesRegex(ProjectError,'encounter programs'):draft.remove('stage')
        before=copy.deepcopy(doc.project);draft.remove('second')
        with self.assertRaisesRegex(ProjectError,'unknown mission'):draft.apply()
        self.assertEqual(doc.project,before)
        draft.update('stage','stage','LEVEL1_1',{'clear':None});draft.apply()
        self.assertEqual(len(doc.project['missions']),1)
        doc.undo();self.assertEqual(doc.project,before)

    def test_stale_route_draft_cannot_overwrite_source_edits(self):
        from route_editor import RouteDraft
        doc=Document(fixture());draft=RouteDraft(doc)
        draft.update('stage','renamed','LEVEL1_1',{'clear':None})
        doc.change('stage','actor-1','x',20);before=copy.deepcopy(doc.project)
        with self.assertRaisesRegex(ProjectError,'changed while'):draft.apply()
        self.assertEqual(doc.project,before)

class InteriorDraftTests(unittest.TestCase):
    def test_interior_terrain_atomicity_rename_bulk_and_undo(self):
        from route_editor import RouteDraft
        from interior import training_room
        doc=Document(fixture());before=copy.deepcopy(doc.project);draft=RouteDraft(doc)
        mid=draft.add('arena-sentry');draft.update('stage','stage','LEVEL1_1',{'clear':mid})
        draft.set_interior(mid,training_room());saved=copy.deepcopy(draft.missions)
        with self.assertRaisesRegex(ProjectError,'obstructs'):draft.set_terrain(mid,[320]*81)
        self.assertEqual(draft.missions,saved)
        bad=training_room();bad[1]['id']=bad[0]['id']
        with self.assertRaisesRegex(ProjectError,'duplicate'):draft.set_interior(mid,bad)
        self.assertEqual(draft.missions,saved)
        with self.assertRaisesRegex(ProjectError,'sentry arena'):draft.set_interior('stage',[])
        draft.update(mid,'room','',{'clear':None});draft.apply();changed=copy.deepcopy(doc.project)
        self.assertEqual(doc.project['missions'][1]['interior'],training_room())
        self.assertIn('arena-interior',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)
        rows=[{key:m[key] for key in ('id','start_symbol','exits')} for m in changed['missions']]
        doc.replace_routes('stage',rows);self.assertEqual(doc.project,changed)
        draft=RouteDraft(doc);draft.set_interior('room',None);draft.apply()
        self.assertNotIn('interior',doc.project['missions'][1]);doc.undo();self.assertEqual(doc.project,changed)

class CommandDraftTests(unittest.TestCase):
    def test_component_slot_controls_and_objective_rename(self):
        from campaign_mission_tests import ComponentTests
        from campaign_program_tests import authored
        from step_editor import CommandDraft
        from editor import Editor
        encounter,part_project,_=ComponentTests().fixture()
        p=fixture();p['base']['size']=256
        p['required_mechanics']+=['native-path-program','native-map-program','native-route']
        p['programs']=[]
        for slot,part in enumerate(part_project['programs']):
            path=authored();path.update(part,id='component-'+str(slot));p['programs'].append(path)
        p['map_programs']=[encounter];doc=Document(p)
        spawn=encounter['commands'][0];wait=encounter['commands'][-1]
        self.assertEqual(Editor.encounter_choices(p,encounter,spawn,'path'),(['PATH_PATROL'],True))
        self.assertEqual(Editor.encounter_choices(p,encounter,wait,'left'),(['left'],True))
        self.assertEqual({f['id'] for f in Editor.encounter_fields(wait)},{'left','right'})
        draft=CommandDraft(doc,'map_programs','encounter')
        draft.update(0,dict(draft.commands[0],id='port-core'));draft.apply()
        self.assertEqual(doc.project['map_programs'][0]['commands'][-1]['left'],'port-core')
        doc.undo();self.assertEqual(doc.project,p)
        with self.assertRaises(ProjectError):doc.change_encounter('encounter','left',{'slot':1})
        self.assertEqual(doc.project,p)
        draft=CommandDraft(doc,'programs','component-0');draft.metadata({'boss_component':1})
        with self.assertRaisesRegex(ProjectError,'component path'):draft.apply()
        self.assertEqual(doc.project,p)

    def test_new_program_adds_dependency_and_undo_restores_absence(self):
        from step_editor import CommandDraft
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'programs')
        draft.metadata({'id':'new-path','target':'PATH_TEST'})
        draft.apply()
        self.assertIn('native-path-program',doc.project['required_mechanics'])
        self.assertEqual(doc.project['programs'][0]['commands'],[{'id':'entry','op':'end'}])
        changed=copy.deepcopy(doc.project)
        doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)
        draft=CommandDraft(doc,'map_programs')
        draft.metadata({'id':'new-path','target':'MAP_TEST','resume_record':'record-000080'})
        with self.assertRaisesRegex(ProjectError,'duplicate program ID'):draft.apply()
        self.assertEqual(doc.project,changed)

    def test_path_slot_retargets_authored_actors_atomically(self):
        from step_editor import CommandDraft
        from campaign_mission_tests import example
        doc=self.path_document();encounter=example();encounter['commands'][0]['path']='PATH_TEST'
        doc.replace_programs([encounter],'map_programs');before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'programs','patrol');draft.metadata({'target':'PATH_RELOCATED'})
        draft.apply()
        self.assertEqual(doc.project['map_programs'][0]['commands'][0]['path'],'PATH_RELOCATED')
        self.assertEqual(doc.project['programs'][0]['target'],'PATH_RELOCATED')
        changed=copy.deepcopy(doc.project)
        doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)
        draft=CommandDraft(doc,'programs','patrol');draft.metadata({'target':'invalid slot'})
        with self.assertRaises(ProjectError):draft.apply()
        self.assertEqual(doc.project,changed)

    def test_metadata_dependency_and_concurrent_reference_edits_are_rejected(self):
        from step_editor import CommandDraft
        from campaign_mission_tests import example
        doc=self.path_document();before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'programs','patrol');draft.metadata({'boss_meter':100,'defeat_signal':True})
        with self.assertRaisesRegex(ProjectError,'native-route'):draft.apply()
        self.assertEqual(doc.project,before)
        draft=CommandDraft(doc,'programs','patrol');draft.metadata({'target':'PATH_OTHER'})
        doc.replace_programs([example()],'map_programs');changed=copy.deepcopy(doc.project)
        with self.assertRaisesRegex(ProjectError,'Encounters changed'):draft.apply()
        self.assertEqual(doc.project,changed)

    def path_document(self):
        from campaign_program_tests import authored
        doc=Document(fixture());doc.replace_programs([authored()])
        return doc

    def test_draft_builds_and_renames_graph_with_one_undo(self):
        from step_editor import CommandDraft,new_command
        doc=self.path_document();before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'programs','patrol')
        draft.update(1,dict(draft.commands[1],id='windup'))
        self.assertEqual(draft.commands[2]['target'],'windup')
        draft.insert(2,new_command('programs','rotate-z','telegraph'))
        draft.update(2,dict(draft.commands[2],delta=8))
        self.assertEqual(doc.project,before)
        draft.apply();changed=copy.deepcopy(doc.project)
        self.assertEqual([c['id'] for c in changed['programs'][0]['commands']],['entry','windup','telegraph','repeat'])
        doc.undo();self.assertEqual(doc.project,before)
        doc.redo();self.assertEqual(doc.project,changed)

    def test_invalid_delete_reorder_and_repair_do_not_leak(self):
        from step_editor import CommandDraft
        doc=self.path_document();before=copy.deepcopy(doc.project);history=len(doc.undo_stack)
        draft=CommandDraft(doc,'programs','patrol');saved=copy.deepcopy(draft.commands[1])
        draft.remove(1)
        with self.assertRaisesRegex(ProjectError,'unknown branch target'):draft.apply()
        self.assertEqual(doc.project,before);self.assertEqual(len(doc.undo_stack),history)
        draft.insert(1,saved);draft.move(1,1)
        with self.assertRaises(ProjectError):draft.apply()
        self.assertEqual(doc.project,before)
        draft.move(2,-1);draft.apply()
        self.assertEqual(doc.project,before);self.assertEqual(len(doc.undo_stack),history)

    def test_duplicate_ids_and_stale_drafts_preserve_document(self):
        from step_editor import CommandDraft
        doc=self.path_document();draft=CommandDraft(doc,'programs','patrol')
        with self.assertRaisesRegex(ProjectError,'Duplicate'):draft.insert(0,draft.commands[0])
        with self.assertRaisesRegex(ProjectError,'Duplicate'):draft.update(1,dict(draft.commands[1],id='entry'))
        doc.change_path('patrol','pause',{'ticks':20});changed=copy.deepcopy(doc.project)
        with self.assertRaisesRegex(ProjectError,'changed while'):draft.apply()
        self.assertEqual(doc.project,changed)

    def test_boss_rename_updates_objective_without_changing_opaque_records(self):
        from step_editor import CommandDraft
        from campaign_mission_tests import BossObjectiveTests
        doc=Document(fixture());doc.replace_programs([BossObjectiveTests().boss()],'map_programs')
        before=copy.deepcopy(doc.project);draft=CommandDraft(doc,'map_programs','encounter')
        draft.update(0,dict(draft.commands[0],id='shield-core'))
        self.assertEqual(draft.commands[1]['boss'],'shield-core')
        draft.apply()
        self.assertEqual(doc.project['missions'],before['missions'])
        self.assertEqual(doc.project['map_programs'][0]['commands'][1]['boss'],'shield-core')
        doc.undo();self.assertEqual(doc.project,before)

    def test_operation_templates_drop_old_operands_and_keep_shared_values(self):
        from step_editor import new_command,operations,operands
        from program import OPS
        self.assertEqual(operations('programs'),list(OPS))
        for op in operations('programs'):
            command=new_command('programs',op,'step')
            self.assertEqual(set(command)-{'id','op'},set(operands('programs',op)))
        spawn=new_command('map_programs','spawn-native','actor')
        spawn.update(x=300,strategy='BOSS7_ISTRAT')
        path=new_command('map_programs','spawn-path','actor',spawn)
        self.assertEqual(path['x'],300);self.assertNotIn('strategy',path)
        self.assertEqual(path['health'],1)
        self.assertEqual(new_command('programs','wait','pause')['ticks'],1)

    def test_typed_supply_draft_adds_adapter_and_undoes_atomically(self):
        from step_editor import CommandDraft,new_command
        from campaign_mission_tests import example
        doc=Document(fixture());doc.replace_programs([example()],'map_programs')
        before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'map_programs','encounter')
        supply=new_command('map_programs','spawn-pickup','supply',dict(x=100,shape='OLD_SHAPE'))
        self.assertEqual(supply['kind'],'bomb');self.assertNotIn('shape',supply)
        draft.insert(0,supply);draft.apply()
        self.assertIn('ex-bomb-collector',doc.project['required_mechanics'])
        self.assertEqual(doc.project['missions'],before['missions'])
        doc.change_encounter('encounter','supply',{'kind':'none'})
        self.assertEqual(doc.project['map_programs'][0]['commands'][0]['kind'],'none')
        changed=copy.deepcopy(doc.project)
        with self.assertRaisesRegex(ProjectError,'unsupported pickup kind'):
            doc.change_encounter('encounter','supply',{'kind':'health'})
        self.assertEqual(doc.project,changed)
        doc.undo();doc.undo();self.assertEqual(doc.project,before)

    def test_typed_supply_retains_selected_identity_adapter(self):
        from step_editor import CommandDraft,new_command
        from campaign_mission_tests import example
        source=fixture();source['required_mechanics'].append('ex-player-pickups')
        doc=Document(source);doc.replace_programs([example()],'map_programs')
        before=copy.deepcopy(doc.project)
        draft=CommandDraft(doc,'map_programs','encounter')
        draft.insert(0,new_command('map_programs','spawn-pickup','supply'));draft.apply()
        self.assertNotIn('ex-bomb-collector',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        p=example();p['commands']=[dict(id='supply',op='spawn-pickup',kind='none',x=0,y=0,z=0,delay=0)]
        doc.replace_programs([p],'map_programs')
        self.assertNotIn('ex-bomb-collector',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)

    def test_bulk_typed_supply_import_adds_adapter(self):
        from campaign_mission_tests import example
        doc=Document(fixture());before=copy.deepcopy(doc.project)
        p=example();p['commands']=[dict(id='supply',op='spawn-pickup',kind='none',x=0,y=0,z=0,delay=0)]
        doc.replace_programs([p],'map_programs')
        self.assertIn('ex-bomb-collector',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        original=fixture();original['base']['experience']='original'
        original['players']=[1];original['required_mechanics']=['native-map']
        doc=Document(original)
        with self.assertRaisesRegex(ProjectError,'adapter unavailable: ex-bomb-collector'):
            doc.replace_programs([p],'map_programs')
        self.assertEqual(doc.project,original);self.assertFalse(doc.undo_stack)

    def test_upgrade_dependencies_are_atomic_for_inline_draft_and_pool_edits(self):
        from step_editor import CommandDraft,new_command
        from campaign_mission_tests import example
        doc=Document(fixture());p=example()
        p['commands']=[dict(id='supply',op='spawn-pickup',kind='bomb',x=0,y=0,z=0,delay=0)]
        doc.replace_programs([p],'map_programs');before=copy.deepcopy(doc.project)
        doc.change_encounter('encounter','supply',{'kind':'laser'})
        self.assertIn('ex-player-pickups',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        draft=CommandDraft(doc,'map_programs','encounter')
        draft.update(0,dict(draft.commands[0],kind='wireframe'));draft.apply()
        self.assertIn('ex-player-pickups',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        pools=[dict(id='mixed',min_count=0,max_count=1,kinds=['bomb','laser','wireframe'],
                    targets=[dict(encounter='encounter',actor='supply')])]
        doc.replace_programs(pools,'supply_pools')
        self.assertIn('ex-player-pickups',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)
        p['commands'][0]['kind']='laser';doc.replace_programs([p],'map_programs')
        self.assertIn('ex-player-pickups',doc.project['required_mechanics'])
        doc.undo();self.assertEqual(doc.project,before)

if __name__ == '__main__':
    unittest.main()
