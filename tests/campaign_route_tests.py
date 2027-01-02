"""Route compilation and native outcome validation without game assets."""
from pathlib import Path
import copy
import struct
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
from campaign_project_tests import fixture,IMAGE
from project import validate,ProjectError
from compile import encode

def routed():
    p=fixture();p['required_mechanics'].append('native-route')
    p['missions'][0]['exits']={'clear':'second'}
    p['missions'].append({'id':'second','start_symbol':'LEVEL1_2','exits':{'clear':None},'records':[]})
    return p

class RouteTests(unittest.TestCase):
    def test_typed_ground_envelope_and_entry_checks(self):
        from mechs import ground_pair
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','dockable-ground']
        sites,entry=ground_pair();arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='',mechs=sites,ground_entry=entry)
        validate(p);data=encode(p,IMAGE,123);self.assertEqual(data[:8],b'SFECPK18')
        arena['mechs'].reverse();self.assertEqual(encode(p,IMAGE,123),data)
        for change in (lambda m:m.pop('ground_entry'),lambda m:m.update(mechs=1),lambda m:m.update(mechs=[1]),lambda m:m['mechs'][0].update(kind='submarine'),
            lambda m:m['ground_entry'][0].__setitem__(1,-10),lambda m:m['ground_entry'].__setitem__(0,[0,-256,0]),
            lambda m:m['ground_entry'].__setitem__(0,m['ground_entry'][1]),lambda m:m['ground_entry'][0].__setitem__(0,4073)):
            bad=copy.deepcopy(p);change(bad['missions'][1])
            with self.assertRaises(ProjectError):validate(bad)
        old=copy.deepcopy(p);old['required_mechanics'].remove('dockable-ground')
        with self.assertRaises(ProjectError):validate(old)


    def test_kestrel_cradle_is_opt_in_layout_change(self):
        from mechs import training_pair,cradle_pair
        legacy=training_pair();cradle=cradle_pair()
        self.assertEqual(legacy[0]['socket_offset'],[0,-152,0])
        self.assertEqual(legacy[0]['capture_half_extent'],16)
        self.assertEqual(cradle[0]['socket_offset'],[0,-112,0])
        self.assertEqual(cradle[0]['capture_half_extent'],48)
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','dockable-mechs']
        arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='',mechs=legacy)
        old=encode(p,IMAGE,123);arena['mechs']=cradle;validate(p)
        self.assertNotEqual(encode(p,IMAGE,123),old)
        arena['mechs']=training_pair();self.assertEqual(encode(p,IMAGE,123),old)

    def test_mech_envelope_and_geometry(self):
        import zlib
        from mechs import training_pair
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','dockable-mechs']
        arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='')
        base=encode(p,IMAGE,123);arena['mechs']=training_pair();validate(p)
        data=encode(p,IMAGE,123);self.assertEqual(data[:8],b'SFECPK17')
        size=struct.unpack_from('<I',data,8)[0];self.assertEqual(data[12:12+size],base)
        self.assertEqual(struct.unpack_from('<I',data,len(data)-4)[0],zlib.crc32(data[:-4]))
        arena['mechs'].reverse();self.assertEqual(encode(p,IMAGE,123),data)
        arena['briefing']='DOCK INTO THE MECHS';self.assertEqual(encode(p,IMAGE,123)[12:20],b'SFECPK14')
        for change in (lambda a:a['mechs'][0].update(id=0),lambda a:a['mechs'][0].update(health=True),
                       lambda a:a['mechs'][0]['position'].__setitem__(1,-100),
                       lambda a:a['mechs'][0]['half_extent'].__setitem__(2,31),
                       lambda a:a['mechs'][0]['egress_offset'].__setitem__(1,-160),
                       lambda a:a.update(mechs=[]),lambda a:a['mechs'].append(copy.deepcopy(a['mechs'][0]))):
            bad=copy.deepcopy(p);change(bad['missions'][1])
            with self.assertRaises(ProjectError):validate(bad)
        bad=copy.deepcopy(p);bad['missions'][0]['mechs']=training_pair()
        with self.assertRaises(ProjectError):validate(bad)
        del arena['mechs'];del arena['briefing'];self.assertEqual(encode(p,IMAGE,123),base)

    def test_player_briefing_envelope_and_legacy_payload(self):
        import zlib
        p=routed();base=encode(p,IMAGE,123)
        p['missions'][0]['briefing']='CLEAR THE BLOCKADE\nWork together.'
        packed=encode(p,IMAGE,123)
        self.assertEqual(packed[:8],b'SFECPK14')
        size=struct.unpack_from('<I',packed,8)[0]
        self.assertEqual(packed[12:12+size],base)
        self.assertEqual(struct.unpack_from('<I',packed,len(packed)-4)[0],zlib.crc32(packed[:-4]))
        del p['missions'][0]['briefing'];self.assertEqual(encode(p,IMAGE,123),base)
        p['missions'][0]['brief']='Author notes stay out of runtime packs.'
        self.assertEqual(encode(p,IMAGE,123),base)
        for invalid in ('','  ', 'X'*321,'bad\ttext','bad'+chr(128)):
            p['missions'][0]['briefing']=invalid
            with self.assertRaises(ProjectError):encode(p,IMAGE,123)
        q=fixture();q['missions'][0]['briefing']='No route'
        with self.assertRaisesRegex(ProjectError,'native-route'):validate(q)

    def test_boss_program_versions_features_and_legacy_bytes(self):
        from arena_boss import pulse_sentry
        from interior import training_room
        p=routed();p['players']=[2]
        p['required_mechanics']+=['arena-sentry','arena-boss-program','arena-terrain','arena-interior']
        arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='')
        for terrain,room in ((False,False),(True,False),(False,True),(True,True)):
            arena['terrain']=[16 if terrain else 0]*81
            arena['interior']=training_room() if room else []
            old=encode(p,IMAGE,123)
            arena['boss_program']=pulse_sentry();packed=encode(p,IMAGE,123)
            self.assertEqual(packed[:8],b'SFECPK10')
            self.assertEqual(struct.unpack_from('<I',packed,len(packed)-8)[0],16+4*terrain+8*room)
            self.assertIn(struct.pack('<8I',1,360,16,20,32,0,1,1),packed)
            del arena['boss_program'];self.assertEqual(encode(p,IMAGE,123),old)

    def test_boss_program_validation(self):
        from arena_boss import pulse_sentry
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','arena-boss-program']
        p['missions'][1].update(kind='arena-sentry',start_symbol='',boss_program=pulse_sentry());validate(p)
        for field,value in [('id',0),('id',65536),('health',4097),('health',False),
                            ('windup',0),('windup',121),('recovery',121),('speed',129),
                            ('spread',1),('shots',2),('shots',True),('recovery_only',1),('extra',1)]:
            q=copy.deepcopy(p);q['missions'][1]['boss_program'][0][field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ProjectError):validate(q)
        for program in ([],pulse_sentry()*3,list(reversed(pulse_sentry()))):
            q=copy.deepcopy(p);q['missions'][1]['boss_program']=program
            with self.assertRaises(ProjectError):validate(q)
        for key,value in [('id',1),('health',360),('spread',0)]:
            q=copy.deepcopy(p);q['missions'][1]['boss_program'][1][key]=value
            with self.assertRaises(ProjectError):validate(q)
        q=copy.deepcopy(p);q['required_mechanics'].remove('arena-boss-program')
        with self.assertRaises(ProjectError):validate(q)
        q=copy.deepcopy(p);q['missions'][0]['boss_program']=pulse_sentry()
        with self.assertRaises(ProjectError):validate(q)

    def test_interior_version_canonical_order_and_empty_compatibility(self):
        from interior import training_room
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','arena-interior','arena-terrain']
        arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='')
        old=encode(p,IMAGE,123);arena['interior']=[]
        self.assertEqual(encode(p,IMAGE,123),old)
        arena['interior']=training_room();packed=encode(p,IMAGE,123)
        self.assertEqual(packed[:8],b'SFECPK09')
        self.assertEqual(struct.unpack_from('<I',packed,len(packed)-8)[0],8)
        arena['interior'].reverse();self.assertEqual(encode(p,IMAGE,123),packed)
        # Low terrain keeps the fixed sites clear and enables the independent terrain bit.
        arena['terrain']=[16]*81
        combined=encode(p,IMAGE,123)
        self.assertEqual(struct.unpack_from('<I',combined,len(combined)-8)[0],12)
        arena['interior']=[];terrain=encode(p,IMAGE,123)
        self.assertEqual(terrain[:8],b'SFECPK08')
        del arena['interior'];self.assertEqual(encode(p,IMAGE,123),terrain)

    def test_interior_validation_rejects_invalid_and_obstructed_layouts(self):
        from interior import training_room
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','arena-interior','arena-terrain']
        p['missions'][1].update(kind='arena-sentry',start_symbol='',interior=training_room())
        validate(p)
        for field,value in [('id',0),('id',65536),('id',True),('minimum',[-8193,0,0]),
                            ('minimum',[0,0]),('maximum',[0,0,False]),('maximum',[-700,-600,-1000])]:
            q=copy.deepcopy(p);q['missions'][1]['interior'][0][field]=value
            with self.assertRaises(ProjectError):validate(q)
        for solids in ([training_room()[0]]*2,[dict(id=i+1,minimum=[2000,0,0],maximum=[2001,1,1]) for i in range(33)]):
            q=copy.deepcopy(p);q['missions'][1]['interior']=solids
            with self.assertRaises(ProjectError):validate(q)
        for x,z,r in [(-48,-1400,24),(48,-1400,24),(-192,-1400,24),(192,-1400,24),(0,0,120)]:
            q=copy.deepcopy(p);q['missions'][1]['interior']=[dict(id=1,minimum=[x,-256,z],maximum=[x+1,-255,z+1])]
            with self.assertRaisesRegex(ProjectError,'obstructs'):validate(q)
        q=copy.deepcopy(p);q['missions'][1]['terrain']=[320]*81
        with self.assertRaisesRegex(ProjectError,'obstructs'):validate(q)
        q=copy.deepcopy(p);q['required_mechanics'].remove('arena-interior')
        with self.assertRaisesRegex(ProjectError,'capability'):validate(q)
        q=copy.deepcopy(p);q['missions'][0]['interior']=training_room()
        with self.assertRaisesRegex(ProjectError,'arena mission'):validate(q)

    def test_terrain_capability_bounds_and_version(self):
        p=routed();p['players']=[2];p['required_mechanics']+=['arena-sentry','arena-terrain']
        arena=p['missions'][1];arena.update(kind='arena-sentry',start_symbol='',terrain=[128]*81)
        data=encode(p,IMAGE,123);self.assertEqual(data[:8],b'SFECPK08')
        self.assertEqual(struct.unpack_from('<I',data,len(data)-8)[0],4)
        for values in ([0]*80,[0]*82,[513]*81,[-1]*81,[True]*81,[1.5]*81):
            q=copy.deepcopy(p);q['missions'][1]['terrain']=values
            with self.assertRaises(ProjectError):validate(q)
        q=copy.deepcopy(p);q['required_mechanics'].remove('arena-terrain')
        with self.assertRaisesRegex(ProjectError,'capability'):validate(q)
        q=copy.deepcopy(p);q['missions'][0]['terrain']=[0]*81
        with self.assertRaisesRegex(ProjectError,'arena mission'):validate(q)
        arena['terrain']=[0]*81
        flat=encode(p,IMAGE,123);self.assertEqual(flat[:8],b'SFECPK07')
        del arena['terrain'];self.assertEqual(encode(p,IMAGE,123),flat)

    def test_pack_version4_carries_routes_without_dialogue(self):
        p=routed();data=encode(p,IMAGE,123)
        self.assertEqual(data[:8],b'SFECPK04')
        self.assertIn(b'LEVEL1_2',data)
        self.assertIn(b'second',data)
        p['missions'].reverse();data=encode(p,IMAGE,123)
        at=32
        strings=[]
        for _ in range(3):
            size=struct.unpack_from('<I',data,at)[0];at+=4
            strings.append(data[at:at+size]);at+=size
        self.assertEqual(strings[2],b'LEVEL1_1')
        self.assertEqual(struct.unpack_from('<IIIII',data,at),(0,0,1,1,2))

    def test_all_mission_symbols_are_checked_by_library_compilation(self):
        p=routed()
        with self.assertRaisesRegex(ProjectError,"second.*missing or ambiguous"):
            encode(p,IMAGE,123,{"LEVEL1_1":[0x8000]})
        self.assertEqual(encode(p,IMAGE,123,{"LEVEL1_1":[0x8000],"LEVEL1_2":[0x9000]})[:8],b"SFECPK04")

    def test_declared_player_counts_are_retained(self):
        for players,mask in [([1],1),([2],2),([1,2],3)]:
            p=routed();p['players']=players
            data=encode(p,IMAGE,123)
            self.assertEqual(struct.unpack_from('<I',data,28)[0],mask)

    def test_native_branch_with_escape_and_bad_outcomes(self):
        p=routed();p['missions'][0]['exits']['native-11']=None
        p['missions'][1]['exits']['native-2']='stage';validate(p)
        for bad in ['alternate','native-8','native-9','native-10','native-17','native-01']:
            q=copy.deepcopy(p);q['missions'][0]['exits'][bad]=None
            with self.assertRaisesRegex(ProjectError,'supported native-N'):validate(q)
        del p['missions'][0]['exits']['clear']
        with self.assertRaisesRegex(ProjectError,'need clear'):validate(p)

    def test_missing_route_capability_is_not_silently_ignored(self):
        p=routed();p['required_mechanics'].remove('native-route')
        with self.assertRaisesRegex(ProjectError,'require native-route'):encode(p,IMAGE,123)
        p=routed();p['missions'][1]['exits']={'clear':'stage'}
        with self.assertRaisesRegex(ProjectError,'without a reachable ending'):validate(p)
        p=routed();p['missions'][0]['exits']={'clear':None}
        with self.assertRaisesRegex(ProjectError,'unreachable'):validate(p)

if __name__=='__main__':unittest.main()
