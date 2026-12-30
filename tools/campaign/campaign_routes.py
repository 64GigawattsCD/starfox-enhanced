"""Construct a forward campaign graph from authored mission layers."""
from project import require,array,ident

def validate_layers(layers):
    array(layers,'generation.options.campaign_layers',256)
    require(len(layers)>=2,'campaign_layers','provide opening and finale layers')
    seen=set()
    for index,layer in enumerate(layers):
        array(layer,'campaign_layers.'+str(index),256)
        require(layer,'campaign_layers','layers cannot be empty')
        for mid in layer:
            ident(mid,'campaign_layers.mission')
            require(mid not in seen,mid,'mission appears in more than one layer');seen.add(mid)
    require(len(layers[0])==1 and len(layers[-1])==1,'campaign_layers','opening and finale must each contain one mission')
    require(len(seen)<=256,'campaign_layers','too many missions')

def construct(project,layers,seed,draw,change):
    validate_layers(layers)
    require('native-route' in project['required_mechanics'],'campaign_layers','requires native-route')
    missions={m['id']:m for m in project['missions']}
    require({mid for layer in layers for mid in layer}==set(missions),'campaign_layers','include every source mission exactly once')
    layers=[sorted(layer) for layer in layers]
    change(project,'entry',layers[0][0],[])
    connections=[]
    for index,layer in enumerate(layers):
        all_ports=sorted((mid,name) for mid in layer for name in missions[mid]['exits'])
        ports=[(mid,name) for mid,name in all_ports
               if name!='clear' or len(missions[mid]['exits'])==1]
        if index==len(layers)-1:
            for mid,name in all_ports:change(missions[mid]['exits'],name,None,['missions',mid,'exits'])
            continue
        targets=layers[index+1]
        require(len(ports)>=len(targets),'campaign_layers.'+str(index),'not enough authored exits to reach every next-layer mission')
        # Every target gets a port before remaining ports choose freely. All
        # edges point one layer forward, so every route terminates at the finale.
        for j in range(len(ports)-1,0,-1):
            other=draw(seed,['campaign-layers',index,'ports',j],0,j)
            ports[j],ports[other]=ports[other],ports[j]
        for j,(mid,name) in enumerate(ports):
            target=targets[j] if j<len(targets) else targets[draw(seed,['campaign-layers',index,mid,name],0,len(targets)-1)]
            change(missions[mid]['exits'],name,target,['missions',mid,'exits'])
            connections.append(dict(mission=mid,exit=name,target=target))
        # Clear is a fallback when named native outcomes exist. It must not
        # be the only edge that makes a next-layer mission reachable.
        for mid in layer:
            names=sorted(name for name in missions[mid]['exits'] if name!='clear')
            if names:
                target=missions[mid]['exits'][names[0]]
                change(missions[mid]['exits'],'clear',target,['missions',mid,'exits'])
                connections.append(dict(mission=mid,exit='clear',target=target))
    return dict(layers=layers,opening=layers[0][0],finale=layers[-1][0],
                missions=len(missions),missions_per_route=len(layers),
                connections=sorted(connections,key=lambda c:(c['mission'],c['exit'])))
