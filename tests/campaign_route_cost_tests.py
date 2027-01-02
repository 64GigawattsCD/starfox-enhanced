"""Route cost bounds include branch choices and repeated encounter visits."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'campaign'))
from route_costs import boss_route_costs


def analyze(graph, costs, arenas=()):
    project=dict(entry='start',missions=[dict(id=mid,exits=dict(enumerate(targets)),
                 kind='arena-sentry' if mid in arenas else 'native') for mid,targets in graph.items()])
    return boss_route_costs(project,[dict(mission=mid,cost=cost) for mid,cost in costs.items()])


class RouteCostTests(unittest.TestCase):
    def test_branches_count_only_visited_assignments(self):
        result=analyze(dict(start=['a','b'],a=['final'],b=['final'],final=[None]),
                       dict(a=1,b=5,final=6))
        self.assertEqual((result['minimum'],result['maximum'],result['unbounded']),(7,11,False))

    def test_repeatable_boss_is_unbounded_despite_finite_assignment_cost(self):
        result=analyze(dict(start=['boss',None],boss=['start']),dict(boss=6))
        self.assertEqual(result['minimum'],0)
        self.assertIsNone(result['maximum']);self.assertTrue(result['unbounded'])

    def test_zero_cost_loop_does_not_make_selected_cost_unbounded(self):
        result=analyze(dict(start=['loop'],loop=['start','boss'],boss=[None]),dict(boss=3))
        self.assertEqual((result['minimum'],result['maximum'],result['unbounded']),(3,3,False))

    def test_entry_boss_and_unpriced_arena_are_explicit(self):
        result=analyze(dict(start=['unknown'],unknown=[None]),dict(start=5),['start','unknown'])
        self.assertEqual((result['minimum'],result['maximum']),(5,5))
        self.assertEqual(result['unpriced_arena_missions'],['unknown'])

    def test_maximum_length_chain_and_order_independence(self):
        nodes=['start']+['m'+str(i) for i in range(255)]
        graph={mid:[nodes[i+1] if i+1<len(nodes) else None] for i,mid in enumerate(nodes)}
        costs={mid:1 for mid in nodes}
        result=analyze(graph,costs)
        self.assertEqual((result['minimum'],result['maximum']),(256,256))
        self.assertEqual(result,analyze(dict(reversed(list(graph.items()))),costs))

    def test_dag_bounds_match_exhaustive_routes(self):
        # Every forward-edge subset on four nodes with a guaranteed chain.
        nodes=['start','a','b','c'];optional=[(0,2),(0,3),(1,3)]
        costs=dict(start=2,a=6,b=1,c=3)
        for bits in range(8):
            graph={mid:[nodes[i+1] if i<3 else None] for i,mid in enumerate(nodes)}
            for bit,(a,b) in enumerate(optional):
                if bits & (1<<bit):graph[nodes[a]].append(nodes[b])
            def routes(mid):
                if mid is None:return [0]
                return [costs[mid]+v for target in graph[mid] for v in routes(target)]
            expected=routes('start');result=analyze(graph,costs)
            self.assertEqual((result['minimum'],result['maximum']),(min(expected),max(expected)))


if __name__=='__main__':unittest.main()
