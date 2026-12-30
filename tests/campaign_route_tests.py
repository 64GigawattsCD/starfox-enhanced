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
