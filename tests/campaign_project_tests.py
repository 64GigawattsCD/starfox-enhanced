"""Asset-free adversarial and round-trip checks for campaign authoring."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "campaign"))
import project

IMAGE = bytes.fromhex("7080fc02034107aabbcc")
def fixture():
    return {"format_version": 1, "id": "fixture", "title": "Authored fixture", "revision": 1,
            "base": {"experience": "ex", "manifest": 123, "crc32": zlib.crc32(IMAGE), "size": len(IMAGE)},
            "required_mechanics": ["native-map", "ex-two-player"], "players": [1, 2], "entry": "stage",
            "missions": [{"id": "stage", "start_symbol": "LEVEL1_1", "exits": {"clear": None},
                          "records": [{"id": "actor-1", "offset": 0, "source": IMAGE[:7].hex(),
                                       "fields": [{"id": "x", "offset": 2, "width": 1, "signed": True,
                                                   "scale": 4, "value": -16}]},
                                      {"id": "opaque-1", "offset": 7, "source": IMAGE[7:].hex(), "fields": []}]}]}

class CampaignProjectTests(unittest.TestCase):
    def test_mission_briefs_validate_preserve_and_do_not_change_pack(self):
        from compile import encode
        from variation import generate
        from mission_briefs import campaign_briefs
        p=fixture();legacy=encode(p,IMAGE,123)
        p['missions'][0]['brief']=campaign_briefs(p['missions'])['stage']
        project.validate(p);self.assertEqual(encode(p,IMAGE,123),legacy)
        generated,report=generate(p,'review-copy',7,dict(placement_radius=1,wait_percent=0,route_exits=False))
        self.assertEqual(generated['missions'][0]['brief'],p['missions'][0]['brief'])
        for value in ('','   ','x'*1001,'bad\0text','bad\x1btext',[],None):
            p['missions'][0]['brief']=value
            with self.assertRaises(project.ProjectError):project.validate(p)
    def test_lock_on_capability_format_and_legacy_bytes(self):
        from compile import encode
        p=fixture();p['players']=[2];p['required_mechanics']+=['native-route','arena-sentry']
        p['missions'][0].update(kind='arena-sentry',start_symbol='',records=[])
        legacy=encode(p,IMAGE,123);p['missions'][0]['lock_on']=False
        self.assertEqual(encode(p,IMAGE,123),legacy)
        p['missions'][0]['lock_on']=True
        with self.assertRaises(project.ProjectError):project.validate(p)
        p['required_mechanics'].append('arena-lock-on');project.validate(p)
        self.assertEqual(encode(p,IMAGE,123)[:8],b'SFECPK13')
        for value in (1,0,None,'true'):
            bad=copy.deepcopy(p);bad['missions'][0]['lock_on']=value
            with self.assertRaises(project.ProjectError):project.validate(bad)
        native=fixture();native['missions'][0]['lock_on']=False
        with self.assertRaises(project.ProjectError):project.validate(native)
    def test_arena_mission_contract_and_version7(self):
        from compile import encode
        p=fixture()
        p['players']=[2]
        p['required_mechanics'] += ['native-route','arena-sentry']
        p['missions'][0].update(kind='arena-sentry',start_symbol='',records=[])
        project.validate(p)
        data=encode(p,IMAGE,123,{'LEVEL1_1':[0x8000]})
        self.assertEqual(data[:8],b'SFECPK07')
        for key,value in [('kind','walker'),('start_symbol','LEVEL1_1'),('exits',{'native-1':None}),('exits',None),
                          ('records',fixture()['missions'][0]['records'])]:
            bad=copy.deepcopy(p);bad['missions'][0][key]=value
            with self.subTest(key=key,value=value),self.assertRaises(project.ProjectError):project.validate(bad)
        for players in ([1],[1,2]):
            bad=copy.deepcopy(p);bad['players']=players
            with self.assertRaises(project.ProjectError):project.validate(bad)
        bad=copy.deepcopy(p);bad['required_mechanics'].remove('arena-sentry')
        with self.assertRaises(project.ProjectError):project.validate(bad)
        native=fixture()
        self.assertEqual(encode(native,IMAGE,123,{'LEVEL1_1':[0x8000]})[:8],b'SFECPK04')

    def test_noop_and_single_coordinate_preserve_opaque_bytes(self):
        p = fixture()
        project.verify_base(p, IMAGE, 123)
        self.assertEqual(project.compile_patches(p), [])
        p["missions"][0]["records"][0]["fields"][0]["value"] = 20
        patches = project.compile_patches(p)
        self.assertEqual(patches, [{"offset": 2, "expected": "fc", "replacement": "05"}])
        changed = bytearray(IMAGE)
        for patch in patches:
            at = patch["offset"]
            expected = bytes.fromhex(patch["expected"])
            self.assertEqual(changed[at:at+len(expected)], expected)
            changed[at:at+len(expected)] = bytes.fromhex(patch["replacement"])
        self.assertEqual(changed[:2], IMAGE[:2])
        self.assertEqual(changed[3:], IMAGE[3:])

    def test_wrong_base_and_forged_source_fail(self):
        for image, manifest in [(IMAGE, 124), (IMAGE[:-1], 123), (b"x" + IMAGE[1:], 123)]:
            with self.subTest(image=image, manifest=manifest), self.assertRaises(project.ProjectError):
                project.verify_base(fixture(), image, manifest)
        p = fixture()
        p["missions"][0]["records"][1]["source"] = "ffffff"
        with self.assertRaisesRegex(project.ProjectError, "imported source"):
            project.verify_base(p, IMAGE, 123)

    def test_graph_accepts_branch_and_cycle_with_exit(self):
        p = fixture()
        second = copy.deepcopy(p["missions"][0])
        second.update(id="branch", records=[], exits={"retry": "stage", "finish": None})
        p["missions"][0]["exits"] = {"normal": None, "alternate": "branch"}
        p["missions"].append(second)
        project.validate(p)
        p["missions"][0]["exits"] = {"normal": None}
        with self.assertRaisesRegex(project.ProjectError, "unreachable"):
            project.validate(p)
        p["missions"][0]["exits"] = {"alternate": "branch"}
        second["exits"] = {"retry": "stage"}
        with self.assertRaisesRegex(project.ProjectError, "without a reachable ending"):
            project.validate(p)
        second["exits"] = {"finish": "missing"}
        with self.assertRaisesRegex(project.ProjectError, "unknown mission"):
            project.validate(p)

    def test_reject_unsupported_dependency_and_player_adapter(self):
        p = fixture()
        p["required_mechanics"].append("walker")
        with self.assertRaisesRegex(project.ProjectError, "adapter unavailable"):
            project.validate(p)
        p = fixture()
        p["required_mechanics"] = ["native-map"]
        with self.assertRaisesRegex(project.ProjectError, "two players require"):
            project.validate(p)

    def test_bomb_adapter_requires_ex_and_companion_compilation(self):
        p=fixture()
        p['required_mechanics'].append('ex-bomb-collector')
        project.validate(p)
        with self.assertRaisesRegex(project.ProjectError,'existing asset companion'):
            project.compile_patches(p)
        p['base']['experience']='original'
        p['players']=[1]
        p['required_mechanics'].remove('ex-two-player')
        with self.assertRaisesRegex(project.ProjectError,'adapter unavailable: ex-bomb-collector'):
            project.validate(p)

    def test_bomb_adapter_rejects_unreviewed_code_and_bindings(self):
        import pickups
        from native import offset
        image=bytearray(0xa0000)
        at=offset(pickups.START,len(image))
        image[at:at+len(pickups.EXPECTED)]=pickups.EXPECTED
        p=fixture()
        p['base'].update(manifest=pickups.MANIFEST,crc32=pickups.CRC32)
        symbols={'ITEM5_STRAT':[0x13bdfb],'FIND_OBJECT_L':[0x0fea47],
                 'ALLST':[0x152a],'FOBJ':[0x17b9],
                 'PLAYERTWO1':[0xb3c4],'PLAYER2SHPARWING':[0xcbc0]}
        before=bytes(image)
        patches,span=pickups.patches(p,image,symbols)
        self.assertEqual(bytes(image),before)
        self.assertEqual(span,(at,at+50))
        self.assertEqual(len(bytes.fromhex(patches[0]['replacement'])),50)
        image[at+20]^=1
        with self.assertRaisesRegex(project.ProjectError,'instructions differ'):
            pickups.patches(p,image,symbols)
        for name in symbols:
            bad=copy.deepcopy(symbols)
            bad[name]=[]
            with self.subTest(symbol=name),self.assertRaises(project.ProjectError):
                pickups.patches(p,before,bad)
        bad=copy.deepcopy(symbols)
        bad['FOBJ'].append(1)
        with self.assertRaisesRegex(project.ProjectError,'unexpected FOBJ'):
            pickups.patches(p,before,bad)
        p['base']['crc32']^=1
        with self.assertRaisesRegex(project.ProjectError,'unsupported EX layout'):
            pickups.patches(p,before,symbols)

    def test_upgrade_adapters_require_ex_and_companion(self):
        for mechanic in ('ex-laser-collector','ex-wireframe-collector','ex-player-pickups'):
            p=fixture();p['required_mechanics'].append(mechanic)
            project.validate(p)
            with self.assertRaisesRegex(project.ProjectError,'existing asset companion'):
                project.compile_patches(p)
            p['base']['experience']='original';p['players']=[1]
            p['required_mechanics'].remove('ex-two-player')
            with self.assertRaisesRegex(project.ProjectError,'adapter unavailable: '+mechanic):
                project.validate(p)

    def test_upgrade_adapters_reject_changed_sites_and_bindings(self):
        import pickups
        from native import offset
        for mechanic,(name,strategy,sites) in pickups.UPGRADES.items():
            p=fixture();p['base'].update(manifest=pickups.MANIFEST,crc32=pickups.CRC32)
            symbols={name:[strategy],'FIND_OBJECT_L':[0x0fea47],'ALLST':[0x152a],
                     'FOBJ':[0x17b9],'PLAYERTWO1':[0xb3c4],'PLAYER2SHPARWING':[0xcbc0]}
            image=bytearray(0xa0000)
            for start,failure in sites:
                expected=bytearray(pickups.EXPECTED)
                expected[27:30]=failure.to_bytes(3,'little')
                expected[47:50]=failure.to_bytes(3,'little')
                at=offset(start,len(image));image[at:at+50]=expected
            before=bytes(image)
            patches=pickups.upgrade_patches(p,image,symbols,mechanic)
            self.assertEqual(image,before)
            self.assertEqual(len(patches),1 if mechanic=='ex-laser-collector' else 2)
            for (authored,span),(start,failure) in zip(patches,sites):
                at=offset(start,len(image));self.assertEqual(span,(at,at+50))
                replacement=bytes.fromhex(authored[0]['replacement'])
                self.assertEqual(len(replacement),50)
                self.assertEqual(replacement[-8:],bytes.fromhex('e220d0045c')+failure.to_bytes(3,'little'))
                changed=bytearray(before);changed[at+20]^=1
                with self.assertRaisesRegex(project.ProjectError,'instructions differ'):
                    pickups.upgrade_patches(p,changed,symbols,mechanic)
            for key in symbols:
                bad=copy.deepcopy(symbols);bad[key]=[]
                with self.subTest(mechanic=mechanic,symbol=key),self.assertRaises(project.ProjectError):
                    pickups.upgrade_patches(p,before,bad,mechanic)
            with self.assertRaisesRegex(project.ProjectError,'symbols are required'):
                pickups.upgrade_patches(p,before,None,mechanic)
            p['base']['crc32']^=1
            with self.assertRaisesRegex(project.ProjectError,'unsupported EX layout'):
                pickups.upgrade_patches(p,before,symbols,mechanic)

    def test_identity_pickup_adapter_checks_full_native_layout(self):
        import pickups
        from native import offset
        p=fixture();p['base'].update(manifest=pickups.MANIFEST,crc32=pickups.CRC32)
        image=bytearray(0xa0000)
        symbols={'ITEM5_STRAT':[0x13bdfb],'FIND_OBJECT_L':[0x0fea47],'ALLST':[0x152a],
                 'FOBJ':[0x17b9],'PLAYERTWO1':[0xb3c4],'PLAYER2SHPARWING':[0xcbc0],
                 'PLAYPTTWO':[0x1d0d],'_NEXT':[0],'AL_STRATPTR':[22],'TWOPLAYER_STRAT':[0x13e516]}
        sites=[(pickups.START,0x13c07a)]
        for name,strategy,upgrades in pickups.UPGRADES.values():
            symbols[name]=[strategy];sites.extend(upgrades)
        for start,failure in sites:
            expected=bytearray(pickups.EXPECTED)
            expected[27:30]=failure.to_bytes(3,'little');expected[47:50]=failure.to_bytes(3,'little')
            at=offset(start,len(image));image[at:at+50]=expected
        before=bytes(image)
        compiled=pickups.player_patches(p,image,symbols)
        self.assertEqual(image,before);self.assertEqual(len(compiled),4)
        for (authored,span),(start,failure) in zip(compiled,sites):
            self.assertEqual(span,(offset(start,len(image)),offset(start,len(image))+50))
            replacement=bytes.fromhex(authored[0]['replacement'])
            self.assertEqual(len(replacement),50)
            self.assertEqual(replacement[-4:],bytes([0x5c])+failure.to_bytes(3,'little'))
        for name in ('PLAYPTTWO','ALLST','_NEXT','AL_STRATPTR','TWOPLAYER_STRAT'):
            for values in ([],[symbols[name][0]^1],symbols[name]+[1]):
                bad=copy.deepcopy(symbols);bad[name]=values
                with self.subTest(symbol=name,values=values),self.assertRaises(project.ProjectError):
                    pickups.player_patches(p,before,bad)

    def test_field_bounds_alignment_overlap_and_types(self):
        for changes in [{"value": 513}, {"value": -516}, {"value": 3}, {"value": True},
                        {"width": 4}, {"offset": 6, "width": 2}, {"scale": 0}, {"signed": 1}]:
            p = fixture()
            p["missions"][0]["records"][0]["fields"][0].update(changes)
            with self.subTest(changes=changes), self.assertRaises(project.ProjectError):
                project.validate(p)
        p = fixture()
        fields = p["missions"][0]["records"][0]["fields"]
        fields.append(dict(fields[0], id="y"))
        with self.assertRaisesRegex(project.ProjectError, "overlaps"):
            project.validate(p)

    def test_duplicate_ids_and_overlapping_source(self):
        p = fixture()
        p["missions"].append(copy.deepcopy(p["missions"][0]))
        with self.assertRaisesRegex(project.ProjectError, "duplicate mission"):
            project.validate(p)
        p = fixture()
        p["missions"][0]["records"][1]["offset"] = 6
        with self.assertRaisesRegex(project.ProjectError, "source overlaps"):
            project.validate(p)

    def test_load_rejects_duplicate_keys_and_future_versions(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "project.json"
            path.write_text(json.dumps(fixture()), encoding="utf-8")
            self.assertEqual(project.load(path), fixture())
            path.write_text('{"id": "first", "id": "second"}', encoding="utf-8")
            with self.assertRaisesRegex(project.ProjectError, "duplicate JSON key"):
                project.load(path)
        p = fixture()
        p["format_version"] = 2
        with self.assertRaisesRegex(project.ProjectError, "unsupported project version"):
            project.validate(p)

    def test_save_identity_cannot_escape_directory(self):
        for bad in ["../other", "A", "con/", "x:y", "", "a"*65]:
            p = fixture()
            p["id"] = bad
            with self.subTest(bad=bad), self.assertRaises(project.ProjectError):
                project.validate(p)

if __name__ == "__main__":
    unittest.main()
