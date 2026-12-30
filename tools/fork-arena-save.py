"""Compare saved arena continuation with uninterrupted hidden/silent play."""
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
    for name in ('exe', 'assets', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    exe, assets, output = (getattr(args, key).resolve() for key in ('exe', 'assets', 'output'))
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Supply existing executable/assets and a fresh output directory.')
    output.mkdir(parents=True)
    with assets.open('rb') as source:
        manifest = struct.unpack_from('<I', source.read(12), 8)[0]
    env = os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
        env['SDL_JOYSTICK_' + driver] = '0'
    results = []

    def run(name, options, success=True):
        log_path = output / (name + '.log')
        with log_path.open('w') as log:
            result = subprocess.run([str(exe), '--arena', str(assets), '--hidden', *options],
                cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                timeout=180, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = log_path.read_text(errors='replace')
        match = re.search(r'arena_ticks=(\d+).*checksum=([0-9a-f]+) hidden=1', text)
        row = {'case': name, 'exit': result.returncode}
        if match:
            row.update(ticks=int(match[1]), checksum=match[2])
        results.append(row)
        if success and (result.returncode or not match):
            raise RuntimeError(f'{name}: expected valid continuation; inspect log')
        if not success and result.returncode == 0:
            raise RuntimeError(f'{name}: invalid input accepted')
        return row, text

    try:
        cases = (
            ('midfight', True, 30, 120, (49152, 32768)),
            ('p1-respawn', True, 220, 600, (16384, 256)),
            ('p2-respawn', True, 250, 600, (512, 16384)),
            ('flight', False, 40, 120, (512 | 2048, 256 | 1024)),
        )
        for name, boss, split, end, masks in cases:
            mode = ['--boss'] if boss else []
            identity = 'ALL_RANGE_BOSS_V1' if boss else 'ALL_RANGE_V1'
            replay = output / (name + '.inputs')
            replay.write_text(f'SFE_COOP_INPUT_V1 {identity} {manifest}\n' +
                ''.join(f'{tick} {masks[0]} {masks[1]}\n' for tick in range(end)), encoding='ascii')
            common = [*mode, '--replay', str(replay)]
            before = output / (name + '.save')
            full_image, resumed_image = (output / (name + suffix + '.bmp') for suffix in ('-full', '-resumed'))
            full, _ = run(name + '-full', [*common, '--capture', str(full_image)])
            prefix, saved_log = run(name + '-save', [*common, '--ticks', str(split), '--save', str(before)])
            if prefix['ticks'] != split or f'arena_saved tick={split}' not in saved_log:
                raise RuntimeError('Checkpoint written at wrong tick')
            data = before.read_bytes()
            if len(data) != (3600 if boss else 88):
                raise RuntimeError('Unexpected checkpoint format size')
            resumed, load_log = run(name + '-resume', [*common, '--load', str(before), '--fps', '120',
                '--stalls', '--pause-at-frame', '13', '--pause-frames', '9', '--capture', str(resumed_image)])
            if f'arena_loaded tick={split}' not in load_log or resumed['ticks'] != end or resumed['checksum'] != full['checksum']:
                raise RuntimeError('Loaded continuation changed state or tick sequence')
            if full_image.read_bytes() != resumed_image.read_bytes():
                raise RuntimeError('Loaded continuation changed final frame')
            resumed['capture_sha256'] = hashlib.sha256(resumed_image.read_bytes()).hexdigest()
            if name.startswith('p1') and 'player=1 event=respawn hp=100 reserves=1' not in load_log:
                raise RuntimeError('P1 loaded countdown failed to respawn')
            if name.startswith('p2') and 'player=2 event=respawn hp=100 reserves=1' not in load_log:
                raise RuntimeError('P2 loaded countdown failed to respawn')
        checkpoint = output / 'midfight.save'
        original_bytes = checkpoint.read_bytes()
        run('existing-save', ['--boss', '--ticks', '1', '--save', str(checkpoint)], False)
        if checkpoint.read_bytes() != original_bytes:
            raise RuntimeError('Existing save was overwritten')
        run('wrong-mode', ['--ticks', '100', '--load', str(checkpoint)], False)
        run('past-end', ['--boss', '--ticks', '30', '--load', str(checkpoint)], False)
        run('loaded-recording', ['--boss', '--ticks', '100', '--load', str(checkpoint),
            '--record', str(output / 'invalid.inputs')], False)
        if (output / 'invalid.inputs').exists():
            raise RuntimeError('Rejected load/record created an output')
        for name, mutate in (
            ('truncated', lambda b: b[:100]),
            ('corrupt', lambda b: b[:100] + bytes([b[100] ^ 1]) + b[101:]),
            ('wrong-manifest', lambda b: b[:16] + bytes([b[16] ^ 1]) + b[17:]),
        ):
            bad = output / (name + '.save')
            bad.write_bytes(mutate(original_bytes))
            run(name, ['--boss', '--ticks', '100', '--load', str(bad)], False)
        receipt = {'passed': True, 'results': results,
            'scope': 'Versioned software arena persistence: flight, midfight and both respawn countdowns; no campaign save integration.'}
    except Exception as error:
        receipt = {'passed': False, 'results': results, 'error': str(error)}
    (output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(receipt, indent=2))
    return 0 if receipt['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
