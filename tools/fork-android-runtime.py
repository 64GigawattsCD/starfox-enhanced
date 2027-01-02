"""Run silent Android smoke and deterministic arena tests on an installed debug APK."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import struct
import time
import uuid

PACKAGE = 'com.starfox.enhanced'
PRIVATE = f'/data/user/0/{PACKAGE}/files'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--adb', required=True)
    parser.add_argument('--serial', required=True)
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--replay', type=Path, required=True)
    parser.add_argument('--expected-save', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--arena-preset', choices=('pulse', 'patrol', 'shields'), default='pulse')
    parser.add_argument('--arena-ticks', type=int, default=None)
    parser.add_argument('--lock-on', action='store_true', help='Enable the opt-in guided-shot mechanic')
    parser.add_argument('--ship-classes', action='store_true', help='Use Interceptor P1 and Sentinel P2')
    parser.add_argument('--expected-image', type=Path)
    parser.add_argument('--smoke-frames', type=int, default=120)
    parser.add_argument('--preroll-ticks', type=int, default=240)
    parser.add_argument('--only', choices=('all', 'smoke', 'arena'), default='all')
    args = parser.parse_args()
    arena_ticks=args.arena_ticks if args.arena_ticks is not None else (240 if args.arena_preset=='pulse' else 360)
    if not 1 <= arena_ticks <= 100000:parser.error('Use 1..100000 arena ticks')
    if not 1 <= args.smoke_frames <= 100000 or not 0 <= args.preroll_ticks <= 8000:
        parser.error('Use 1..100000 smoke frames and 0..8000 preroll ticks')
    if args.output.exists():
        parser.error('Use a fresh output directory')
    args.output.mkdir(parents=True)
    results = []

    def adb(*command, data=None, check=True):
        result = subprocess.run([args.adb, '-s', args.serial, *command], input=data,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=45)
        if check and result.returncode:
            raise RuntimeError(result.stderr.decode(errors='replace') or result.stdout.decode(errors='replace'))
        return result

    def private_write(name, data):
        local = args.output / 'transfer.tmp'
        remote = '/data/local/tmp/starfox-' + uuid.uuid4().hex + '.tmp'
        try:
            local.write_bytes(data)
            adb('push', str(local), remote)
            adb('shell', 'run-as', PACKAGE, 'cp', remote, 'files/' + name)
        finally:
            adb('shell', 'rm', '-f', remote, check=False)
            local.unlink(missing_ok=True)

    def private_read(name):
        return adb('exec-out', 'run-as', PACKAGE, 'cat', 'files/' + name).stdout

    def case(name, config, result_file):
        started = time.monotonic()
        adb('shell', 'am', 'force-stop', PACKAGE)
        adb('shell', 'run-as', PACKAGE, 'rm', '-f', 'files/' + result_file)
        private_write('starfox-validation.json', json.dumps(config).encode())
        launched = adb('shell', 'am', 'start', '-W', '-n', PACKAGE + '/.StarFoxEnhancedActivity')
        (args.output / (name + '-launch.txt')).write_bytes(launched.stdout)
        deadline = time.monotonic() + 90
        while time.monotonic() < deadline:
            exists = adb('shell', 'run-as', PACKAGE, 'test', '-s', 'files/' + result_file, check=False)
            if exists.returncode == 0:
                data = private_read(result_file)
                (args.output / Path(result_file).name).write_bytes(data)
                if result_file.endswith('.bmp'):
                    if len(data) < 54 or data[:2] != b'BM':
                        raise RuntimeError(name + ' capture is not a BMP')
                    offset = struct.unpack_from('<I', data, 10)[0]
                    bits = struct.unpack_from('<H', data, 28)[0]
                    if bits not in (24, 32) or offset >= len(data):
                        raise RuntimeError(name + ' capture has invalid pixels')
                    colors = {data[i:i + 3] for i in range(offset, len(data), bits // 8)}
                    if len(colors) < 8:
                        raise RuntimeError(name + ' capture is blank or lacks gameplay detail')
                results.append(dict(case=name, bytes=len(data), seconds=round(time.monotonic() - started, 2),
                                    sha256=hashlib.sha256(data).hexdigest()))
                return data
            time.sleep(2)
        raise RuntimeError(name + ' did not produce its completion artifact')

    receipt = dict(passed=False, serial=args.serial, test_mode=args.only,
                   smoke_frames=args.smoke_frames, preroll_ticks=args.preroll_ticks, arena_preset=args.arena_preset, arena_ticks=arena_ticks,
                   lock_on=args.lock_on, ship_classes=args.ship_classes, results=results)
    try:
        receipt['model'] = adb('shell', 'getprop', 'ro.product.model').stdout.decode().strip()
        receipt['abis'] = adb('shell', 'getprop', 'ro.product.cpu.abilist').stdout.decode().strip()
        adb('shell', 'run-as', PACKAGE, 'mkdir', '-p', 'files/validation')
        existing = adb('shell', 'run-as', PACKAGE, 'test', '-e', 'files/Starfox-Assets.BIN', check=False)
        assets = args.assets.read_bytes()
        if existing.returncode == 0:
            if private_read('Starfox-Assets.BIN') != assets:
                raise RuntimeError('Existing device assets differ; refusing to replace them')
        else:
            temporary = '/data/local/tmp/starfox-' + uuid.uuid4().hex + '.bin'
            try:
                adb('push', str(args.assets), temporary)
                adb('shell', 'run-as', PACKAGE, 'cp', temporary, 'files/Starfox-Assets.BIN')
            finally:
                adb('shell', 'rm', '-f', temporary, check=False)
        if private_read('Starfox-Assets.BIN') != assets:
            raise RuntimeError('Asset transfer verification failed')
        private_write('validation/fight.inputs', args.replay.read_bytes())
        env = {'SDL_AUDIO_DRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
               'STARFOX_ASSET_BUNDLE': PRIVATE + '/Starfox-Assets.BIN'}
        for experience in (() if args.only == 'arena' else ('ORIGINAL', 'EX')):
            capture = 'validation/' + experience.lower() + '.bmp'
            case(experience, dict(environment=env | {
                'STARFOX_TEST_FRAMES': str(args.smoke_frames), 'STARFOX_TEST_EXPERIENCE': experience,
                'STARFOX_TEST_MAP': 'LEVEL1_1', 'STARFOX_TEST_SKIP_PREROLL': '1',
                'STARFOX_TEST_PREROLL_TICKS': str(args.preroll_ticks), 'STARFOX_TEST_RENDERER': 'SOFTWARE',
                'STARFOX_TEST_RENDER_SCALE': '1',
                'STARFOX_TEST_PRESENTATION_FPS': '60', 'STARFOX_TEST_UNPACED': '1',
                'STARFOX_CAPTURE_PATH': PRIVATE + '/' + capture}), capture)
        if args.only != 'smoke':
            saved = case('arena', dict(environment=env, arguments=[
                '--arena', PRIVATE + '/Starfox-Assets.BIN', '--hidden', '--boss', {'pulse':'--pulse-sentry','patrol':'--patrol-sentry','shields':'--shield-sentry'}[args.arena_preset],
                *(['--lock-on'] if args.lock_on else []),
                *(['--p1-ship', 'interceptor', '--p2-ship', 'sentinel'] if args.ship_classes else []),
                '--ticks', str(arena_ticks), '--fps', '60', '--require-clear',
                '--replay', PRIVATE + '/validation/fight.inputs',
                '--capture', PRIVATE + '/validation/arena.bmp',
                '--save', PRIVATE + '/validation/arena.sfe']), 'validation/arena.sfe')
            if saved != args.expected_save.read_bytes():
                raise RuntimeError('Android arena save differs from validated desktop clear')
            image=private_read('validation/arena.bmp')
            (args.output / 'arena.bmp').write_bytes(image)
            if args.expected_image and image != args.expected_image.read_bytes():
                raise RuntimeError('Android arena image differs from validated desktop clear')
        receipt['passed'] = True
    except Exception as error:
        receipt['error'] = str(error)
    finally:
        adb('shell', 'am', 'force-stop', PACKAGE, check=False)
        adb('shell', 'run-as', PACKAGE, 'rm', '-f', 'files/starfox-validation.json', check=False)
        logs = adb('logcat', '-d', '-t', '1500', '-s', 'SDL:V', 'SDL/APP:V', 'AndroidRuntime:E', check=False).stdout
        (args.output / 'device-logcat.txt').write_bytes(logs)
        (args.output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
