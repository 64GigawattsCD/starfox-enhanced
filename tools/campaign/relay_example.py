"""Build a seeded co-op relay with native branches and three arena encounters."""
import argparse
import hashlib
import json
from pathlib import Path
from campaign_example import build as build_branching, LAYERS
from arena_boss import pulse_sentry,patrol_sentry,shield_sentry
from interior import training_room
from variation import generate
from native import read_bundle
from compile import encode
from project import require,validate,integer


def extend_source(source,briefings=False):
    """Give each arena a reviewed role and separate bounded variant pool."""
    import copy
    source=copy.deepcopy(source)
    source['title']='Sentry Relay'
    source['required_mechanics']+=['arena-interior','arena-terrain']
    room=source['missions'][-1]
    room['interior']=training_room();room['exits']={'clear':'ridge'}
    for mid,target in (('ridge','core'),('core',None)):
        source['missions'].append(dict(id=mid,kind='arena-sentry',start_symbol='',
                                     exits={'clear':target},records=[]))
    source['missions'][-2]['terrain']=[(4-abs(x-4))*48+(4-abs(z-4))*64 for z in range(9) for x in range(9)]
    source['boss_pools']=[
        dict(id='room-guard',targets=['finale'],max_cost=3,variants=[
            dict(id='default',cost=1,program=None),dict(id='pulse',cost=3,program=pulse_sentry())]),
        dict(id='ridge-guard',targets=['ridge'],max_cost=5,variants=[
            dict(id='pulse',cost=3,program=pulse_sentry()),dict(id='patrol',cost=5,program=patrol_sentry())]),
        dict(id='core-guard',targets=['core'],max_cost=6,variants=[
            dict(id='patrol',cost=5,program=patrol_sentry()),dict(id='shields',cost=6,program=shield_sentry())])]
    if briefings:
        from mission_briefs import relay_player_briefings
        text=relay_player_briefings()
        for mission in source['missions']:mission['briefing']=text[mission['id']]
    return source


def build(bundle,campaign_id='ex-sentry-relay',seed=0,route_budget=None,briefings=False):
    require(type(briefings) is bool,'relay briefings','expected boolean')
    if route_budget is not None:integer(route_budget,9,14,'relay route budget')
    source,_,_,base_report=build_branching(bundle,campaign_id,0,arena_finale=True)
    source=extend_source(source,briefings)
    options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,
                 campaign_layers=LAYERS+[['ridge'],['core']])
    if route_budget is not None:options['boss_route_budget']=route_budget
    result,review=generate(source,campaign_id,seed,options)
    image,symbols,manifest=read_bundle(bundle,'ex')
    packed=encode(result,image,manifest,symbols)
    report=dict(recipe='sentry-relay',recipe_version=3 if briefings else 2 if route_budget is not None else 1,generation=review,
                pack_bytes=len(packed),pack_sha256=hashlib.sha256(packed).hexdigest(),
                branch_control=base_report['branch_control'],
                scope='Six missions, five visits per route: two native visits, walker room, ridge and final arena. '
                      'Uses existing sentry geometry. Full campaign production and human playtest gates remain open.')
    if briefings:report['player_briefings']=dict(missions=len(source['missions']),presentation='Optional pre-launch library viewer')
    return source,result,packed,report


def write_output(output,source,project,packed,report):
    output=Path(output)
    require(not output.exists(),'output','choose a new directory')
    validate(source);validate(project)
    output.mkdir(parents=True,exist_ok=False)
    for name,value in (('source',source),('project',project),('report',report)):
        (output/(name+'.json')).write_text(json.dumps(value,indent=2)+'\n',encoding='utf-8')
    (output/'campaign.sfcp').write_bytes(packed)
    return output/'project.json'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--id',default='ex-sentry-relay');parser.add_argument('--seed',type=int,default=0)
    parser.add_argument('--boss-route-budget',type=int,help='Optional authored cost cap per route (9-14); omitted preserves existing seeds')
    parser.add_argument('--briefings',action='store_true',help='Include editable player objectives in the campaign library viewer')
    args=parser.parse_args()
    try:
        require(not args.output.exists(),'output','choose a new directory')
        source,project,packed,report=build(args.bundle,args.id,args.seed,args.boss_route_budget,args.briefings)
        write_output(args.output,source,project,packed,report)
        print(f'Built {project["id"]}: {len(packed)} bytes; seed {args.seed}')
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')


if __name__=='__main__':main()
