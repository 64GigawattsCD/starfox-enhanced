"""Hidden, silent terrain movement, rendering and checkpoint regression batch."""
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
    args = parser.parse_args()
    exe, assets, output = (getattr(args, k).resolve() for k in ('exe', 'assets', 'output'))
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Use existing executable/assets and a new output directory.')
    output.mkdir(parents=True)
    with assets.open('rb') as source:
        manifest = struct.unpack_from('<I', source.read(12), 8)[0]
    rows = [f'SFE_COOP_INPUT_V1 ALL_RANGE_V1 {manifest}']
    for tick in range(160):
        p1 = p2 = 128 if tick == 0 else 0
        if tick >= 10:
            p1 = 2048 | (64 if tick < 40 else 0)
            p2 = 2048 | (256 if 40 <= tick < 65 else 0)
        rows.append(f'{tick} {p1} {p2}')
    replay = output / 'terrain.inputs'
    replay.write_text('\n'.join(rows) + '\n', encoding='ascii')
    env = os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
        env['SDL_JOYSTICK_' + driver] = '0'
    results = []

    def run(name, extra, ticks=160, recording=replay, load=None):
        capture, save = output / (name + '.bmp'), output / (name + '.sfe')
        with (output / (name + '.log')).open('w') as log:
            result = subprocess.run([str(exe), '--arena', str(assets), '--hidden',
                '--replay', str(recording), '--ticks', str(ticks), '--capture', str(capture),
                '--save', str(save), *(['--load', str(load)] if load else ['--terrain-hills']), *extra],
                cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = (output / (name + '.log')).read_text(errors='replace')
        match = re.search(r'arena_ticks=(\d+).*checksum=([0-9a-f]+) hidden=1', text)
        if result.returncode or not match or int(match[1]) != ticks:
            raise RuntimeError(f'{name} failed: {text[-2000:]}')
        data = save.read_bytes()
        if len(data) != 254 or struct.unpack_from('<H', data, 8)[0] != 3:
            raise RuntimeError('Terrain save format was not retained.')
        vehicles = [data[80], data[82]]
        heights = struct.unpack_from('<81H', data, 84)
        positions = [struct.unpack_from('<3i', data, offset) for offset in (32, 56)]
        for vehicle, (x, y, z) in zip(vehicles, positions):
            if vehicle == 2:
                cell = 1024 * 256
                qx, qz = x + 4096 * 256, z + 4096 * 256
                ix, iz = min(qx // cell, 7), min(qz // cell, 7)
                u, v = qx - ix * cell, qz - iz * cell
                a, b, c, d = (heights[iz * 9 + ix + i] for i in (0, 1, 9, 10))
                weighted = a*(cell-u-v)+b*u+c*v if u+v <= cell else d*(u+v-cell)+c*(cell-u)+b*(cell-v)
                if y != -(weighted * 256 // cell) - 24 * 256:
                    raise RuntimeError('Walker left the saved terrain surface.')
        receipt = dict(case=name, ticks=ticks, state=match[2], vehicles=vehicles, positions=positions,
            capture=hashlib.sha256(capture.read_bytes()).hexdigest(), save=hashlib.sha256(data).hexdigest())
        results.append(receipt)
        print(json.dumps(receipt), flush=True)
        return receipt

    reference = run('software-60', ['--fps', '60'])
    if reference['vehicles'] != [2, 2] or reference['positions'][0] == reference['positions'][1]:
        raise RuntimeError('Both independent walkers were not retained.')
    for name, extra in [('software-30', ['--fps', '30']),
                        ('software-120-stalls', ['--fps', '120', '--stalls', '--pause-at-frame', '40', '--pause-frames', '17']),
                        ('software-240', ['--fps', '240']), ('gpu-60', ['--fps', '60', '--gpu'])]:
        compared = run(name, extra)
        if any(compared[key] != reference[key] for key in ('state', 'capture', 'save')):
            raise RuntimeError(name + ' diverged from the reference.')
    run('midwalk', ['--fps', '60'], ticks=70)
    resumed = run('resumed', ['--fps', '120', '--stalls'], load=output / 'midwalk.sfe')
    if any(resumed[key] != reference[key] for key in ('state', 'capture', 'save')):
        raise RuntimeError('Terrain checkpoint continuation diverged.')
    takeoff = list(rows)
    fields = takeoff[121].split()
    takeoff[121] = f'120 {int(fields[1]) | 128} {int(fields[2]) | 128}'
    takeoff_path = output / 'takeoff.inputs'
    takeoff_path.write_text('\n'.join(takeoff) + '\n', encoding='ascii')
    airborne = run('takeoff', ['--fps', '60'], recording=takeoff_path)
    if airborne['vehicles'] != [0, 0]:
        raise RuntimeError('Both terrain walkers failed to return to flight.')
    (output / 'receipt.json').write_text(json.dumps(dict(runs=results, matched=True), indent=2) + '\n')


if __name__ == '__main__':
    main()
