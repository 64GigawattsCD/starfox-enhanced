"""Bounded authored arena solids and fixed sentry-layout clearance checks."""
from project import array,integer,obj,require

def surface_y(heights,x,z):
    cell=1024*256;edge=4096*256
    qx=max(-edge,min(edge,x))+edge;qz=max(-edge,min(edge,z))+edge
    ix=min(qx//cell,7);iz=min(qz//cell,7);u=qx-ix*cell;v=qz-iz*cell
    at=iz*9+ix;a,b,c,d=(heights[at+i] for i in (0,1,9,10))
    weighted=a*(cell-u-v)+b*u+c*v if u+v<=cell else d*(u+v-cell)+c*(cell-u)+b*(cell-v)
    return -(weighted*256//cell)

def validate_layout(solids,heights,path):
    array(solids,path,32);ids=set()
    for index,solid in enumerate(solids):
        where=f'{path}[{index}]';obj(solid,'id minimum maximum',where)
        sid=integer(solid['id'],1,65535,where+'.id')
        require(sid not in ids,where,'duplicate solid ID');ids.add(sid)
        for key in ('minimum','maximum'):
            array(solid[key],where+'.'+key,3);require(len(solid[key])==3,where,'expected XYZ bounds')
            for value in solid[key]:integer(value,-8192,8192,where+'.'+key)
        require(all(a<b for a,b in zip(solid['minimum'],solid['maximum'])),where,'solid dimensions must be positive')
    sites=[((x*256,surface_y(heights,x*256,-1400*256)-256*256,-1400*256),24,'entry/respawn') for x in (-48,48,-192,192)]
    sites.append(((0,surface_y(heights,0,0)-256*256,0),120,'sentry'))
    for point,radius,label in sites:
        for solid in solids:
            require(not all((lo-radius)*256<p<(hi+radius)*256 for p,lo,hi in zip(point,solid['minimum'],solid['maximum'])),
                    path,f'solid {solid["id"]} obstructs {label} volume')

def training_room():
    bounds=[((-700,-600,-1000),(-88,0,-984)),((-8,-600,-1000),(8,0,-984)),
        ((88,-600,-1000),(700,0,-984)),((-88,-600,-1000),(-8,-70,-984)),
        ((8,-600,-1000),(88,-70,-984)),((-716,-600,-1000),(-700,0,416)),
        ((700,-600,-1000),(716,0,416)),((-700,-600,400),(700,0,416)),
        ((-700,-600,-984),(700,-560,400))]
    return [dict(id=i+1,minimum=list(low),maximum=list(high)) for i,(low,high) in enumerate(bounds)]
