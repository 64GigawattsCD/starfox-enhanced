"""Bounded arena boss definitions shared by project validation and route editing."""
from project import array, integer, obj, require


def validate_program(program, path='boss_program'):
    phases=program
    if isinstance(program,dict):
        obj(program,'phases patrol',path)
        phases=program['phases'];patrol=program['patrol']
        obj(patrol,'extent period',path+'.patrol')
        integer(patrol['extent'],1,512,path+'.patrol.extent')
        integer(patrol['period'],32,1024,path+'.patrol.period')
        require(patrol['period']%4==0,path+'.patrol.period','period must be divisible by four')
        require(4*patrol['extent']<=32*patrol['period'],path+'.patrol','speed exceeds 32 world units/tick')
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


def validate_program_layout(program,mission,path):
    validate_program(program,path)
    if not isinstance(program,dict) or not mission.get('interior'):return
    from fractions import Fraction
    from interior import surface_y
    patrol=program['patrol'];quarter=patrol['period']//4
    heights=mission.get('terrain',[0]*81)
    def position(tick):
        t=tick%patrol['period']
        ramp=t if t<quarter else 2*quarter-t if t<3*quarter else t-4*quarter
        numerator=ramp*patrol['extent']*256
        x=(abs(numerator)//quarter)*(1 if numerator>=0 else -1)
        return (x,surface_y(heights,x,0)-256*256,0)
    previous=position(0)
    for tick in range(1,patrol['period']+1):
        current=position(tick)
        for solid in mission['interior']:
            enter,leave=Fraction(0),Fraction(1)
            for a,b,lo,hi in zip(previous,current,solid['minimum'],solid['maximum']):
                lo=(lo-120)*256;hi=(hi+120)*256
                if a==b:
                    if not lo<=a<=hi:leave=Fraction(-1);break
                else:
                    near,far=sorted((Fraction(lo-a,b-a),Fraction(hi-a,b-a)))
                    enter=max(enter,near);leave=min(leave,far)
            require(enter>leave,path,f'patrol intersects interior solid {solid["id"]}')
        previous=current
