"""Reviewed native supply bindings and authoring dependencies."""
from project import require

BINDINGS={'bomb':('ITEM_5','ITEM5_ISTRAT'), 'laser':('ITEM_7','ITEM7_ISTRAT'),
          'wireframe':('ITEM_6','ITEM6_ISTRAT')}
KINDS=tuple(BINDINGS)+('none',)

def require_adapter(mechanics,kind,path):
    if kind in ('laser','wireframe'):
        require('ex-player-pickups' in mechanics,path,'typed upgrades require ex-player-pickups')
    else:
        require(any(m in mechanics for m in ('ex-bomb-collector','ex-player-pickups')),path,
                'typed pickups require ex-bomb-collector or ex-player-pickups')

def dependencies(mechanics,programs,pools=()):
    result=list(mechanics)
    kinds=[c.get('kind') for p in programs if isinstance(p,dict)
           for c in p.get('commands',[]) if isinstance(c,dict) and c.get('op')=='spawn-pickup']
    for pool in pools:
        if isinstance(pool,dict) and isinstance(pool.get('kinds',[]),list):kinds+=pool.get('kinds',[])
    if any(k in ('laser','wireframe') for k in kinds):
        if 'ex-player-pickups' not in result:result.append('ex-player-pickups')
    elif kinds and not any(m in result for m in ('ex-bomb-collector','ex-player-pickups')):
        result.append('ex-bomb-collector')
    return result
