"""Bounded arena boss definitions shared by project validation and route editing."""
from project import array, integer, obj, require


def validate_program(program, path='boss_program'):
    phases=program
    if isinstance(program,dict):
        obj(program,'phases'+(' patrol' if 'patrol' in program else '')+(' weak_points' if 'weak_points' in program else ''),path)
        require('patrol' in program or 'weak_points' in program,path,'object program needs patrol or weak points')
        phases=program['phases']
        if 'patrol' in program:
            patrol=program['patrol'];obj(patrol,'extent period',path+'.patrol')
            integer(patrol['extent'],1,512,path+'.patrol.extent')
            integer(patrol['period'],32,1024,path+'.patrol.period')
            require(patrol['period']%4==0,path+'.patrol.period','period must be divisible by four')
            require(4*patrol['extent']<=32*patrol['period'],path+'.patrol','speed exceeds 32 world units/tick')
        if 'weak_points' in program:
            parts=program['weak_points'];array(parts,path+'.weak_points',4)
            require(parts,path+'.weak_points','omit empty weak points')
            ids=set();volumes=[([0,0,0],120)]
            for i,part in enumerate(parts):
                at=f'{path}.weak_points[{i}]';obj(part,'id health radius offset',at)
                integer(part['id'],1,65535,at+'.id');integer(part['health'],1,1024,at+'.health')
                integer(part['radius'],16,96,at+'.radius');array(part['offset'],at+'.offset',3)
                require(len(part['offset'])==3,at,'expected XYZ offset')
                for v in part['offset']:integer(v,-512,512,at+'.offset')
                require(part['id'] not in ids,at,'duplicate weak point ID');ids.add(part['id'])
                for offset,radius in volumes:
                    require(sum((a-b)**2 for a,b in zip(offset,part['offset']))>(radius+part['radius']+1)**2,
                            at,'weak point overlaps core or another part')
                volumes.append((part['offset'],part['radius']))
    array(phases, path, 8)
    require(bool(phases), path, 'expected 1..8 phases; omit the field for the default sentry')
    ids = set()
    previous = 4097
    for index, phase in enumerate(phases):
        at = f'{path}[{index}]'
        obj(phase, 'id health windup recovery speed spread shots recovery_only', at)
        for name, maximum in (('id', 65535), ('health', 4096), ('windup', 120),
                              ('recovery', 120), ('speed', 128)):
            integer(phase[name], 1, maximum, at + '.' + name)
        integer(phase['spread'], 0, 512, at + '.spread')
        integer(phase['shots'], 1, 5, at + '.shots')
        require(phase['shots'] in (1, 3, 5), at + '.shots', 'expected 1, 3 or 5 shots')
        require((phase['shots'] == 1) == (phase['spread'] == 0), at + '.spread',
                'single shots require zero spacing; fans require positive spacing')
        require(type(phase['recovery_only']) is bool, at + '.recovery_only', 'expected boolean')
        require(phase['id'] not in ids, at + '.id', 'duplicate phase ID')
        require(phase['health'] < previous, at + '.health', 'thresholds must strictly decrease')
        ids.add(phase['id'])
        previous = phase['health']


def pulse_sentry():
    return [dict(id=i + 1, health=health, windup=windup, recovery=recovery,
                 speed=speed, spread=spread, shots=shots, recovery_only=True)
            for i, (health, windup, recovery, speed, spread, shots) in enumerate(
                ((360, 16, 20, 32, 0, 1), (240, 12, 16, 40, 128, 3), (120, 8, 12, 48, 128, 5)))]


def program_phases(program):
    return program['phases'] if isinstance(program,dict) else program


def patrol_sentry():
    return dict(phases=pulse_sentry(),patrol=dict(extent=96,period=120))


def shield_sentry():
    return dict(phases=pulse_sentry(),weak_points=[dict(id=i+11,health=40,radius=40,offset=[x,-16,-240]) for i,x in enumerate((-56,56))])


def terrain_ceiling(heights,x0,x1,z0,z1):
    from interior import surface_y
    cell=1024*256;result=0
    for cx in range(x0//cell,x1//cell+1):
        for cz in range(z0//cell,z1//cell+1):
            left,right=max(x0,cx*cell),min(x1,(cx+1)*cell)
            near,far=max(z0,cz*cell),min(z1,(cz+1)*cell)
            diagonal=(cx+cz+1)*cell
            points=[(x,z) for x in (left,right) for z in (near,far)]
            points += [(x,diagonal-x) for x in (left,right) if near<=diagonal-x<=far]
            points += [(diagonal-z,z) for z in (near,far) if left<=diagonal-z<=right]
            result=min(result,*(surface_y(heights,x,z) for x,z in points))
    return result


def validate_program_layout(program,mission,path):
    validate_program(program,path)
    if not isinstance(program,dict):return
    from fractions import Fraction
    from interior import surface_y
    patrol=program.get('patrol');period=patrol['period'] if patrol else 1
    heights=mission.get('terrain',[0]*81)
    def position(tick):
        x=0
        if patrol:
            quarter=period//4;t=tick%period
            ramp=t if t<quarter else 2*quarter-t if t<3*quarter else t-4*quarter
            numerator=ramp*patrol['extent']*256
            x=(abs(numerator)//quarter)*(1 if numerator>=0 else -1)
        return (x,surface_y(heights,x,0)-256*256,0)
    volumes=[dict(offset=[0,0,0],radius=120,label='patrol')] if patrol else []
    volumes += [dict(offset=p['offset'],radius=p['radius'],label=f'weak point {p["id"]}') for p in program.get('weak_points',[])]
    for volume in volumes:
        def part_position(tick):return tuple(a+b*256 for a,b in zip(position(tick),volume['offset']))
        previous=part_position(0);radius=volume['radius']
        for tick in range(period+1):
            current=part_position(tick)
            if volume['label']!='patrol':
                ceiling=terrain_ceiling(heights,min(previous[0],current[0])-radius*256,max(previous[0],current[0])+radius*256,
                    min(previous[2],current[2])-radius*256,max(previous[2],current[2])+radius*256)
                require(max(previous[1],current[1])+radius*256<ceiling,path,volume['label']+' intersects terrain')
            for solid in mission.get('interior',[]):
                enter,leave=Fraction(0),Fraction(1)
                for a,b,lo,hi in zip(previous,current,solid['minimum'],solid['maximum']):
                    lo=(lo-radius)*256;hi=(hi+radius)*256
                    if a==b:
                        if not lo<=a<=hi:leave=Fraction(-1);break
                    else:
                        near,far=sorted((Fraction(lo-a,b-a),Fraction(hi-a,b-a)))
                        enter=max(enter,near);leave=min(leave,far)
                require(enter>leave,path,f'{volume["label"]} intersects interior solid {solid["id"]}')
            previous=current
