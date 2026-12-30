"""Bounded placement opportunities for reviewed native supplies."""
from project import obj,array,ident,integer,require

def validate_pools(project):
    pools=project.get('supply_pools',[])
    array(pools,'supply_pools',128)
    encounters={p['id']:p for p in project.get('map_programs',[])}
    ids=set();bound=set()
    for pool in pools:
        obj(pool,'id min_count max_count targets'+(' kinds' if isinstance(pool,dict) and 'kinds' in pool else ''),'supply pool')
        if 'kinds' in pool:
            from supplies import BINDINGS, require_adapter
            array(pool['kinds'],'supply pool.kinds',len(BINDINGS))
            require(pool['kinds'] and all(type(k) is str and k in BINDINGS for k in pool['kinds']),
                    'supply pool.kinds','choose bomb, laser or wireframe')
            require(len(set(pool['kinds']))==len(pool['kinds']),'supply pool.kinds','duplicate supply kind')
            for kind in pool['kinds']:require_adapter(project['required_mechanics'],kind,'supply pool.kinds')
        ident(pool['id'],'supply pool.id')
        require(pool['id'] not in ids,pool['id'],'duplicate supply pool ID');ids.add(pool['id'])
        array(pool['targets'],pool['id']+'.targets',512)
        require(pool['targets'],pool['id'],'pool has no supply slots')
        integer(pool['min_count'],0,len(pool['targets']),pool['id']+'.min_count')
        integer(pool['max_count'],pool['min_count'],len(pool['targets']),pool['id']+'.max_count')
        for target in pool['targets']:
            obj(target,'encounter actor',pool['id']+'.target')
            ident(target['encounter'],pool['id']+'.encounter');ident(target['actor'],pool['id']+'.actor')
            key=(target['encounter'],target['actor'])
            require(key not in bound,pool['id'],'supply slot is assigned more than once');bound.add(key)
            require(target['encounter'] in encounters,pool['id'],'unknown target encounter')
            commands={c['id']:c for c in encounters[target['encounter']]['commands']}
            require(target['actor'] in commands,pool['id'],'unknown target supply slot')
            require(commands[target['actor']]['op']=='spawn-pickup',pool['id'],'target must be a typed supply slot')
    return pools
