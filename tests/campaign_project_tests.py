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
