"""Authored persistent mech bodies; positions and dimensions use world units."""
import copy
from project import array,integer,obj,require
from interior import surface_y,validate_layout

FIELDS=('position','half_extent','socket_offset','egress_offset')

def training_pair():
    return [dict(id=10+p*10,health=100,position=[-48 if p==0 else 48,-104,-1400],
                 half_extent=[32,104,32],socket_offset=[0,-152,0],egress_offset=[0,-224,0],capture_half_extent=16) for p in range(2)]

def cradle_pair():
    """Kestrel-aligned bays; legacy projects keep their explicit socket geometry."""
    sites=training_pair()
    for site in sites:
        site['socket_offset']=[0,-112,0]
        site['capture_half_extent']=48
    return sites

def validate(sites,mission,path='mission.mechs'):
    array(sites,path,32);require(sites,path,'omit mechs instead of an empty layout')
    require(mission.get('kind')=='arena-sentry',path,'mechs require a sentry arena')
    heights=mission.get('terrain',[0]*81);solids=mission.get('interior',[])
    require(len(heights)==81,path,'expected 81 terrain heights')
    for h in heights:integer(h,0,512,path+'.terrain')
    validate_layout(solids,heights,path+'.interior')
    ids=set();hulls=[]
    overlap=lambda a,b:all(a['minimum'][i]<b['maximum'][i] and b['minimum'][i]<a['maximum'][i] for i in range(3))
    for n,site in enumerate(sites):
        where=f'{path}[{n}]';obj(site,'id health position half_extent socket_offset egress_offset capture_half_extent',where)
        sid=integer(site['id'],1,0xffffffff,where+'.id');require(sid not in ids,where,'duplicate body ID');ids.add(sid)
        integer(site['health'],1,10000,where+'.health');integer(site['capture_half_extent'],1,64,where+'.capture_half_extent')
        for key,low,high in (('position',-8000,8000),('half_extent',1,128),('socket_offset',-256,256),('egress_offset',-512,512)):
            array(site[key],where+'.'+key,3);require(len(site[key])==3,where,'expected XYZ values')
            for value in site[key]:integer(value,low,high,where+'.'+key)
        pos,half,socket,egress=(site[key] for key in FIELDS)
        require(half[0]==half[2] and socket[0]==socket[2]==egress[0]==egress[2]==0,where,'upright square mech needs central socket and egress')
        require(socket[1]<=-half[1] and egress[1]<=socket[1]-24,where,'egress must extend at least 24 units above socket')
        require(max(heights)+half[1]-egress[1]<=2048,where,'egress exceeds height ceiling')
        require(abs(pos[0])<=4096-half[0] and abs(pos[2])<=4096-half[2],where,'body exceeds arena bounds')
        require(pos[1]*256==surface_y(heights,pos[0]*256,pos[2]*256)-half[1]*256,where,'body must rest exactly on terrain')
        for i in range(3):
            require(-8192<=pos[i]+socket[i]-site['capture_half_extent'] and pos[i]+socket[i]+site['capture_half_extent']<=8192,where,'socket exceeds world bounds')
            require(-8192<=pos[i]+egress[i]<=8192,where,'egress exceeds world bounds')
        hull=dict(id=1,minimum=[pos[i]-half[i] for i in range(3)],maximum=[pos[i]+half[i] for i in range(3)])
        require(not any(overlap(hull,other) for other in solids+hulls),where,'body intersects a solid or another body')
        # Match runtime authoring checks for entry, respawn, boss and boss parts.
        if 'boss_program' in mission:
            from arena_boss import validate_program_layout
            layout=copy.deepcopy(mission);layout['interior']=[hull]
            validate_program_layout(mission['boss_program'],layout,where)
        else:validate_layout([hull],heights,where)
        hulls.append(hull)
