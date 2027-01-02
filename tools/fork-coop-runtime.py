"""Replay an EX co-op stage through hidden, silent software and GPU runtimes."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import struct
import time
import sys


def library_title_pixels(path):
    """Check the title region in the library's bounded 24-bit BMP capture."""
    if not path.is_file():
        return 0
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b'BM':
        return 0
    offset = struct.unpack_from('<I', data, 10)[0]
    width, height = struct.unpack_from('<ii', data, 18)
    if width != 320 or height != 240 or struct.unpack_from('<H', data, 28)[0] != 24:
        return 0
    stride = (width * 3 + 3) & ~3
    if len(data) < offset + stride * height:
        return 0
    return sum(data[offset + (height - 1 - y) * stride + x * 3:offset + (height - 1 - y) * stride + x * 3 + 3] == bytes((84, 205, 255))
               for y in range(32, 60) for x in range(12, 308))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'assets', 'replay', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--campaign-project', type=Path, help='Compile and preview this EX project with isolated campaign settings')
    parser.add_argument('--library-selection', action='store_true', help='Select the compiled pack and player mode through the native campaign library')
    parser.add_argument('--resume', action='store_true', help='Resume the campaign checkpoint already in each renderer data directory')
    parser.add_argument('--frames', type=int, default=20000)
    parser.add_argument('--renderer', choices=('BOTH', 'SOFTWARE', 'GPU'), default='BOTH')
    parser.add_argument('--effects', action='store_true')
    parser.add_argument('--show-fps', action='store_true', help='Include the FPS overlay in the captured gameplay')
    parser.add_argument('--language', type=int, choices=range(6), default=0)
    parser.add_argument('--capture-frame', type=int, help='Keep one bounded gameplay capture at this presentation frame')
    parser.add_argument('--save-at-frame', type=int, help='Save slot 0 at this frame for a fresh-process continuation check')
    parser.add_argument('--reference', type=Path, help='Compare against an existing runtime stderr trace')
    args = parser.parse_args()
    exe, assets, replay, output = (getattr(args, key).resolve() for key in ('exe', 'assets', 'replay', 'output'))
    if not all(path.is_file() for path in (exe, assets, replay)):
        parser.error('The built executable, existing asset bundle and input recording must exist.')
    if output in (exe.parent, assets.parent, replay.parent):
        parser.error('Use a separate validation output directory.')
    if not 1 <= args.frames <= 120000:
        parser.error('Use a finite 1-120000-frame limit.')
    if args.capture_frame is not None and not 1 <= args.capture_frame <= args.frames:
        parser.error('Capture frame must be inside the finite run.')
    if args.save_at_frame is not None and not 1 <= args.save_at_frame <= args.frames:
        parser.error('Save frame must be inside the finite run.')
    output.mkdir(parents=True, exist_ok=True)
    campaign = None
    command = [str(exe)]
    if args.campaign_project:
        sys.path.insert(0, str(Path(__file__).resolve().parent / 'campaign'))
        from project import load
        from native import read_bundle
        from compile import encode
        campaign = load(args.campaign_project)
        if campaign['base']['experience'] != 'ex':
            parser.error('The co-op harness requires an EX campaign.')
        image, symbols, manifest = read_bundle(assets, 'ex')
        pack = output / 'campaign.sfcp'
        pack.write_bytes(encode(campaign, image, manifest, symbols))
        if args.library_selection:
            command.extend(['--campaign-library', str(output)])
        else:
            command.extend(['--campaign', str(pack), '--players', '2'])
    if args.resume:
        if not campaign:
            parser.error('--resume requires --campaign-project')
        if not args.library_selection:
            command.append('--resume')
    if args.library_selection and not campaign:
        parser.error('--library-selection requires --campaign-project')
    results, traces, resume_ticks = [], [], []
    renderers = ('SOFTWARE', 'GPU') if args.renderer == 'BOTH' else (args.renderer,)
    for renderer in renderers:
        scratch = output / renderer.lower()
        scratch.mkdir(exist_ok=True)
        capture = scratch / 'final.bmp'
        capture.unlink(missing_ok=True)
        settings = scratch
        if campaign:
            settings = scratch / 'campaigns' / ('pack-' + campaign['id']) / ('revision-' + str(campaign['revision']))
        settings.mkdir(parents=True, exist_ok=True)
        (settings / 'pregame.cfg').write_text(
            'SFE_PREGAME_V15\nTIMING_MODE 0\nPRESENTATION_FPS 60\nDISPLAY_MODE 0\n'
            'SHOW_FPS 0\nANTI_ALIASING 0\nSMOOTH_POLYS 0\nCROSSHAIR_COLOUR 0\n'
            'EXPERIENCE 0\nRENDERER_MODE 0\nON_SCREEN_CONTROLS 0\nSWAP_FACE_BUTTONS 0\n'
            'GOD_MODE 0\nMSU1_MUSIC 0\nRUMBLE 0\nMUSIC_VOLUME 0\nSFX_VOLUME 0\n'
            'RENDER_SCALE 0\nFULLSCREEN 0\nWINDOW_WIDTH 640\nWINDOW_HEIGHT 480\n'
            'ENHANCED_GRAPHICS 0\nRTX_LIGHTING 0\nTWO_D_FILTER 0\nVSYNC 0\n', encoding='utf-8')
        env = os.environ.copy()
        for key in list(env):
            if key.startswith(('STARFOX_TEST_', 'STARFOX_CAPTURE_')):
                del env[key]
        env.update({
            'STARFOX_ASSET_BUNDLE': str(assets), 'STARFOX_TEST_HIDDEN': '1',
            'STARFOX_TEST_FRAMES': str(args.frames), 'STARFOX_TEST_DATA_DIRECTORY': str(scratch),
            'STARFOX_TEST_EXPERIENCE': 'EX', 'STARFOX_TEST_MAP': 'LEVEL1_1',
            'STARFOX_TEST_SKIP_PREROLL': '1', 'STARFOX_TEST_PREROLL_TICKS': '0',
            'STARFOX_TEST_WINDOW_SIZE': '640x480', 'STARFOX_TEST_RENDERER': renderer,
            'STARFOX_TEST_RENDER_SCALE': '1', 'STARFOX_TEST_PRESENTATION_FPS': '60',
            'STARFOX_TEST_UNPACED': '1', 'STARFOX_TEST_COOP_REPLAY': str(replay),
            'STARFOX_TEST_LANGUAGE': str(args.language),
            'STARFOX_TEST_TIMING_MODE': 'UNLOCKED', 'STARFOX_TEST_GOD_MODE': '0',
            'STARFOX_CAPTURE_PATH': str(capture), 'SDL_AUDIO_DRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
        })
        if args.show_fps:env['STARFOX_TEST_SHOW_FPS']='1'
        if args.library_selection:
            env['STARFOX_TEST_CAMPAIGN_ACTIONS'] = ('0:down,1:down,2:enter,3:down,4:enter' if args.resume
                else '0:down,1:down,2:enter,3:right,4:enter')
            env['STARFOX_TEST_CAMPAIGN_CAPTURE_PATH'] = str(scratch / 'library.bmp')
        if args.effects:
            env.update(STARFOX_TEST_ENHANCED='1', STARFOX_TEST_RTX_LIGHTING='1',
                STARFOX_TEST_DYNAMIC_LIGHTING='1', STARFOX_TEST_BLOOM='1',
                STARFOX_CAPTURE_DIR=str(scratch / 'frames'),
                STARFOX_CAPTURE_START='9000', STARFOX_CAPTURE_INTERVAL='10000000')
        if args.capture_frame is not None:
            env.update(STARFOX_CAPTURE_DIR=str(scratch / 'frames'),
                       STARFOX_CAPTURE_START=str(args.capture_frame), STARFOX_CAPTURE_INTERVAL='10000000')
        if args.save_at_frame is not None:
            slots=scratch/'slots'
            if slots.exists():parser.error('Use a fresh output directory for slot capture; existing saves are retained.')
            env.update(STARFOX_TEST_STATE_ACTIONS=f'{args.save_at_frame}:1',
                       STARFOX_TEST_STATE_DIRECTORY=str(slots))
        for driver in ('HIDAPI', 'XINPUT', 'RAWINPUT', 'WGI', 'DINPUT', 'GAMEINPUT'):
            env['SDL_JOYSTICK_' + driver] = '0'
        started = time.monotonic()
        with (scratch / 'stdout.log').open('w') as stdout, (scratch / 'stderr.log').open('w') as stderr:
            try:
                run = subprocess.run(command, cwd=exe.parent, env=env, stdout=stdout, stderr=stderr,
                    timeout=300, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
                exit_code = run.returncode
            except subprocess.TimeoutExpired:
                exit_code = 'timeout'
        log = (scratch / 'stderr.log').read_text(errors='replace')
        trace = re.findall(r'^coop-replay tick=(\d+) state=([0-9a-f]+)', log, re.MULTILINE)
        traces.append(trace)
        resumed = re.search(r'^campaign-resumed .* tick=(\d+)', log, re.MULTILINE)
        resume_tick = int(resumed.group(1)) if resumed else 0
        resume_ticks.append(resume_tick)
        selected = re.search(r'renderer-picker:.*actual=(\S+)', log)
        actual = selected.group(1) if selected else None
        result = {'renderer': renderer, 'actual_renderer': actual, 'effects': args.effects, 'fps_overlay': args.show_fps, 'language': args.language, 'exit_code': exit_code, 'capture': capture.is_file(),
            'stage_clear': 'coop-replay clear=1 two_seen=1' in log,
            'resume_tick': resume_tick, 'checkpoint_errors': log.count('campaign checkpoint failed:'),
            'path_dispatch_errors': len(re.findall(r'(?:recovered failed path object|native path cleanup failed|native strategy dispatch failed)', log)),
            'checkpoints': len(trace), 'final': trace[-1] if trace else None,
            'library_title_pixels': library_title_pixels(scratch / 'library.bmp') if args.library_selection else None,
            'seconds': round(time.monotonic() - started, 2)}
        results.append(result)
        if args.save_at_frame is not None:
            result['saved_slots']=[str(p.relative_to(output)) for p in sorted(slots.glob('*.sfe'))]
            result['slot_saved']=('state saved slot=0' in log and 'state operation failed:' not in log
                                  and len(result['saved_slots'])==1)
        print(json.dumps(result), flush=True)
    if args.reference:
        reference = re.findall(r'^coop-replay tick=(\d+) state=([0-9a-f]+)',
            args.reference.read_text(errors='replace'), re.MULTILINE)
        same = bool(reference) and all(trace == [entry for entry in reference if int(entry[0]) > start]
            for trace, start in zip(traces, resume_ticks))
        comparison = 'reference'
    else:
        same = bool(traces[0]) and all(trace == traces[0] for trace in traces)
        comparison = 'software/gpu' if len(traces) == 2 else 'single run'
    receipt = {'campaign': campaign['id'] if campaign else None, 'runs': results, 'identical_gameplay_trace': same, 'comparison': comparison}
    (output / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'identical_gameplay_trace': same, 'comparison': comparison}), flush=True)
    return 0 if same and all(r['exit_code'] == 0 and r['capture'] and r['stage_clear']
        and r['path_dispatch_errors'] == 0 and r['checkpoint_errors'] == 0
        and (not args.library_selection or r['library_title_pixels'] > 0)
        and (args.save_at_frame is None or r['slot_saved'])
        and (not args.resume or r['resume_tick'] > 0) and r['actual_renderer'] == r['renderer'].lower() for r in results) else 1


if __name__ == '__main__':
    raise SystemExit(main())
