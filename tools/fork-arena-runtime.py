"""Exercise the opt-in desktop arena with hidden, silent deterministic replays."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'assets', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--boss', action='store_true', help='Exercise owned fire, sentry damage and clear')
    parser.add_argument('--gpu', action='store_true', help='Use GPU model geometry with readback composition')
    parser.add_argument('--ship-classes',action='store_true',help='Use Interceptor P1 and Sentinel P2')
    args = parser.parse_args()
    exe, assets, output = (getattr(args, key).resolve() for key in ('exe', 'assets', 'output'))
    if not exe.is_file() or not assets.is_file():
        parser.error('Existing executable and user asset companion required.')
    if output.exists():
        parser.error('Use a fresh validation directory; existing receipts are retained.')
    output.mkdir(parents=True)
    with assets.open('rb') as source:
        header = source.read(12)
    if len(header) != 12:
        parser.error('Truncated asset companion.')
    manifest = struct.unpack_from('<I', header, 8)[0]
    replay = output / 'flight.inputs'
    identity = 'ALL_RANGE_BOSS_V1' if args.boss else 'ALL_RANGE_V1'
    if args.ship_classes:identity+='_SHIPS_V1_1_2'
    rows = [f'SFE_COOP_INPUT_V1 {identity} {manifest}']
    for tick in range(120):
        p1 = (256 if tick < 90 else 512) | (64 if tick < 16 else 0)
        p2 = (512 if tick < 50 else 256) | (16384 if tick < 24 else 0)
        if 25 <= tick < 35:
            p1 |= 2048
        if 60 <= tick < 75:
            p2 |= 1024
        if args.boss:
            p1, p2 = 32768 | 16384, 32768
            if tick == 0:
                p1 |= 256
                p2 |= 512
            if tick == 3:
                p1 |= 512
                p2 |= 256
        rows.append(f'{tick} {p1} {p2}')
    replay.write_text('\n'.join(rows) + '\n', encoding='ascii')
    env = os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
        env['SDL_JOYSTICK_' + driver] = '0'
    results = []

    def run(name, options, success=True):
        started = time.monotonic()
        with (output / f'{name}.log').open('w') as log:
            completed = subprocess.run([str(exe), '--arena', str(assets), '--hidden',
                *(['--p1-ship','interceptor','--p2-ship','sentinel'] if args.ship_classes else []), *(['--boss'] if args.boss else []), *(['--gpu'] if args.gpu else []), *options],
                cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                timeout=180, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = (output / f'{name}.log').read_text(errors='replace')
        match = re.search(r'arena_ticks=(\d+) frames=(\d+) paused_frames=(\d+) checksum=([0-9a-f]+) hidden=1 renderer=software', text)
        result = {'case': name, 'exit': completed.returncode, 'seconds': round(time.monotonic()-started, 2)}
        if match:
            result.update(ticks=int(match[1]), frames=int(match[2]), paused_frames=int(match[3]), checksum=match[4])
        boss = re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+) hp1=(\d+) hp2=(\d+)', text)
        if boss:
            result['boss'] = dict(zip(('health', 'clear_tick', 'damage1', 'damage2', 'hp1', 'hp2'), map(int, boss.groups())))
        results.append(result)
        if success and (completed.returncode or not match):
            raise RuntimeError(f'{name} failed; see {name}.log')
        if success and args.gpu and 'arena_geometry=gpu driver=' not in text:
            raise RuntimeError(f'{name} did not select GPU geometry')
        if not success and completed.returncode == 0:
            raise RuntimeError(f'{name} incorrectly accepted invalid input')
        return result

    try:
        traces = []
        captures = []
        for name, fps, extra in (
            ('60fps', 60, []), ('30fps', 30, []),
            ('120fps-stalls-pause', 120, ['--stalls', '--pause-at-frame', '13', '--pause-frames', '9'])):
            capture = output / f'{name}.bmp'
            if args.boss:
                extra = [*extra, '--require-clear']
            result = run(name, ['--replay', str(replay), '--fps', str(fps), '--capture', str(capture), *extra])
            if result['ticks'] != 120:
                raise RuntimeError('Replay did not consume all ticks')
            if 'pause' in name and result['paused_frames'] != 9:
                raise RuntimeError('Scheduled pause not exercised')
            if args.boss and (not result.get('boss') or not result['boss']['hp1'] or not result['boss']['hp2']):
                raise RuntimeError('Arena clear did not retain both living pilots')
            traces.append(result['checksum'])
            captures.append(hashlib.sha256(capture.read_bytes()).hexdigest())
        if len(set(traces)) != 1 or len(set(captures)) != 1:
            raise RuntimeError('Presentation rate/pause/stalls changed final flight state or frame')
        recording = output / 'neutral.inputs'
        neutral = run('record', ['--ticks', '12', '--record', str(recording)])
        restored = run('record-replay', ['--replay', str(recording), '--fps', '120'])
        if neutral['checksum'] != restored['checksum'] or restored['ticks'] != 12:
            raise RuntimeError('Recorded controls did not reproduce flight state')
        if args.ship_classes:
            mismatch=output/'class-mismatch.inputs'
            mismatch.write_text(recording.read_text().replace('_SHIPS_V1_1_2',''),encoding='ascii')
            run('class-mismatch',['--replay',str(mismatch)],success=False)
        wrong = output / 'wrong.inputs'
        wrong.write_text('SFE_COOP_INPUT_V1 LEVEL1_1 0\n0 0 0\n', encoding='ascii')
        run('wrong-replay', ['--ticks', '1', '--replay', str(wrong)], success=False)
        if args.boss:
            run('midfight', ['--replay', str(replay), '--ticks', '30', '--capture', str(output / 'midfight.bmp')])
            no_fire = output / 'no-fire.inputs'
            no_fire.write_text(f'SFE_COOP_INPUT_V1 {identity} {manifest}\n' + ''.join(f'{tick} 0 0\n' for tick in range(120)), encoding='ascii')
            negative = run('no-fire-clear', ['--replay', str(no_fire), '--require-clear'], success=False)
            if negative.get('boss', {}).get('health') != 240:
                raise RuntimeError('No-fire negative did not preserve full boss health')
        receipt = {'passed': True, 'results': results, 'final_capture_sha256': captures[0],
                   'geometry': 'gpu-readback' if args.gpu else 'software',
                   'scope': ('Desktop sentry combat with two-player damage and clear.' if args.boss else 'Desktop flight replay.') +
                            ' Selected geometry only; no physical-controller or campaign proof. GPU mode uses CPU composition/readback.'}
    except Exception as error:
        receipt = {'passed': False, 'results': results, 'error': str(error)}
    (output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(receipt, indent=2))
    return 0 if receipt['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
