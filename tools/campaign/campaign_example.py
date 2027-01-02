"""Build a seeded branching EX campaign from reviewed authored encounter templates."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
from example import build as build_stage
from native import import_project,read_bundle
from project import require,compile_patches
from compile import encode
from variation import generate

LAYERS=[['stage'],['return-flight','city-return'],['finale']]

def merge_records(primary,secondary):
    """Retain each imported source record once, rejecting inconsistent imports."""
    records={}
    for record in [*primary,*secondary]:
        at=record['offset']
        require(at not in records or records[at]==record,'campaign recipe','imports disagree at '+hex(at))
        records[at]=copy.deepcopy(record)
    ordered=sorted(records.values(),key=lambda r:r['offset'])
    for left,right in zip(ordered,ordered[1:]):
        require(left['offset']+len(bytes.fromhex(left['source']))<=right['offset'],
                'campaign recipe','imported source records partially overlap')
    return ordered

def build(bundle,campaign_id='ex-generated-campaign',seed=0,arena_finale=False,boss_budget=3,patrol_bosses=False,shield_bosses=False,briefs=False):
    require(not (patrol_bosses or shield_bosses) or arena_finale,'boss_choices','requires arena finale')
    source,_,stage_report=build_stage(bundle,campaign_id+'-source' if len(campaign_id)<=56 else 'ex-campaign-source')
    second,warnings=import_project(bundle,'ex','ex-second-import','LEVEL2_1',['MAP2_1B'])
    require(source['base']==second['base'],'campaign recipe','mission bases differ')
    records=merge_records(source['missions'][0]['records'],second['missions'][0]['records'])
    # Reviewed EX stage-two source interval, including MAP2_1B's continuation.
    # Shared records remain owned once by stage, rather than copied into visits.
    stage_two=[r for r in records if 0x302b6<=r['offset']<0x30c3f]
    stage_one=[r for r in records if not 0x302b6<=r['offset']<0x30c3f]
    require(any(r['id']=='record-030b50' for r in stage_two),'campaign recipe','missing stage-two continuation')
    require(any(r['id']=='record-0313b8' for r in stage_one),'campaign recipe','missing stage-one continuation')
    source['title']='Branching authored co-op campaign'
    endings={'clear':None,'native-11':None,'native-12':None}
    source['missions']=[
        dict(id='stage',start_symbol='LEVEL1_1',records=stage_one,
             exits={'clear':'return-flight','native-11':'return-flight','native-12':'city-return'}),
        dict(id='return-flight',start_symbol='LEVEL2_1',records=stage_two,exits={name:'finale' for name in endings}),
        dict(id='city-return',start_symbol='LEVEL1_1',records=[],exits={name:'finale' for name in endings}),
        dict(id='finale',start_symbol='LEVEL2_1',records=[],exits=endings)]
    encounter=copy.deepcopy(source['map_programs'][0])
    encounter.update(id='second-authored-boss',mission='return-flight',target='MAP2_1B',resume_record='record-030b50')
    source['map_programs'].append(encounter)
    require(not compile_patches(source,allow_programs=True),'campaign recipe','imported fields changed')
    options=dict(placement_radius=0,wait_percent=0,route_exits=False,campaign_layers=LAYERS)
    if arena_finale:
        from boss_pools import sentry_pool
        from project import integer
        integer(boss_budget,1,6 if shield_bosses else 5 if patrol_bosses else 3,'boss_budget')
        source['players']=[2]
        source['required_mechanics']+=['arena-sentry','arena-boss-program']
        source['missions'][-1].update(kind='arena-sentry',start_symbol='',exits={'clear':None})
        # Both branches must remain selectable in a two-player-only campaign.
        # CONT0 is the high joypad byte: 64 means Y/fire without B, directions,
        # Start or Select. The low-byte buttons are irrelevant to this branch.
        source['map_programs'][0]['commands'][-1].update(field='player-one-buttons',equals=64)
        source['boss_pools']=[sentry_pool(['finale'],boss_budget,patrol_bosses,shield_bosses)]
        options['boss_choices']=True
    if briefs:
        from mission_briefs import campaign_briefs
        authored=campaign_briefs(source['missions'])
        for mission in source['missions']:mission['brief']=authored[mission['id']]
    result,variation=generate(source,campaign_id,seed,options)
    image,symbols,manifest=read_bundle(bundle,'ex')
    packed=encode(result,image,manifest,symbols)
    report=dict(recipe='branching-authored-campaign',recipe_version=2 if arena_finale else 1,campaign=campaign_id,
                base=source['base'],generation=variation,template_sha256=stage_report['template_sha256'],
                imported_records=len(records),imported_field_patches=0,pack_bytes=len(packed),
                pack_sha256=hashlib.sha256(packed).hexdigest(),import_warnings=stage_report['import_warnings']+warnings,
                scope='Four route nodes, three visits per route, two native environments and one shared authored two-phase boss template. Not the full campaign-production goal.')
    if arena_finale:
        report['scope']='Four route nodes, three visits per route, native branches and a budget-selected editable arena finale. Costs are author estimates; full campaign-production and human playtest gates remain open.'
        report['branch_control']=dict(mission='stage',field='player-one-buttons',equals=64,
                                    hold_only_fire='native-11',otherwise='native-12')
    if briefs:report['mission_briefs']=dict(version=1,scope='Editable author notes preserved with mission source and generation provenance; not runtime dialogue or objective logic.')
    return source,result,packed,report

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path,help='Existing local companion; read only')
    parser.add_argument('output',type=Path,help='New directory; existing work is never overwritten')
    parser.add_argument('--id',default='ex-generated-campaign')
    parser.add_argument('--seed',type=int,default=0)
    parser.add_argument('--arena-finale',action='store_true',help='Select the finale boss from reviewed default/pulse arena templates')
    parser.add_argument('--boss-budget',type=int,help='Arena cost limit: 1-3, or 1-5 with patrol, 1-6 with shield bosses; default is the maximum')
    parser.add_argument('--patrol-bosses',action='store_true',help='Include the moving cost-5 boss in arena choices')
    parser.add_argument('--shield-bosses',action='store_true',help='Include the cost-6 boss with independent shield parts')
    parser.add_argument('--briefs',action='store_true',help='Include editable mission objectives and tactics as author notes')
    args=parser.parse_args()
    try:
        require(not args.output.exists(),'output','choose a new directory')
        require(args.boss_budget is None or args.arena_finale,'boss_budget','requires --arena-finale')
        source,result,pack,report=build(args.bundle,args.id,args.seed,args.arena_finale,args.boss_budget if args.boss_budget is not None else (6 if args.shield_bosses else 5 if args.patrol_bosses else 3),args.patrol_bosses,args.shield_bosses,args.briefs)
        args.output.mkdir(parents=True,exist_ok=False)
        for name,data in [('source',source),('project',result),('report',report)]:
            (args.output/(name+'.json')).write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')
        (args.output/'campaign.sfcp').write_bytes(pack)
        print(f"Built {result['id']}: {len(pack)} bytes; seed {args.seed}")
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')

if __name__=='__main__':main()
