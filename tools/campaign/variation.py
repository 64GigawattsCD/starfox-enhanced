"""Reproducible offline variations of authored encounters; no asset access."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
from project import require, obj, integer, ident, validate, load

GENERATOR='native-variation'
VERSION=1

def validate_options(options, version=1):
    require(type(options) is dict,'generation.options','expected object')
    obj(options,'placement_radius wait_percent route_exits'+(' enemy_choices' if version>=2 else '')
        +(' supply_choices' if version>=4 else '')
        +(' campaign_layers' if version==6 or (version>=7 and 'campaign_layers' in options) else '')
        +(' boss_choices' if version>=7 else '')+(' boss_route_budget' if version>=8 else ''),'generation.options')
    integer(options['placement_radius'],0,512,'generation.options.placement_radius')
    integer(options['wait_percent'],0,50,'generation.options.wait_percent')
    require(type(options['route_exits']) is bool,'generation.options.route_exits','expected boolean')
    if version>=2:require(type(options['enemy_choices']) is bool,'generation.options.enemy_choices','expected boolean')
    if version>=4:require(type(options['supply_choices']) is bool,'generation.options.supply_choices','expected boolean')
    if version>=7:require(type(options['boss_choices']) is bool,'generation.options.boss_choices','expected boolean')
    if version>=8:
        integer(options['boss_route_budget'],1,256000,'generation.options.boss_route_budget')
        require(options['boss_choices'],'generation.options.boss_route_budget','enable boss choices for a route budget')
    if version>=6 and 'campaign_layers' in options:
        from campaign_routes import validate_layers
        validate_layers(options['campaign_layers'])
        require(not options['route_exits'],'campaign_layers','choose construction or exit permutation, not both')

def validate_metadata(metadata):
    obj(metadata,'generator version seed source_sha256 options','generation')
    require(metadata['generator']==GENERATOR,'generation.generator','unsupported generator')
    integer(metadata['version'],1,8,'generation.version')
    integer(metadata['seed'],0,2**32-1,'generation.seed')
    digest=metadata['source_sha256']
    require(type(digest) is str and len(digest)==64 and all(c in '0123456789abcdef' for c in digest),
            'generation.source_sha256','expected lowercase SHA-256 digest')
    validate_options(metadata['options'],metadata['version'])

def source_digest(project):
    return hashlib.sha256(json.dumps(project,sort_keys=True,separators=(',',':'),ensure_ascii=True).encode('ascii')).hexdigest()

def draw(seed, key, low, high):
    # Stable, domain-separated choices, independent of Python's random module,
    # list ordering and which other option groups are enabled. This is content
    # variation, not a security primitive. Rejection avoids modulo bias.
    width=high-low+1
    limit=(1<<256)-((1<<256)%width)
    counter=0
    while True:
        payload=json.dumps([GENERATOR,VERSION,seed,key,counter],separators=(',',':')).encode('ascii')
        value=int.from_bytes(hashlib.sha256(payload).digest(),'big')
        if value<limit:return low+value%width
        counter+=1

def generate(source, campaign_id, seed, options):
    validate(source);ident(campaign_id,'id')
    require(type(options) is dict,'generation.options','expected object')
    require(campaign_id!=source['id'],'id','use a distinct generated campaign ID to isolate saves')
    require('generation' not in source,'generation','start from the original authoring project, not an existing variation')
    options=copy.deepcopy(options)
    if 'boss_route_budget' in options:options.setdefault('boss_choices',False)
    if 'campaign_layers' in options or 'boss_choices' in options:options.setdefault('supply_choices',False)
    if 'supply_choices' in options:options.setdefault('enemy_choices',False)
    budgeted=options.get('enemy_choices') is True and any('max_cost' in p for p in source.get('enemy_pools',[]))
    extended_supplies=options.get('supply_choices') is True and any('kinds' in p for p in source.get('supply_pools',[]))
    metadata={'generator':GENERATOR,'version':8 if 'boss_route_budget' in options else 7 if 'boss_choices' in options else 6 if 'campaign_layers' in options else 5 if extended_supplies else 4 if 'supply_choices' in options else 3 if budgeted else 2 if 'enemy_choices' in options else VERSION,'seed':seed,
              'source_sha256':source_digest(source),'options':copy.deepcopy(options)}
    validate_metadata(metadata)
    require(any(options.values()),'generation.options','enable at least one variation option')
    result=copy.deepcopy(source);result['id']=campaign_id;result['revision']=1
    result['generation']=metadata
    changes=[]
    def change(container, field, value, where):
        old=container[field]
        if old!=value:
            container[field]=value
            changes.append({'target':where,'field':field,'before':old,'after':value})
    boss_selections=[];boss_budgets=[]
    if options.get('boss_choices',False) and 'boss_route_budget' not in options:
        from boss_pools import select
        boss_selections,boss_budgets=select(result,seed,draw,changes)
    selections=[];budgets=[]
    if options.get('enemy_choices',False):
        from enemy_pools import validate_pools
        pools=validate_pools(result)
        require(pools,'generation.options.enemy_choices','define enemy_pools before enabling enemy choices')
        encounters={p['id']:p for p in result['map_programs']}
        for pool in sorted(pools,key=lambda p:p['id']):
            variants=sorted(pool['variants'],key=lambda v:v['id'])
            targets=sorted(pool['targets'],key=lambda t:(t['encounter'],t['actor']))
            remaining=pool.get('max_cost')
            minimum=min(v['cost'] for v in variants) if remaining is not None else 0
            for index,target in enumerate(targets):
                where=['map_programs',target['encounter'],target['actor']]
                # Reserve the cheapest valid completion before each choice. An
                # accepted pool always fills every actor, with no retries or
                # silent enemy omissions, even when expensive choices are drawn.
                reserve=minimum*(len(targets)-index-1)
                eligible=[v for v in variants if remaining is None or v['cost']+reserve<=remaining]
                selected=eligible[draw(seed,['enemy-pool',pool['id']]+where,0,len(eligible)-1)]
                if remaining is not None:remaining-=selected['cost']
                actor=next(c for c in encounters[target['encounter']]['commands'] if c['id']==target['actor'])
                for field,value in selected.items():
                    if field not in ('id','cost'):change(actor,field,value,where)
                selections.append(dict(pool=pool['id'],encounter=target['encounter'],actor=target['actor'],variant=selected['id']))
                if remaining is not None:selections[-1]['cost']=selected['cost']
            if remaining is not None:
                budgets.append(dict(pool=pool['id'],maximum=pool['max_cost'],used=pool['max_cost']-remaining,targets=len(targets)))
    supply_selections=[];supply_budgets=[]
    if options.get('supply_choices',False):
        from supply_pools import validate_pools
        pools=validate_pools(result)
        require(pools,'generation.options.supply_choices','define supply_pools before enabling supply choices')
        encounters={p['id']:p for p in result['map_programs']}
        for pool in sorted(pools,key=lambda p:p['id']):
            targets=sorted(pool['targets'],key=lambda t:(t['encounter'],t['actor']))
            count=draw(seed,['supply-pool',pool['id'],'count'],pool['min_count'],pool['max_count'])
            order=list(range(len(targets)))
            for index in range(len(order)-1,0,-1):
                other=draw(seed,['supply-pool',pool['id'],'order',index],0,index)
                order[index],order[other]=order[other],order[index]
            enabled=set(order[:count])
            kinds=sorted(pool.get('kinds',['bomb']))
            for index,target in enumerate(targets):
                kind='bomb' if index in enabled else 'none'
                if index in enabled and 'kinds' in pool:
                    key=['supply-pool',pool['id'],'kind',target['encounter'],target['actor']]
                    kind=kinds[draw(seed,key,0,len(kinds)-1)]
                actor=next(c for c in encounters[target['encounter']]['commands'] if c['id']==target['actor'])
                change(actor,'kind',kind,['map_programs',target['encounter'],target['actor']])
                supply_selections.append(dict(pool=pool['id'],encounter=target['encounter'],actor=target['actor'],kind=kind))
            supply_budgets.append(dict(pool=pool['id'],minimum=pool['min_count'],maximum=pool['max_count'],placed=count,slots=len(targets)))
    radius=options['placement_radius']
    if radius:
        for program in result.get('map_programs',[]):
            for command in program['commands']:
                if command['op'] not in ('spawn-pickup','spawn-native','spawn-path','spawn-path-boss','spawn-boss-component'):continue
                for axis in ('x','y'):
                    where=['map_programs',program['id'],command['id']]
                    value=command[axis]+draw(seed,where+[axis],-radius,radius)
                    change(command,axis,max(-32768,min(32767,value)),where)
    percent=options['wait_percent']
    if percent:
        for program in result.get('programs',[]):
            for command in program['commands']:
                if command['op']!='wait' or command['ticks']==0:continue
                where=['programs',program['id'],command['id']]
                delta=command['ticks']*percent//100
                # Preserve positive waits and the byte-sized native operand.
                value=draw(seed,where+['ticks'],max(1,command['ticks']-delta),min(255,command['ticks']+delta))
                change(command,'ticks',value,where)
    campaign_route=None
    if 'campaign_layers' in options:
        from campaign_routes import construct
        campaign_route=construct(result,options['campaign_layers'],seed,draw,change)
    if options['route_exits']:
        require('native-route' in result['required_mechanics'],'generation.options.route_exits','requires native-route')
        for mission in result['missions']:
            # Permuting destinations preserves each adjacency multiset, hence
            # reachability and a path to an ending. Keep clear fallback fixed.
            names=sorted(name for name in mission['exits'] if name!='clear')
            targets=[mission['exits'][name] for name in names]
            for index in range(len(targets)-1,0,-1):
                other=draw(seed,['missions',mission['id'],'exits',index],0,index)
                targets[index],targets[other]=targets[other],targets[index]
            for name,target in zip(names,targets):
                change(mission['exits'],name,target,['missions',mission['id'],'exits'])
    if 'boss_route_budget' in options:
        from boss_pools import select
        boss_selections,boss_budgets=select(result,seed,draw,changes,options['boss_route_budget'])
    validate(result)
    changes.sort(key=lambda c:(c['target'],c['field']))
    report={'generation':metadata,'campaign':campaign_id,'changes':changes,
            'validation':'structural only; compile and playtest before distribution'}
    if campaign_route is not None:report['campaign_route']=campaign_route
    if options.get('enemy_choices',False):report['enemy_selections']=selections
    if budgets:report['enemy_budgets']=budgets
    if options.get('boss_choices',False):
        report['boss_selections']=boss_selections;report['boss_budgets']=boss_budgets
        from route_costs import boss_route_costs
        report['boss_route_costs']=boss_route_costs(result,boss_selections)
        if 'boss_route_budget' in options:report['boss_route_costs']['budget']=options['boss_route_budget']
    if options.get('supply_choices',False):
        report['supply_selections']=supply_selections;report['supply_budgets']=supply_budgets
    return result,report

def write_output(output, result, report):
    output=Path(output)
    require(not output.exists(),'output','choose a new directory; existing work is never overwritten')
    validate(result)
    output.mkdir(parents=True,exist_ok=False)
    for name,value in [('project',result),('report',report)]:
        (output/(name+'.json')).write_text(json.dumps(value,indent=2)+'\n',encoding='utf-8')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path,help='New directory for project.json and report.json')
    parser.add_argument('--id',required=True)
    parser.add_argument('--seed',required=True,type=int)
    parser.add_argument('--placement-radius',type=int,default=0)
    parser.add_argument('--wait-percent',type=int,default=0)
    parser.add_argument('--route-exits',action='store_true')
    parser.add_argument('--campaign-layers',type=Path,help='JSON array of authored mission layers, opening to finale')
    parser.add_argument('--enemy-choices',action='store_true')
    parser.add_argument('--supply-choices',action='store_true')
    parser.add_argument('--boss-choices',action='store_true',help='Choose arena bosses within authored cost limits')
    parser.add_argument('--boss-route-budget',type=int,help='Maximum authored boss cost on every declared route; requires boss choices')
    args=parser.parse_args()
    try:
        require(not args.output.exists(),'output','choose a new directory; existing work is never overwritten')
        options=dict(placement_radius=args.placement_radius,wait_percent=args.wait_percent,route_exits=args.route_exits)
        if args.campaign_layers:
            require(args.campaign_layers.stat().st_size<=65536,'campaign_layers','layout file exceeds 64 KiB')
            options['campaign_layers']=json.loads(args.campaign_layers.read_text(encoding='utf-8'))
        if args.enemy_choices:options['enemy_choices']=True
        if args.supply_choices:options['supply_choices']=True
        if args.boss_choices:options['boss_choices']=True
        if args.boss_route_budget is not None:options['boss_route_budget']=args.boss_route_budget
        result,report=generate(load(args.source),args.id,args.seed,options)
        write_output(args.output,result,report)
        print(f"Generated {args.id}: {len(report['changes'])} edits; seed {args.seed}")
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')

if __name__=='__main__':main()
