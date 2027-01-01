"""Explicit arena boss alternatives and conservative authored selection budgets."""
import copy
from project import array,ident,integer,obj,require
from arena_boss import validate_program,validate_program_layout,pulse_sentry


def validate_pools(project):
    pools=project.get('boss_pools',[])
    array(pools,'boss_pools',128)
    missions={m['id']:m for m in project['missions']}
    ids=set();bound=set()
    for pool in pools:
        obj(pool,'id targets variants max_cost','boss pool');ident(pool['id'],'boss pool.id')
        at=pool['id']
        require(at not in ids,at,'duplicate boss pool ID');ids.add(at)
        integer(pool['max_cost'],1,256000,at+'.max_cost')
        array(pool['variants'],at+'.variants',32)
        require(len(pool['variants'])>=2,at,'provide at least two boss variants')
        variants=set()
        for variant in pool['variants']:
            obj(variant,'id cost program',at+'.variant');ident(variant['id'],at+'.variant.id')
            require(variant['id'] not in variants,at,'duplicate variant ID');variants.add(variant['id'])
            integer(variant['cost'],1,1000,at+'.cost')
            if variant['program'] is not None:
                require('arena-boss-program' in project['required_mechanics'],at,'program variants require arena-boss-program')
                validate_program(variant['program'],at+'.'+variant['id'])
        array(pool['targets'],at+'.targets',256)
        require(pool['targets'],at,'pool has no target missions')
        for mid in pool['targets']:
            ident(mid,at+'.target')
            require(mid not in bound,at,'mission is assigned to more than one pool target');bound.add(mid)
            require(mid in missions and missions[mid].get('kind')=='arena-sentry',at,'target must be an arena mission')
            for variant in pool['variants']:
                if variant['program'] is not None:validate_program_layout(variant['program'],missions[mid],at+'.'+variant['id'])
        require(min(v['cost'] for v in pool['variants'])*len(pool['targets'])<=pool['max_cost'],
                at,'cost budget cannot fill all target missions')
    return pools


def select(project,seed,draw,changes):
    pools=validate_pools(project)
    require(pools,'generation.options.boss_choices','define boss_pools before enabling boss choices')
    missions={m['id']:m for m in project['missions']}
    selections=[];budgets=[]
    for pool in sorted(pools,key=lambda p:p['id']):
        variants=sorted(pool['variants'],key=lambda v:v['id'])
        targets=sorted(pool['targets']);remaining=pool['max_cost']
        minimum=min(v['cost'] for v in variants)
        for index,mid in enumerate(targets):
            reserve=minimum*(len(targets)-index-1)
            eligible=[v for v in variants if v['cost']+reserve<=remaining]
            variant=eligible[draw(seed,['boss-pool',pool['id'],mid],0,len(eligible)-1)]
            remaining-=variant['cost'];mission=missions[mid]
            old=copy.deepcopy(mission.get('boss_program'));program=copy.deepcopy(variant['program'])
            if program is None:mission.pop('boss_program',None)
            else:mission['boss_program']=program
            if old!=program:changes.append(dict(target=['missions',mid],field='boss_program',before=old,after=program))
            selections.append(dict(pool=pool['id'],mission=mid,variant=variant['id'],cost=variant['cost']))
        budgets.append(dict(pool=pool['id'],maximum=pool['max_cost'],used=pool['max_cost']-remaining,targets=len(targets)))
    return selections,budgets


def sentry_pool(targets,max_cost,patrol=False,shields=False):
    result=dict(id='sentry-choices',targets=list(targets),max_cost=max_cost,variants=[
        dict(id='default',cost=1,program=None),dict(id='pulse',cost=3,program=pulse_sentry())])

    if patrol:
        from arena_boss import patrol_sentry
        result['variants'].append(dict(id='patrol',cost=5,program=patrol_sentry()))
    if shields:
        from arena_boss import shield_sentry
        result['variants'].append(dict(id='shields',cost=6,program=shield_sentry()))
    return result
