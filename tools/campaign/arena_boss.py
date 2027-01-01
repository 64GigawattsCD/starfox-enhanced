"""Bounded arena boss definitions shared by project validation and route editing."""
from project import array, integer, obj, require


def validate_program(phases, path='boss_program'):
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
