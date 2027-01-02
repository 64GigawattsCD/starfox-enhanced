"""Hidden, silent two-walker combat, cadence, renderer and checkpoint checks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('exe', 'assets', 'output'):
        parser.add_argument('--' + key, type=Path, required=True)
    parser.add_argument('--motion', action='store_true', help='Exercise moving articulated walkers instead of the stationary boss clear')
    parser.add_argument('--terrain', action='store_true', help='Fight above the terrain-hills preset')
    parser.add_argument('--ship-classes',action='store_true',help='Use Interceptor P1 and Sentinel P2')
    args = parser.parse_args()
    exe, assets, output = (getattr(args, k).resolve() for k in ('exe', 'assets', 'output'))
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Use the existing executable/assets and a new output directory.')
    output.mkdir(parents=True)
    with assets.open('rb') as source:
        manifest = struct.unpack_from('<I', source.read(12), 8)[0]
    identity='ALL_RANGE_BOSS_V1'+('_SHIPS_V1_1_2' if args.ship_classes else '')
    rows = [f'SFE_COOP_INPUT_V1 {identity} {manifest}']
    ending = 122 if args.motion else 120
    for tick in range(ending):
        # Both land, then independently aim at different elevations and fire.
        masks = []
        for pilot in range(2):
            mask = 128 if tick == 0 else 0
            if tick >= 15:
                mask |= 16384  # plant feet / vertical aiming
            if 15 <= tick < (23 if args.terrain else 21) + pilot:
                mask |= 2048
            if tick >= (26 if args.terrain else 22):
                mask |= 32768
            if args.motion and tick >= 15:
                mask = (2048 | (64 if tick < 40 else 0)) if pilot == 0 else (1024 | 256)
            masks.append(mask)
        rows.append(f'{tick} {masks[0]} {masks[1]}')
    replay = output / 'walkers.inputs'
    replay.write_text('\n'.join(rows) + '\n', encoding='ascii')
    env = os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
        env['SDL_JOYSTICK_' + driver] = '0'
    results = []

    def run(name, extra, ticks=ending, recording=replay):
        capture, save = output / (name + '.bmp'), output / (name + '.sfe')
        with (output / (name + '.log')).open('w') as log:
            result = subprocess.run([str(exe), '--arena', str(assets), '--boss', '--hidden',
                '--replay', str(recording), '--ticks', str(ticks), '--capture', str(capture),
                '--save', str(save), *(['--p1-ship','interceptor','--p2-ship','sentinel'] if args.ship_classes and '--load' not in extra else []), *(['--terrain-hills'] if args.terrain and '--load' not in extra else []), *(['--require-clear'] if ticks == ending and not args.motion else []), *extra],
                cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = (output / (name + '.log')).read_text(errors='replace')
        match = re.search(r'arena_ticks=(\d+).*checksum=([0-9a-f]+) hidden=1', text)
        if result.returncode or not match or int(match[1]) != ticks:
            raise RuntimeError(f'{name} failed: {text[-2000:]}')
        data = save.read_bytes()
        version = struct.unpack_from('<H', data, 8)[0]
        offset=3 if version==8 else 0
        layout=data[24] if version==8 else version
        if args.ship_classes and (version!=8 or data[25:27]!=bytes([1,2])):raise RuntimeError('Ship class identity was not saved')
        vehicles = [data[80+offset], data[82+offset]] if layout >= 2 else [0, 0]
        receipt = dict(case=name, ticks=ticks, state=match[2], vehicles=vehicles,
                       capture=hashlib.sha256(capture.read_bytes()).hexdigest(),
                       save=hashlib.sha256(data).hexdigest())
        results.append(receipt)
        print(json.dumps(receipt), flush=True)
        return receipt

    reference = run('software-60', ['--fps', '60'])
    if reference['vehicles'] != [2, 2]:
        raise RuntimeError('The clear did not retain both walkers.')
    for name, extra in [('software-30', ['--fps', '30']),
                        ('software-120-stalls', ['--fps', '120', '--stalls', '--pause-at-frame', '40', '--pause-frames', '17']),
                        ('software-240', ['--fps', '240']), ('gpu-60', ['--fps', '60', '--gpu'])]:
        compared = run(name, extra)
        if any(compared[key] != reference[key] for key in ('state', 'capture', 'save')):
            raise RuntimeError(name + ' diverged from the reference.')
    if args.terrain and not args.motion:
        retried = run('retry', ['--fps', '60', '--retry-on-clear'])
        if any(retried[key] != reference[key] for key in ('state', 'capture', 'save')):
            raise RuntimeError('Terrain retry did not reproduce a fresh encounter.')
        if 'arena_retry count=1' not in (output / 'retry.log').read_text():
            raise RuntimeError('Terrain retry did not execute.')
    run('midfight', ['--fps', '60'], ticks=30)
    resumed = run('resumed', ['--fps', '120', '--stalls', '--load', str(output / 'midfight.sfe')])
    if any(resumed[key] != reference[key] for key in ('state', 'capture', 'save')):
        raise RuntimeError('Walker checkpoint continuation diverged.')
    takeoff = list(rows)
    parts = takeoff[91].split()
    takeoff[91] = f'90 {int(parts[1]) | 128} {int(parts[2]) | 128}'
    takeoff_path = output / 'takeoff.inputs'
    takeoff_path.write_text('\n'.join(takeoff) + '\n', encoding='ascii')
    airborne = run('takeoff', ['--fps', '60'], recording=takeoff_path)
    if airborne['vehicles'] != [0, 0]:
        raise RuntimeError('Both walkers failed to return to flight.')
    (output / 'receipt.json').write_text(json.dumps(dict(runs=results, matched=True,
        scenario='articulated-motion' if args.motion else 'walker-boss-clear', terrain=args.terrain), indent=2) + '\n')


if __name__ == '__main__':
    main()
