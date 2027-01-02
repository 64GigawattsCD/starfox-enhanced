"""Validate editable strategic scenarios and compile asset-free interception packs."""
import argparse
import copy
import json
import re
from pathlib import Path
import struct
import zlib
from project import require,obj,integer,array,ident,validate as validate_campaign
from arena_boss import validate_program_layout,shield_sentry
from interior import validate_layout
from compile import encode as encode_campaign
from native import read_bundle


SHIP_CLASSES=('balanced','interceptor','sentinel')

def point(value,path):
    array(value,path,2);require(len(value)==2,path,'expected XY coordinates')
    for coordinate in value:integer(coordinate,-4096,4096,path)


def validate(source):
    require(type(source) is dict,'interception','expected object')
    obj(source,'format_version id title revision home fleet_start home_health fleet_speed contact_radius threats missions'+''.join(' '+k for k in ('ship_classes','lock_on','crew') if k in source),'interception')
    if 'lock_on' in source:require(type(source['lock_on']) is bool,'lock_on','expected boolean')
    if 'ship_classes' in source:
        classes=source['ship_classes'];array(classes,'ship_classes',2)
        require(len(classes)==2 and all(type(ship) is str and ship in SHIP_CLASSES for ship in classes),'ship_classes','select two known ship classes')
    if 'crew' in source:
        crew=source['crew'];obj(crew,'pilots reserves','crew')
        array(crew['pilots'],'crew.pilots',2);array(crew['reserves'],'crew.reserves',2)
        require(len(crew['pilots'])==len(crew['reserves'])==2,'crew','two initial pilots and two owned reserves required')
        names=list(crew['pilots'])
        for reserve in crew['reserves']:
            obj(reserve,'name ship','crew.reserve')
            require(type(reserve['ship']) is str and reserve['ship'] in SHIP_CLASSES,'crew.reserve.ship','unknown ship class')
            names.append(reserve['name'])
        for name in names:require(type(name) is str and re.fullmatch(r'[A-Z0-9 -]{1,12}',name) and name==name.strip(),'crew.name','use 1..12 uppercase ASCII letters/digits/spaces/hyphens without outside spaces')
        require(len(set(names))==4,'crew.names','pilot names must be unique')
    require(source['format_version']==1 and type(source['format_version']) is int,'format_version','expected 1')
    ident(source['id'],'id');integer(source['revision'],1,2147483647,'revision')
    require(type(source['title']) is str and 1<=len(source['title'])<=128 and '\0' not in source['title'],'title','expected 1..128 characters without NUL')
    point(source['home'],'home');point(source['fleet_start'],'fleet_start')
    integer(source['home_health'],1,1000,'home_health');integer(source['fleet_speed'],1,64,'fleet_speed')
    integer(source['contact_radius'],1,128,'contact_radius')
    array(source['missions'],'missions',64);require(source['missions'],'missions','expected at least one encounter')
    ids=set()
    for mission in source['missions']:
        require(type(mission) is dict,'mission','expected object')
        keys='id'+''.join(' '+key for key in ('terrain','interior','boss_program') if key in mission)
        obj(mission,keys,'mission');ident(mission['id'],'mission.id')
        require(mission['id'] not in ids,'missions','duplicate mission ID');ids.add(mission['id'])
        heights=mission.get('terrain',[0]*81);array(heights,'terrain',81)
        require(len(heights)==81,'terrain','expected 9x9 heights')
        for height in heights:integer(height,0,512,'terrain')
        validate_layout(mission.get('interior',[]),heights,mission['id'])
        if 'boss_program' in mission:validate_program_layout(mission['boss_program'],mission,mission['id'])
    array(source['threats'],'threats',64);require(source['threats'],'threats','expected at least one threat')
    threats=set()
    for threat in source['threats']:
        obj(threat,'id mission start launch_tick speed damage','threat')
        integer(threat['id'],1,65535,'threat.id');require(threat['id'] not in threats,'threat.id','duplicate ID');threats.add(threat['id'])
        require(type(threat['mission']) is str and threat['mission'] in ids,'threat.mission','unknown mission')
        point(threat['start'],'threat.start');require(threat['start']!=source['home'],'threat.start','cannot start at home')
        integer(threat['launch_tick'],0,1000000,'threat.launch_tick');integer(threat['speed'],1,64,'threat.speed');integer(threat['damage'],1,1000,'threat.damage')
    return source


def encode(source,image,manifest,symbols=None):
    validate(source);missions=sorted(copy.deepcopy(source['missions']),key=lambda m:m['id'])
    mechanics=['native-map','ex-two-player','native-route','arena-sentry']
    for field,capability in (('terrain','arena-terrain'),('interior','arena-interior'),('boss_program','arena-boss-program')):
        if any(field in m for m in missions):mechanics.append(capability)
    # Existing arena pack encoding is reused as an encounter bank. The canonical
    # storage chain is not followed by the strategic session.
    for i,mission in enumerate(missions):
        mission.update(kind='arena-sentry',start_symbol='',records=[],exits={'clear':missions[i+1]['id'] if i+1<len(missions) else None})
    project=dict(format_version=1,id=source['id'],title=source['title'],revision=source['revision'],
        base=dict(experience='ex',manifest=manifest,crc32=zlib.crc32(image),size=len(image)),
        required_mechanics=mechanics,players=[2],entry=missions[0]['id'],missions=missions)
    validate_campaign(project);pack=encode_campaign(project,image,manifest,symbols)
    indices={mission['id']:i+1 for i,mission in enumerate(missions)}
    classes=tuple(SHIP_CLASSES.index(ship) for ship in source.get('ship_classes',['balanced','balanced']))
    lock_on=source.get('lock_on',False)
    crew=source.get('crew')
    output=bytearray(b'SFEINT04' if crew else b'SFEINT03' if lock_on else b'SFEINT02' if any(classes) else b'SFEINT01')
    if crew or lock_on or any(classes):output.extend(classes)
    if crew:
        output.append(int(lock_on))
        for name in [*crew['pilots'],*(v['name'] for v in crew['reserves'])]:
            encoded=name.encode('ascii');output.append(len(encoded));output.extend(encoded)
        output.extend(SHIP_CLASSES.index(v['ship']) for v in crew['reserves'])
    output.extend(struct.pack('<4i3HB',*source['home'],*source['fleet_start'],source['home_health'],source['fleet_speed'],source['contact_radius'],len(source['threats'])))
    for threat in sorted(source['threats'],key=lambda t:t['id']):
        output.extend(struct.pack('<HH2iIHH',threat['id'],indices[threat['mission']],*threat['start'],threat['launch_tick'],threat['speed'],threat['damage']))
    output.extend(struct.pack('<I',len(pack)));output.extend(pack)
    require(len(output)<=1024*1024,'pack','exceeds 1 MiB')
    return bytes(output)


def example():
    return dict(format_version=1,id='interception-demo',title='Interception Patrol',revision=1,
        home=[0,0],fleet_start=[-800,0],home_health=100,fleet_speed=8,contact_radius=16,
        threats=[dict(id=1,mission='guard',start=[-1000,0],launch_tick=0,speed=2,damage=20),
                 dict(id=2,mission='guard',start=[0,600],launch_tick=0,speed=1,damage=30),
                 dict(id=3,mission='shield',start=[1000,0],launch_tick=160,speed=1,damage=60)],
        missions=[dict(id='guard'),dict(id='shield',boss_program=shield_sentry())])


def pressure_report(source):
    """No-interception deadlines and template estimates, not a playability solver."""
    from boss_pools import sentry_pool
    validate(source)
    presets=sentry_pool([],0,patrol=True,shields=True)['variants']
    costs={}
    for mission in source['missions']:
        match=next((v for v in presets if v['program']==mission.get('boss_program')),None)
        costs[mission['id']]=match['cost'] if match else None
    arrivals=[]
    for threat in source['threats']:
        distance=max(abs(a-b) for a,b in zip(threat['start'],source['home']))
        travel=(distance+threat['speed']-1)//threat['speed']
        tick=max(1,threat['launch_tick'])+travel-1
        arrivals.append(dict(threat=threat['id'],mission=threat['mission'],arrival_tick=tick,
                             damage=threat['damage'],estimated_boss_cost=costs[threat['mission']]))
    arrivals.sort(key=lambda row:(row['arrival_tick'],row['threat']))
    total=0;loss=None
    for row in arrivals:
        total+=row['damage']
        if loss is None and total>=source['home_health']:loss=row['arrival_tick']
    unpriced=sorted({row['mission'] for row in arrivals if row['estimated_boss_cost'] is None})
    known=sum(row['estimated_boss_cost'] or 0 for row in arrivals)
    return dict(scenario=source['id'],arrivals=arrivals,scheduled_damage=total,
                minimum_damage_to_prevent=max(0,total-source['home_health']+1),
                no_interception_loss_tick=loss,no_interception_end_tick=loss if loss is not None else arrivals[-1]['arrival_tick'],
                no_interception_home_health=max(0,source['home_health']-total),
                scheduled_boss_cost=known if not unpriced else None,known_boss_cost_subtotal=known,unpriced_encounters=unpriced,
                unused_encounters=sorted(set(costs)-{row['mission'] for row in arrivals}),
                scope='Arrival deadlines assume no interceptions and include threats scheduled after a possible home loss. '
                      'Boss cost is per scheduled threat using existing preset estimates; custom programs are unpriced. '
                      'Travel, geometry, ship handling, lock-on, combat time and retries are not priced. This is not a playability guarantee.')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project',type=Path,nargs='?');parser.add_argument('--bundle',type=Path)
    parser.add_argument('--output',type=Path);parser.add_argument('--example',type=Path,help='Write a new editable demo JSON without reading assets')
    parser.add_argument('--report',type=Path,help='Write a fresh pressure/boss estimate JSON without reading assets')
    args=parser.parse_args()
    try:
        if args.example:
            require(not args.project and not args.bundle and not args.output and not args.report,'example','do not combine with compilation or reporting')
            with args.example.open('x',encoding='utf-8') as stream:stream.write(json.dumps(example(),indent=2)+'\n')
            return
        if args.report:
            require(args.project and not args.bundle and not args.output,'report','provide PROJECT --report NEW_JSON without compilation options')
            require(args.project.stat().st_size<=1024*1024,'project','exceeds 1 MiB')
            report=pressure_report(json.loads(args.project.read_text(encoding='utf-8')))
            with args.report.open('x',encoding='utf-8') as stream:stream.write(json.dumps(report,indent=2)+'\n')
            return
        require(args.project and args.bundle and args.output,'compile','provide PROJECT --bundle LOCAL_BIN --output NEW_PACK')
        require(not args.output.exists(),'output','choose a new file');require(args.project.stat().st_size<=1024*1024,'project','exceeds 1 MiB')
        source=validate(json.loads(args.project.read_text(encoding='utf-8')))
        image,symbols,manifest=read_bundle(args.bundle,'ex');packed=encode(source,image,manifest,symbols)
        with args.output.open('xb') as stream:stream.write(packed)
        print(f'Compiled {source["id"]}: {len(packed)} bytes, two-player strategic scenario')
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')


if __name__=='__main__':main()
