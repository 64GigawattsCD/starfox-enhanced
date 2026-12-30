"""Explicit model/behavior combinations eligible for seeded enemy selection."""
from project import obj,array,ident,integer,require,SYMBOL

def validate_pools(project):
    pools=project.get('enemy_pools',[])
    array(pools,'enemy_pools',128)
    encounters={p['id']:p for p in project.get('map_programs',[])}
    signaled={p['target'] for p in project.get('programs',[]) if p.get('defeat_signal')}
    ids=set();bound=set()
    for pool in pools:
        budgeted=type(pool) is dict and 'max_cost' in pool
        obj(pool,'id op variants targets'+(' max_cost' if budgeted else ''),'enemy pool');ident(pool['id'],'enemy pool.id')
        if budgeted:integer(pool['max_cost'],1,512000,pool['id']+'.max_cost')
        require(pool['id'] not in ids,pool['id'],'duplicate enemy pool ID');ids.add(pool['id'])
        require(pool['op'] in ('spawn-native','spawn-path'),pool['id'],'enemy pools support ordinary native/path spawns only')
        array(pool['variants'],pool['id']+'.variants',32)
        require(len(pool['variants'])>=2,pool['id'],'provide at least two complete enemy variants')
        variants=set()
        fields='shape strategy' if pool['op']=='spawn-native' else 'shape path health damage'
        for variant in pool['variants']:
            obj(variant,'id '+fields+(' cost' if budgeted else ''),pool['id']+'.variant');ident(variant['id'],pool['id']+'.variant.id')
            if budgeted:integer(variant['cost'],1,1000,pool['id']+'.variant.cost')
            require(variant['id'] not in variants,pool['id'],'duplicate variant ID');variants.add(variant['id'])
            for key in ('shape','strategy' if pool['op']=='spawn-native' else 'path'):
                require(type(variant[key]) is str and SYMBOL.fullmatch(variant[key]),pool['id'],'invalid '+key+' symbol')
            if pool['op']=='spawn-native':
                require(not variant['strategy'].startswith('BOSS'),pool['id'],'boss strategies cannot be ordinary enemy variants')
            else:
                require(variant['path'].startswith('PATH_') and variant['path'] not in signaled,
                        pool['id'],'enemy variant needs an ordinary non-signaled path')
                integer(variant['health'],1,127,pool['id']+'.health')
                integer(variant['damage'],0,255,pool['id']+'.damage')
        array(pool['targets'],pool['id']+'.targets',512)
        require(pool['targets'],pool['id'],'pool has no target actors')
        if budgeted:
            require(min(v['cost'] for v in pool['variants'])*len(pool['targets'])<=pool['max_cost'],
                    pool['id'],'cost budget cannot fill all target actors; raise max_cost or add a cheaper variant')
        for target in pool['targets']:
            obj(target,'encounter actor',pool['id']+'.target')
            ident(target['encounter'],pool['id']+'.encounter');ident(target['actor'],pool['id']+'.actor')
            key=(target['encounter'],target['actor'])
            require(key not in bound,pool['id'],'actor is assigned to more than one pool target');bound.add(key)
            require(target['encounter'] in encounters,pool['id'],'unknown target encounter')
            commands={c['id']:c for c in encounters[target['encounter']]['commands']}
            require(target['actor'] in commands,pool['id'],'unknown target actor')
            actor=commands[target['actor']]
            require(actor['op']==pool['op'],pool['id'],'target must match the ordinary spawn type')
            require(not actor.get('strategy','').startswith('BOSS'),pool['id'],'boss objectives cannot be enemy pool targets')
    return pools
