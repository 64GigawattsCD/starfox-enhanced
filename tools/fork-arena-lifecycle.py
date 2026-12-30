"""Check rendered arena respawns and fresh retries using input-only replays."""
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
    parser.add_argument('--gpu', action='store_true', help='Use GPU geometry with readback composition')
    parser.add_argument('--walker', action='store_true', help='Land the exposed pilot; verify walker death and checkpointed return to flight')
    parser.add_argument('--terrain', action='store_true', help='Use the terrain-hills preset')
    parser.add_argument('--interior', action='store_true', help='Walk through the two-door training room before natural death')
    args = parser.parse_args()
    if args.interior and args.terrain:
        parser.error('The training interior uses flat terrain')
    if args.interior:
        args.walker = True
    exe, assets, output = (getattr(args, key).resolve() for key in ('exe', 'assets', 'output'))
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Supply existing executable/assets and a fresh output directory.')
    output.mkdir(parents=True)
    with assets.open('rb') as source:
        header = source.read(12)
    manifest = struct.unpack_from('<I', header, 8)[0]
    env = os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
        env['SDL_JOYSTICK_' + driver] = '0'
    results = []

    def run(name, rows, fps=60, extra=()):
        folder = output / name
        folder.mkdir()
        replay = folder / 'controls.inputs'
        replay.write_text(f'SFE_COOP_INPUT_V1 ALL_RANGE_BOSS_V1 {manifest}\n' +
                          ''.join(f'{tick} {p1} {p2}\n' for tick, (p1, p2) in enumerate(rows)), encoding='ascii')
        command = [str(exe), '--arena', str(assets), '--boss', '--hidden', '--replay', str(replay),
                   '--fps', str(fps), '--capture', str(folder / 'final.bmp'), '--save', str(folder / 'final.sfe'),
                   *(['--gpu'] if args.gpu else []), *(['--terrain-hills'] if args.terrain and '--load' not in extra else []),
                   *(['--interior-room'] if args.interior and '--load' not in extra else []), *extra]
        with (folder / 'runtime.log').open('w') as log:
            completed = subprocess.run(command, cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                timeout=180, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        text = (folder / 'runtime.log').read_text(errors='replace')
        summary = re.search(r'arena_ticks=(\d+).*checksum=([0-9a-f]+) hidden=1 renderer=software', text)
        events = [dict(tick=int(tick), player=int(player), event=event, hp=int(hp), reserves=int(reserves))
                  for tick, player, event, hp, reserves in re.findall(
                      r'arena_lifecycle tick=(\d+) player=(\d+) event=(down|respawn) hp=(\d+) reserves=(\d+)', text)]
        result = {'case': name, 'exit': completed.returncode, 'events': events}
        if summary:
            result.update(ticks=int(summary[1]), checksum=summary[2])
        capture = folder / 'final.bmp'
        if capture.is_file():
            result['capture_sha256'] = hashlib.sha256(capture.read_bytes()).hexdigest()
        results.append(result)
        if completed.returncode or not summary or int(summary[1]) != len(rows):
            raise RuntimeError(f'{name} failed; inspect its runtime.log')
        if args.gpu and 'arena_geometry=gpu driver=' not in text:
            raise RuntimeError(f'{name} did not select GPU geometry')
        return result, text

    try:
        lifecycle_results = []
        for name, player, fps, extra in (
            ('p1-respawn', 1, 60, []),
            ('p1-respawn-stalls', 1, 120, ['--stalls', '--pause-at-frame', '13', '--pause-frames', '9']),
            ('p2-respawn', 2, 60, [])):
            rows = [(16384, 256) if player == 1 else (512, 16384)] * 600
            if args.walker:
                rows[0] = (rows[0][0] | (128 if player == 1 else 0),
                           rows[0][1] | (128 if player == 2 else 0))
            if args.interior:
                rows=[]
                for tick in range(600):
                    exposed=128 if tick==0 else 0
                    if 15<=tick<145:exposed|=2048
                    if tick>=145:exposed|=16384
                    rows.append((exposed,256) if player==1 else (512,exposed))
            directory = output / name / 'lifecycle'
            result, _ = run(name, rows, fps, [*extra, '--require-respawn', str(player), '--lifecycle-captures', str(directory)])
            deaths = [event for event in result['events'] if event['player'] == player and event['event'] == 'down']
            respawns = [event for event in result['events'] if event['player'] == player and event['event'] == 'respawn']
            if not deaths or not respawns or respawns[0]['tick'] - deaths[0]['tick'] != 60:
                raise RuntimeError(f'{name}: natural death/rejoin interval incorrect')
            if deaths[0]['hp'] != 0 or respawns[0]['hp'] != 100 or deaths[0]['reserves'] != 1 or respawns[0]['reserves'] != 1:
                raise RuntimeError(f'{name}: health/reserve transition incorrect')
            for event in ('down', 'respawn'):
                data = (directory / f'p{player}-{event}.bmp').read_bytes()
                if data[:2] != b'BM' or struct.unpack_from('<ii', data, 18) != (448, 192):
                    raise RuntimeError(f'{name}: missing complete split-view lifecycle capture')
            lifecycle_results.append(result)
            if args.walker and name in ('p1-respawn', 'p2-respawn'):
                saved_tick = deaths[0]['tick'] + 5
                prefix_name = name + '-checkpoint'
                run(prefix_name, rows[:saved_tick])
                saved = output / prefix_name / 'final.sfe'
                data = saved.read_bytes()
                # Versions 2/3 retain vehicle records; version 3 then carries 81 heights.
                version = struct.unpack_from('<H', data, 8)[0]
                if version != (4 if args.interior else 3 if args.terrain else 2) or data[80 + (player-1)*2] != 2:
                    raise RuntimeError('Checkpoint did not preserve the disabled walker.')
                combat_offset = 247 + 14*data[246] if version == 4 else 246 if version == 3 else 84
                health = [struct.unpack_from('<H', data, combat_offset + p*21)[0] for p in range(2)]
                if health[player-1] != 0 or health[2-player] == 0:
                    raise RuntimeError('Walker checkpoint lost the live partner or death state.')
                resumed, _ = run(name + '-resumed', rows, 120, ['--load', str(saved), '--stalls', '--require-respawn', str(player)])
                expected_events = [event for event in result['events'] if event['tick'] > saved_tick]
                if (resumed['events'], resumed['checksum'], resumed['capture_sha256']) != (
                        expected_events, result['checksum'], result['capture_sha256']):
                    raise RuntimeError('Walker respawn checkpoint continuation diverged.')
                if (output / (name + '-resumed') / 'final.sfe').read_bytes() != (output / name / 'final.sfe').read_bytes():
                    raise RuntimeError('Walker respawn checkpoint bytes diverged.')
        if (lifecycle_results[0]['events'], lifecycle_results[0]['checksum'], lifecycle_results[0]['capture_sha256']) != (
                lifecycle_results[1]['events'], lifecycle_results[1]['checksum'], lifecycle_results[1]['capture_sha256']):
            raise RuntimeError('Pause/stalls/FPS changed lifecycle event ticks or final state/frame')
        if not args.walker:
            clear_inputs = [(32768 | 16384, 32768)] * 120
            fresh, _ = run('fresh-clear', clear_inputs, extra=['--require-clear'])
            retried, log = run('retry-clear', clear_inputs, extra=['--require-clear', '--retry-on-clear'])
            if 'arena_retry count=1 health=100,100 reserves=2,2 boss=240' not in log:
                raise RuntimeError('Retry did not reset health, reserves and boss')
            if fresh['checksum'] != retried['checksum'] or fresh['capture_sha256'] != retried['capture_sha256']:
                raise RuntimeError('Retried encounter differs from a fresh encounter')
        receipt = {'passed': True, 'results': results, 'terrain': args.terrain, 'interior': args.interior, 'geometry': 'gpu-readback' if args.gpu else 'software',
                   'scope': 'Natural input-only deaths, rendered respawns and deterministic lifecycle; ' +
                            ('walker checkpoint continuation.' if args.walker else 'flight clear/retry.')}
    except Exception as error:
        receipt = {'passed': False, 'results': results, 'error': str(error)}
    (output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(receipt, indent=2))
    return 0 if receipt['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
