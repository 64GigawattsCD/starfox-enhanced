"""Build a native EX mission followed by the two-player sentry arena."""
import argparse
import json
from pathlib import Path
from example import build as build_stage
from compile import encode
from native import read_bundle
from project import require


def build(bundle, campaign_id='ex-arena-route', terrain=False, interior=False, pulse=False, patrol=False,shields=False,lock_on=False,mechs=False,ground=False):
    require(sum(bool(v) for v in (pulse,patrol,shields))<=1,'preset','choose one boss preset')
    require(not (ground and (mechs or terrain or interior)),'preset','ground pair needs flat open ground')
    require(not (mechs and (terrain or interior)),'preset','starting mech pair needs flat open ground; author other layouts in Routes')
    require(not (terrain and interior),'preset','choose hills or the flat training room')
    project, _, report = build_stage(bundle, campaign_id)
    project['title'] = 'Co-op rail and arena route'
    project['players'] = [2]
    project['required_mechanics'].append('arena-sentry')
    for name in project['missions'][0]['exits']:
        project['missions'][0]['exits'][name] = 'sentry-arena'
    project['missions'].append(dict(id='sentry-arena', kind='arena-sentry', start_symbol='',
                                    exits={'clear': None}, records=[]))
    if mechs:
        from mechs import cradle_pair
        project['required_mechanics'].append('dockable-mechs');project['missions'][-1]['mechs']=cradle_pair()
        project['revision']=max(project.get('revision',1),2)
        project['title']='Dockable Mech Assault'
        project['missions'][-1]['briefing']='Dock into a mech with Transform. Defeat the sentry together. Eject with Transform to fly independently.'
    if ground:
        from mechs import ground_pair
        sites,entry=ground_pair();project['required_mechanics'].append('dockable-ground')
        project['missions'][-1].update(mechs=sites,ground_entry=entry)
        project['revision']=max(project.get('revision',1),3);project['title']='Mixed Ground Assault'
        project['missions'][-1]['briefing']='Dock into a mech or tank. Drive with the left stick; aim the tank with the right stick. Defeat the sentry together.'
    if lock_on:
        project['required_mechanics'].append('arena-lock-on');project['missions'][-1]['lock_on']=True
    if terrain:
        project['required_mechanics'].append('arena-terrain')
        project['missions'][-1]['terrain']=[(4-abs(x-4))*48+(4-abs(z-4))*64 for z in range(9) for x in range(9)]
    if interior:
        from interior import training_room
        project['required_mechanics'].append('arena-interior')
        project['missions'][-1]['interior']=training_room()
    if pulse or patrol or shields:
        from arena_boss import pulse_sentry,patrol_sentry,shield_sentry
        project['required_mechanics'].append('arena-boss-program')
        project['missions'][-1]['boss_program']=shield_sentry() if shields else patrol_sentry() if patrol else pulse_sentry()
    image, symbols, manifest = read_bundle(bundle, 'ex')
    packed = encode(project, image, manifest, symbols)
    metadata=dict(recipe='native-to-arena', terrain=terrain, interior=interior, pulse=pulse, pack_bytes=len(packed),
        base=project['base'], native_template=report,
        scope='One authored native stage followed by the original sentry arena; not the full campaign goal.')
    if patrol:metadata['patrol']=True
    if shields:metadata['shields']=True
    if lock_on:metadata['lock_on']=True
    if mechs:metadata['mechs']=True
    if ground:metadata['ground']=True
    return project,packed,metadata


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--id', default='ex-arena-route')
    parser.add_argument('--terrain', action='store_true', help='Author the sentry arena with editable hills')
    parser.add_argument('--interior', action='store_true', help='Author the two-door walker training room')
    parser.add_argument('--pulse-sentry', action='store_true', help='Author three telegraphed boss phases')
    parser.add_argument('--patrol-sentry', action='store_true', help='Author moving telegraphed boss phases')
    parser.add_argument('--shield-sentry', action='store_true', help='Author independently damageable shield parts')
    parser.add_argument('--ground-pair',action='store_true',help='Author a mixed mech/tank encounter and core entry positions')
    parser.add_argument('--mechs',action='store_true',help='Author two persistent dockable mech bodies')
    parser.add_argument('--lock-on', action='store_true', help='Enable independent targeting for the arena mission')
    args = parser.parse_args()
    try:
        require(not args.output.exists(), 'output', 'choose a new directory')
        project, packed, report = build(args.bundle, args.id, args.terrain, args.interior, args.pulse_sentry, args.patrol_sentry, args.shield_sentry,args.lock_on,args.mechs,args.ground_pair)
        args.output.mkdir(parents=True)
        (args.output / 'project.json').write_text(json.dumps(project, indent=2)+'\n', encoding='utf-8')
        (args.output / 'report.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
        (args.output / 'campaign.sfcp').write_bytes(packed)
        print(f"Built {project['id']}: {len(packed)} bytes")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error)+'\n')


if __name__ == '__main__':
    main()
