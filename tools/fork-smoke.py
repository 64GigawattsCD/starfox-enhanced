"""Run a finite, hidden, silent Original/EX smoke batch with private local assets."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--renderer', choices=('SOFTWARE', 'GPU'), default='SOFTWARE')
    parser.add_argument('--frames', type=int, default=180)
    args = parser.parse_args()
    exe, assets, output = args.exe.resolve(), args.assets.resolve(), args.output.resolve()
    if not exe.is_file() or not assets.is_file():
        parser.error('The executable and existing local asset bundle must exist.')
    if not 1 <= args.frames <= 3600:
        parser.error('Use a finite 1–3600-frame smoke run.')
    if output == exe.parent or output == assets.parent:
        parser.error('Use a separate scratch output directory, not an installed game directory.')
    output.mkdir(parents=True, exist_ok=True)
    results = []
    for experience in ('ORIGINAL', 'EX'):
        scratch = output / experience.lower()
        scratch.mkdir(exist_ok=True)
        capture = scratch / 'final.bmp'
        capture.unlink(missing_ok=True)
        (scratch / 'pregame.cfg').write_text(
            'SFE_PREGAME_V15\nTIMING_MODE 0\nPRESENTATION_FPS 60\nDISPLAY_MODE 1\n'
            'SHOW_FPS 0\nANTI_ALIASING 0\nSMOOTH_POLYS 0\nCROSSHAIR_COLOUR 0\n'
            'EXPERIENCE 0\nRENDERER_MODE 0\nON_SCREEN_CONTROLS 0\nSWAP_FACE_BUTTONS 0\n'
            'GOD_MODE 0\nMSU1_MUSIC 0\nRUMBLE 0\nMUSIC_VOLUME 0\nSFX_VOLUME 0\n'
            'RENDER_SCALE 0\nFULLSCREEN 0\nWINDOW_WIDTH 640\nWINDOW_HEIGHT 360\n'
            'ENHANCED_GRAPHICS 0\nRTX_LIGHTING 0\nTWO_D_FILTER 0\nVSYNC 0\n',
            encoding='utf-8')
        env = os.environ.copy()
        # Do not inherit a previous diagnostic's gameplay/graphics overrides.
        for key in list(env):
            if key.startswith(('STARFOX_TEST_', 'STARFOX_CAPTURE_')):
                del env[key]
        env.update({
            'STARFOX_ASSET_BUNDLE': str(assets),
            'STARFOX_TEST_HIDDEN': '1',
            'STARFOX_TEST_FRAMES': str(args.frames),
            'STARFOX_TEST_DATA_DIRECTORY': str(scratch),
            'STARFOX_TEST_EXPERIENCE': experience,
            'STARFOX_TEST_MAP': 'LEVEL1_1',
            'STARFOX_TEST_SKIP_PREROLL': '1',
            'STARFOX_TEST_PREROLL_TICKS': '240',
            'STARFOX_TEST_WINDOW_SIZE': '640x360',
            'STARFOX_TEST_RENDERER': args.renderer,
            'STARFOX_TEST_RENDER_SCALE': '1',
            'STARFOX_TEST_PRESENTATION_FPS': '60',
            'STARFOX_TEST_UNPACED': '1',
            'STARFOX_CAPTURE_PATH': str(capture),
            'SDL_AUDIO_DRIVER': 'dummy',
            'SDL_AUDIODRIVER': 'dummy',
        })
        started = time.monotonic()
        with (scratch / 'stdout.log').open('w') as stdout, (scratch / 'stderr.log').open('w') as stderr:
            try:
                run = subprocess.run([str(exe)], cwd=exe.parent, env=env,
                                     stdout=stdout, stderr=stderr, timeout=180,
                                     creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
                exit_code = run.returncode
            except subprocess.TimeoutExpired:
                exit_code = 'timeout'
        results.append({'experience': experience, 'renderer': args.renderer,
                        'exit_code': exit_code, 'seconds': round(time.monotonic() - started, 2),
                        'capture': capture.is_file()})
        print(json.dumps(results[-1]), flush=True)
    (output / 'receipt.json').write_text(json.dumps(results, indent=2) + '\n', encoding='utf-8')
    return 0 if all(r['exit_code'] == 0 and r['capture'] for r in results) else 1


if __name__ == '__main__':
    raise SystemExit(main())
