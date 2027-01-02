"""Compare arena presets with identical controls, silently and without screenshots.

This measures specific replay performance, not human difficulty or campaign balance.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

PRESETS = {'default': [], 'pulse': ['--pulse-sentry'],
           'patrol': ['--patrol-sentry'], 'shields': ['--shield-sentry']}


def file_digest(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b''):digest.update(chunk)
    return digest.hexdigest()


def controls(path):
    lines = path.read_text(encoding='ascii').splitlines()
    if not lines or not lines[0].startswith('SFE_COOP_INPUT_V1 ALL_RANGE_'):
        raise ValueError('Use an existing arena input replay')
    rows = []
    for index, line in enumerate(lines[1:]):
        row = tuple(map(int, line.split()))
        if len(row) != 3 or row[0] != index or any(not 0 <= v <= 65535 for v in row[1:]):
            raise ValueError('Replay requires consecutive ticks and two 16-bit button masks')
        rows.append(row)
    if not 1 <= len(rows) <= 10000:
        raise ValueError('Benchmark requires 1–10000 input ticks')
    return rows


def metrics(text, ticks):
    state = re.search(r'arena_ticks=(\d+) frames=(\d+) paused_frames=0 checksum=([0-9a-f]+) hidden=1 renderer=software', text)
    boss = re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+) hp1=(\d+) hp2=(\d+)', text)
    life = re.search(r'arena_lifecycle_summary downs=(\d+),(\d+) respawns=(\d+),(\d+) retries=(\d+)', text)
    if not state or int(state[1]) != ticks or not boss or not life:
        raise ValueError('Incomplete or unexpected runtime metrics')
    health, clear, d1, d2, h1, h2 = map(int, boss.groups())
    if clear > ticks or bool(clear) != (health == 0):
        raise ValueError('Contradictory boss clear metrics')
    downs1, downs2, respawns1, respawns2, retries = map(int, life.groups())
    if retries:
        raise ValueError('Benchmark must not reset the encounter')
    return dict(ticks=ticks, checksum=state[3], cleared=bool(clear),
                clear_tick=clear or None, remaining_boss_health=health,
                damage_dealt=[d1,d2], final_health=[h1,h2],
                downs=[downs1,downs2], respawns=[respawns1,respawns2])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','controls','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    exe,assets,source,output=(getattr(args,k).resolve() for k in ('exe','assets','controls','output'))
    rows=controls(source)
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Existing executable/assets and a fresh output directory required')
    output.mkdir(parents=True)
    env=os.environ.copy()
    env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):
        env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,controls_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                 executable_sha256=file_digest(exe),
                 scope='Identical movement per preset; original firing, P1-only firing, and no firing. '
                       'No-fire is a control. Health is final health, not cumulative damage received. '
                       'No human difficulty ranking or cost calibration is inferred.',results=[])
    def run(name,preset,options):
        log=output/(name+'.log')
        with log.open('w') as stream:
            result=subprocess.run([str(exe),'--arena',str(assets),'--hidden','--boss',
                *PRESETS[preset],'--fps','60',*options],cwd=exe.parent,env=env,
                stdout=stream,stderr=subprocess.STDOUT,timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        if result.returncode:raise RuntimeError(f'{name} failed; see {log}')
        return log.read_text(errors='replace')
    try:
        for preset in PRESETS:
            # Ask the running preset to record its own identity. Reuse only its
            # header; movement and firing come from the chosen common fixture.
            identity=output/(preset+'-identity.inputs')
            run(preset+'-identity',preset,['--ticks','1','--record',str(identity)])
            header=identity.read_text(encoding='ascii').splitlines()[0]
            for profile in ('coop','p1-only','no-fire'):
                replay=output/(preset+'-'+profile+'.inputs')
                body=[header]
                for tick,p1,p2 in rows:
                    if profile!='coop':p2 &= ~32768
                    if profile=='no-fire':p1 &= ~32768
                    body.append(f'{tick} {p1} {p2}')
                replay.write_text('\n'.join(body)+'\n',encoding='ascii')
                measured=metrics(run(preset+'-'+profile,preset,['--replay',str(replay)]),len(rows))
                if profile=='no-fire' and (measured['cleared'] or any(measured['damage_dealt'])):
                    raise ValueError('No-fire control unexpectedly damaged or cleared the boss')
                receipt['results'].append(dict(preset=preset,profile=profile,**measured))
                print(f"{preset}/{profile}: clear={measured['clear_tick']} HP={measured['final_health']}",flush=True)
        receipt['passed']=True
    except (OSError,ValueError,RuntimeError,subprocess.TimeoutExpired) as error:
        receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
