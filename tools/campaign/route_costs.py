"""Bounds on selected boss costs over declared routes in a validated project."""


def boss_route_costs(project, selections):
    """Count costs per visit, including loops; do not infer native difficulty.

    All missions must be reachable and have an ending (project.validate).
    Declared exits include fallbacks and may not all be attainable in gameplay.
    Bounds therefore describe the authored graph, not verified player routes.
    """
    missions = {m['id']: m for m in project['missions']}
    costs = {s['mission']: s['cost'] for s in selections}
    minimum = {None: 0}
    maximum = {None: 0}
    # After N passes every simple ending path is represented. Nonnegative costs
    # make a simple path sufficient for the minimum. An improvement at N+1
    # proves a positive-cost cycle, reachable from entry and able to finish.
    for _ in range(len(missions)):
        next_minimum = dict(minimum)
        next_maximum = dict(maximum)
        for mid, mission in missions.items():
            targets = mission['exits'].values()
            low = [minimum[t] for t in targets if t in minimum]
            high = [maximum[t] for t in targets if t in maximum]
            if low: next_minimum[mid] = costs.get(mid, 0) + min(low)
            if high: next_maximum[mid] = costs.get(mid, 0) + max(high)
        minimum, maximum = next_minimum, next_maximum
    unbounded = any(costs.get(mid, 0) + max(maximum[t] for t in mission['exits'].values()) > maximum[mid]
                    for mid, mission in missions.items())
    return dict(minimum=minimum[project['entry']],
                maximum=None if unbounded else maximum[project['entry']],
                unbounded=unbounded,
                unpriced_arena_missions=sorted(mid for mid, mission in missions.items()
                    if mission.get('kind') == 'arena-sentry' and mid not in costs),
                scope='Selected boss costs per mission visit over declared exits, including clear fallbacks. '
                      'Other combat is unpriced; these are not measured difficulty or gameplay reachability bounds.')
