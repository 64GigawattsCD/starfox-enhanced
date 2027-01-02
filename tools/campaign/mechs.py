"""Authored persistent mech/tank bodies; positions and dimensions use world units."""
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

def ground_pair():
    sites=cradle_pair();sites[0]['kind']='mech'
    sites[1].update(kind='tank',position=[48,-32,-1400],half_extent=[48,32,48],socket_offset=[0,-40,0],egress_offset=[0,-128,0])
    return sites,[[-48,-256,-1400],[48,-112,-1400]]

def support_y(heights,pos,half):
    # All authored rectangle/grid/diagonal intersections are integral world units.
    x0,x1=pos[0]-half[0],pos[0]+half[0];z0,z1=pos[2]-half[2],pos[2]+half[2]
    points=[(x,z) for x in range(x0,x1+1) for z in (z0,z1)]
    points += [(x,z) for z in range(z0,z1+1) for x in (x0,x1)]
    points += [(x,z) for x in range(-4096,4097,1024) for z in range(-4096,4097,1024) if x0<=x<=x1 and z0<=z<=z1]
    return min(surface_y(heights,x*256,z*256) for x,z in points)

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
        where=f'{path}[{n}]';obj(site,'id health position half_extent socket_offset egress_offset capture_half_extent'+(' kind' if isinstance(site,dict) and 'kind' in site else ''),where)
        require(site.get('kind','mech') in ('mech','tank'),where,'unsupported ground body kind')
        sid=integer(site['id'],1,0xffffffff,where+'.id');require(sid not in ids,where,'duplicate body ID');ids.add(sid)
        integer(site['health'],1,10000,where+'.health');integer(site['capture_half_extent'],1,64,where+'.capture_half_extent')
        for key,low,high in (('position',-8000,8000),('half_extent',1,128),('socket_offset',-256,256),('egress_offset',-512,512)):
            array(site[key],where+'.'+key,3);require(len(site[key])==3,where,'expected XYZ values')
            for value in site[key]:integer(value,low,high,where+'.'+key)
        pos,half,socket,egress=(site[key] for key in FIELDS)
        require(half[0]==half[2] and socket[0]==socket[2]==egress[0]==egress[2]==0,where,'upright square ground body needs central socket and egress')
        require(socket[1]<=-half[1] and egress[1]<=socket[1]-24,where,'egress must extend at least 24 units above socket')
        require(max(heights)+half[1]-egress[1]<=2048,where,'egress exceeds height ceiling')
        require(abs(pos[0])<=4096-half[0] and abs(pos[2])<=4096-half[2],where,'body exceeds arena bounds')
        support=support_y(heights,pos,half) if site.get('kind')=='tank' else surface_y(heights,pos[0]*256,pos[2]*256)
        require(pos[1]*256==support-half[1]*256,where,'body must rest exactly on terrain')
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

    require(not any(site.get('kind')=='tank' for site in sites) or 'ground_entry' in mission,path,'tanks require two explicit entry positions')
    if 'ground_entry' in mission:
        entry=mission['ground_entry'];array(entry,path+'.ground_entry',2);require(len(entry)==2,path,'expected two entry positions')
        occupied=[]
        for n,point in enumerate(entry):
            array(point,path+'.entry',3);require(len(point)==3,path,'expected entry XYZ')
            for value in point:integer(value,-8192,8192,path+'.entry')
            require(abs(point[0])<=4072 and abs(point[2])<=4072 and -2048*256<=point[1]*256<=surface_y(heights,point[0]*256,point[2]*256)-24*256,path,'entry outside flight bounds')
            core=dict(id=n+1,minimum=[v-24 for v in point],maximum=[v+24 for v in point])
            require(not any(overlap(core,other) for other in solids+hulls+occupied),path,'entry intersects a body, solid or other core')
            boss_y=surface_y(heights,0,0)-256*256
            require(not (abs(point[0]*256)<=144*256 and abs(point[1]*256-boss_y)<=144*256 and abs(point[2]*256)<=144*256),path,'entry intersects sentry')
            if 'boss_program' in mission:
                from arena_boss import validate_program_layout
                layout=copy.deepcopy(mission);layout['interior']=[core]
                validate_program_layout(mission['boss_program'],layout,path+'.entry')
            occupied.append(core)
