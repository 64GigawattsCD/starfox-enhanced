"""Seeded relay authoring keeps every encounter and its reviewed constraints."""
import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from campaign_project_tests import fixture
from relay_example import extend_source,LAYERS
from variation import generate
from project import validate


class RelayTests(unittest.TestCase):
    def test_seeded_route_geometry_pools_and_source_isolation(self):
        source=fixture();source['players']=[2]
        source['required_mechanics']+=['native-route','arena-sentry','arena-boss-program']
        source['missions'][0]['exits']={'clear':'return-flight','native-11':'return-flight','native-12':'city-return'}
        for mid in ('return-flight','city-return'):
            source['missions'].append(dict(id=mid,start_symbol='LEVEL2_1',exits={'clear':'finale'},records=[]))
        source['missions'].append(dict(id='finale',kind='arena-sentry',start_symbol='',exits={'clear':None},records=[]))
        before=copy.deepcopy(source);relay=extend_source(source);validate(relay)
        self.assertEqual(source,before)
        briefed=extend_source(source,True);validate(briefed)
        self.assertEqual(source,before)
        self.assertEqual({m['id'] for m in briefed['missions'] if m.get('briefing')},{m['id'] for m in relay['missions']})
        for mission in briefed['missions']:
            self.assertLessEqual(len(mission['briefing']),320)
            self.assertTrue(mission['briefing'].isascii())
            del mission['briefing']
        self.assertEqual(briefed,relay)

        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,
                     campaign_layers=LAYERS+[['ridge'],['core']])
        seen=set()
        for seed in range(32):
            generated,report=generate(relay,'test-relay',seed,options);validate(generated)
            self.assertEqual((generated,report),generate(relay,'test-relay',seed,options))
            choices=report['boss_selections'];seen.add(tuple(c['variant'] for c in choices))
            self.assertEqual(len(choices),3)
            self.assertEqual(report['campaign_route']['missions_per_route'],5)
            cost=sum(c['cost'] for c in choices)
            self.assertEqual((report['boss_route_costs']['minimum'],report['boss_route_costs']['maximum']),(cost,cost))
            self.assertTrue(9<=cost<=14)
            missions={m['id']:m for m in generated['missions']}
            self.assertEqual(len(missions['finale']['interior']),9)
            self.assertEqual(len(missions['ridge']['terrain']),81)
            self.assertEqual(missions['core']['exits'],{'clear':None})
        self.assertEqual(len(seen),8)


if __name__=='__main__':unittest.main()
