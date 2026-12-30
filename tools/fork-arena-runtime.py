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
    rows = [f'SFE_COOP_INPUT_V1 ALL_RANGE_V1 {manifest}']
    for tick in range(120):
        p1 = (256 if tick < 90 else 512) | (64 if tick < 16 else 0)
        p2 = (512 if tick < 50 else 256) | (16384 if tick < 24 else 0)
        if 25 <= tick < 35:
            p1 |= 2048
        if 60 <= tick < 75:
            p2 |= 1024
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
            completed = subprocess.run([str(exe), '--arena', str(assets), '--hidden', *options],
                cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                timeout=180, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = (output / f'{name}.log').read_text(errors='replace')
        match = re.search(r'arena_ticks=(\d+) frames=(\d+) paused_frames=(\d+) checksum=([0-9a-f]+) hidden=1 renderer=software', text)
        result = {'case': name, 'exit': completed.returncode, 'seconds': round(time.monotonic()-started, 2)}
        if match:
            result.update(ticks=int(match[1]), frames=int(match[2]), paused_frames=int(match[3]), checksum=match[4])
        results.append(result)
        if success and (completed.returncode or not match):
            raise RuntimeError(f'{name} failed; see {name}.log')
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
            result = run(name, ['--replay', str(replay), '--fps', str(fps), '--capture', str(capture), *extra])
            if result['ticks'] != 120:
                raise RuntimeError('Replay did not consume all ticks')
            if extra and result['paused_frames'] != 9:
                raise RuntimeError('Scheduled pause not exercised')
            traces.append(result['checksum'])
            captures.append(hashlib.sha256(capture.read_bytes()).hexdigest())
        if len(set(traces)) != 1 or len(set(captures)) != 1:
            raise RuntimeError('Presentation rate/pause/stalls changed final flight state or frame')
        recording = output / 'neutral.inputs'
        neutral = run('record', ['--ticks', '12', '--record', str(recording)])
        restored = run('record-replay', ['--replay', str(recording), '--fps', '120'])
        if neutral['checksum'] != restored['checksum'] or restored['ticks'] != 12:
            raise RuntimeError('Recorded controls did not reproduce flight state')
        wrong = output / 'wrong.inputs'
        wrong.write_text('SFE_COOP_INPUT_V1 LEVEL1_1 0\n0 0 0\n', encoding='ascii')
        run('wrong-replay', ['--ticks', '1', '--replay', str(wrong)], success=False)
        receipt = {'passed': True, 'results': results, 'final_capture_sha256': captures[0],
                   'scope': 'Desktop software arena replay; no physical-controller, GPU, combat or campaign proof.'}
    except Exception as error:
        receipt = {'passed': False, 'results': results, 'error': str(error)}
    (output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(receipt, indent=2))
    return 0 if receipt['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
