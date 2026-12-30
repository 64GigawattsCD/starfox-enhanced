"""Build the authored co-op stage example from an existing local asset companion."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
from compile import encode
from native import import_project, read_bundle
from project import require, compile_patches

RECIPE_VERSION=14
# This recipe binds the reviewed EX layout, including its map continuation and
# native path slot. A different layout needs an explicit recipe update.
BASE_MANIFEST=4133128257
BASE_CRC32=3852125214
TEMPLATES=Path(__file__).resolve().parents[2]/'examples'/'campaign'

def build(bundle, campaign_id='ex-authoring-stage', boss='single', enemy_pools=False, bomb_pickup=False,
          repair_bomb_collector=False, supply=None, supply_pools=False,
          upgrade_pickup=None, repair_upgrade_collector=False, player_pickups=False, pickup_after_wireframe=False,
          laser_progression=False, laser_wing_repair=False, wireframe_repeat=False):
    require(not wireframe_repeat or upgrade_pickup=='wireframe','wireframe_repeat','choose the wireframe fixture')
    require(not laser_wing_repair or (upgrade_pickup=='laser' and not pickup_after_wireframe),
            'laser_wing_repair','choose a laser fixture without wireframe setup')
    require(not laser_progression or upgrade_pickup=='laser','laser_progression','choose the laser fixture')
    require(not pickup_after_wireframe or (bomb_pickup or upgrade_pickup=='laser'),
            'pickup_after_wireframe','choose a raw bomb or laser fixture for the second pickup')
    require(upgrade_pickup in (None,'laser','wireframe'),'upgrade_pickup','choose laser or wireframe')
    require(not upgrade_pickup or (not bomb_pickup and supply is None),'upgrade_pickup','choose one pickup fixture')
    require(not repair_upgrade_collector or upgrade_pickup is not None,
            'repair_upgrade_collector','choose an upgrade fixture before its repair')
    require(supply in (None,'bomb','laser','wireframe','none'),'supply','choose bomb, laser, wireframe or none')
    require(not (bomb_pickup and supply is not None),'supply','choose the raw regression pickup or typed supply, not both')
    require(not supply_pools or supply is not None,'supply_pools','add --supply before adding supply pools')
    require(boss in ('single','paired','paired-series'),'boss','choose single, paired or paired-series')
    image,symbols,manifest=read_bundle(bundle,'ex')
    import zlib
    require(manifest==BASE_MANIFEST and zlib.crc32(image)==BASE_CRC32,
            'example','this recipe requires the reviewed EX companion layout; no files were written')
    project,warnings=import_project(bundle,'ex',campaign_id,'LEVEL1_1',['MAP1_1B'])
    source_records=copy.deepcopy(project['missions'][0]['records'])
    hashes={}
    def template(name):
        data=(TEMPLATES/name).read_bytes();hashes[name]=hashlib.sha256(data).hexdigest()
        return json.loads(data)
    project['title']='Co-op authoring stage'
    project['required_mechanics']+=['native-path-program','native-map-program','native-dialogue','native-route']
    project['missions'][0]['exits']={'clear':None,'native-11':None,'native-12':None}
    project['programs']=[template('two-phase-boss.program.json')]
    encounter=template('authored-path-boss.encounter.json')
    if boss in ('paired','paired-series'):
        base=project['programs'][0]
        project['programs']=[]
        for slot,maximum,target in [(0,80,'PATH_MINICASTANETLR'),(1,120,'PATH_MINICASTANET')]:
            path=copy.deepcopy(base)
            path.update(id='left-core' if slot==0 else 'right-core',target=target,
                        boss_component=slot,boss_meter=maximum)
            next(c for c in path['commands'] if c['op']=='set-health')['value']=maximum
            next(c for c in path['commands'] if c['op']=='if-health-at-most')['value']=maximum-40
            project['programs'].append(path)
        commands=encounter['commands']
        at=next(i for i,c in enumerate(commands) if c['op']=='spawn-path-boss')
        spawn=commands[at]
        group=[]
        for slot,x,maximum in [(0,-350,80),(1,350,120)]:
            actor=copy.deepcopy(spawn)
            actor.update(id='left-core' if slot==0 else 'right-core',op='spawn-boss-component',
                         slot=slot,x=x,health=maximum,delay=0,path=project['programs'][slot]['target'])
            group.append(actor)
        group += [{'id':'boss-approach','op':'wait-distance','distance':1000},
                  {'id':'defeat-cores','op':'wait-boss-components','left':'left-core','right':'right-core'}]
        commands[at:at+2]=group
        if boss=='paired-series':
            second=copy.deepcopy(group)
            for step in second:
                step['id']='second-'+step['id']
                for reference in ('left','right'):
                    if reference in step:step[reference]='second-'+step[reference]
            commands[at+len(group):at+len(group)]=second
    # Give the line time to appear before the first authored wave. Native
    # portrait/chatter remain selected by the user's original radio slot.
    encounter['commands'][:0]=[
        {'id':'formation-radio','op':'say','dialogue':'formation-check','channel':1},
        {'id':'radio-spacing','op':'wait-distance','distance':3000}]
    project['map_programs']=[encounter]
    if bomb_pickup or supply is not None or upgrade_pickup:
        commands=encounter['commands']
        at=next(i for i,c in enumerate(commands) if c['id']=='approach-boss')
        command=dict(id='supply-item',x=0,y=-150,z=1600,delay=0)
        command.update(dict(op='spawn-native',shape='ITEM_5',strategy='ITEM5_ISTRAT') if supply is None
                       else dict(op='spawn-pickup',kind=supply))
        if upgrade_pickup:
            number=7 if upgrade_pickup=='laser' else 6
            command.update(shape=f'ITEM_{number}',strategy=f'ITEM{number}_ISTRAT')
        commands.insert(at,command)
        if laser_progression:
            command['delay']=3000
            for index in (1,2):
                following=copy.deepcopy(command);following['id']=f'laser-upgrade-{index+1}'
                following['delay']=3000 if index==1 else 0
                commands.insert(at+index,following)
        if wireframe_repeat:
            command['delay']=3000
            repeat=copy.deepcopy(command);repeat.update(id='wireframe-repeat',delay=0)
            commands.insert(at+1,repeat)
        if laser_wing_repair:
            setup=copy.deepcopy(command);setup.update(id='wing-repair-supply',delay=4500)
            commands.insert(at,setup)
        if pickup_after_wireframe:
            setup=dict(id='wireframe-setup',op='spawn-native',shape='ITEM_6',strategy='ITEM6_ISTRAT',
                       x=0,y=-150,z=1600,delay=3000)
            commands.insert(at,setup)
            project['required_mechanics'].append('ex-wireframe-collector')
    if repair_bomb_collector or supply in ('bomb','none'):project['required_mechanics'].append('ex-bomb-collector')
    if repair_upgrade_collector:project['required_mechanics'].append(f'ex-{upgrade_pickup}-collector')
    if player_pickups or supply in ('laser','wireframe'):project['required_mechanics'].append('ex-player-pickups')
    if enemy_pools:project['enemy_pools']=template('enemy-pools.json')
    if supply_pools:
        project['supply_pools']=template('supply-pools.json')
        if supply in ('laser','wireframe'):
            for pool in project['supply_pools']:pool['kinds']=[supply]
    project['dialogue']=[{'id':'formation-check','table':'MESSAGES','index':1,'text':'STAY TOGETHER!'}]
    require(project['missions'][0]['records']==source_records,'example','imported records changed')
    require(not compile_patches(project,allow_programs=True),'example','unexpected imported-field edits')
    packed=encode(project,image,manifest,symbols)
    report={'recipe':'authored-coop-stage','recipe_version':RECIPE_VERSION,'boss':boss,
            'bomb_pickup':bomb_pickup,'repair_bomb_collector':repair_bomb_collector or supply in ('bomb','none'),'supply':supply,'supply_pools':supply_pools,
            'upgrade_pickup':upgrade_pickup,'repair_upgrade_collector':repair_upgrade_collector,
            'player_pickups':player_pickups or supply in ('laser','wireframe'),'pickup_after_wireframe':pickup_after_wireframe,
            'laser_progression':laser_progression,
            'laser_wing_repair':laser_wing_repair,'wireframe_repeat':wireframe_repeat,
            'campaign':campaign_id,'base':project['base'],'template_sha256':hashes,
            'pack_bytes':len(packed),'pack_sha256':hashlib.sha256(packed).hexdigest(),
            'imported_records':len(source_records),'imported_field_patches':0,
            'records_without_editable_fields':sum(not r['fields'] for r in source_records),
            'import_warnings':warnings,
            'scope':'One editable EX stage; both native-11 and native-12 end this example. Not a full campaign.'}
    return project,packed,report

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path,help='Existing Starfox-Assets.BIN; read only')
    parser.add_argument('output',type=Path,help='New local directory for project.json, campaign.sfcp and report.json')
    parser.add_argument('--id',default='ex-authoring-stage')
    parser.add_argument('--boss',choices=('single','paired','paired-series'),default='single')
    parser.add_argument('--enemy-pools',action='store_true',help='Include explicit interceptor and patrol choices for seeded variation')
    parser.add_argument('--bomb-pickup',action='store_true',help='Insert the bomb collection regression fixture')
    parser.add_argument('--repair-bomb-collector',action='store_true',help='Opt into the pinned EX P2 bomb lookup repair')
    parser.add_argument('--supply',choices=('bomb','laser','wireframe','none'),help='Add a typed supply slot with the reviewed EX collector adapter')
    parser.add_argument('--supply-pools',action='store_true',help='Add the example supply count limits for seeded selection')
    parser.add_argument('--upgrade-pickup',choices=('laser','wireframe'),help='Insert a native upgrade regression fixture; not a randomizer template')
    parser.add_argument('--repair-upgrade-collector',action='store_true',help='Opt into the selected upgrade lookup repair')
    parser.add_argument('--player-pickups',action='store_true',help='Find active P2 by identity for bomb, laser and wireframe pickups')
    parser.add_argument('--pickup-after-wireframe',action='store_true',help='Collect wireframe before the raw bomb/laser regression fixture')
    parser.add_argument('--laser-progression',action='store_true',help='Add three laser pickups for double, beam and maximum-tier collection')
    parser.add_argument('--laser-wing-repair',action='store_true',help='Precede laser upgrades with a repair pod and longer repair spacing')
    parser.add_argument('--wireframe-repeat',action='store_true',help='Add a second wireframe pickup while both players are transformed')
    args=parser.parse_args()
    try:
        require(not args.output.exists(),'output','choose a new directory; existing work is never overwritten')
        project,packed,report=build(args.bundle,args.id,args.boss,args.enemy_pools,args.bomb_pickup,args.repair_bomb_collector,args.supply,args.supply_pools,
                                   args.upgrade_pickup,args.repair_upgrade_collector,args.player_pickups,args.pickup_after_wireframe,args.laser_progression,args.laser_wing_repair,args.wireframe_repeat)
        args.output.mkdir(parents=True,exist_ok=False)
        (args.output/'project.json').write_text(json.dumps(project,indent=2)+'\n',encoding='utf-8')
        (args.output/'campaign.sfcp').write_bytes(packed)
        (args.output/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        print(f"Built {project['id']}: {len(packed)} bytes; {report['imported_records']} imported records")
        print(f"Open {args.output/'project.json'} in the campaign editor.")
    except (OSError,ValueError) as error:
        parser.exit(1,str(error)+'\n')

if __name__=='__main__':main()
