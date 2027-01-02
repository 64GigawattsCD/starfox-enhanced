"""Hidden/silent interception gameplay, frame-rate and saved-continuation batch."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','output'):parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--scenario',type=Path,help='Compiled interception demo scenario; fixture controls require the demo threat schedule')
    args=parser.parse_args();exe=args.exe.resolve();assets=args.assets.resolve();output=args.output.resolve()
    if not exe.is_file() or not assets.is_file() or output.exists():parser.error('Existing executable/assets and fresh output directory required')
    output.mkdir(parents=True);env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    results=[];receipt=dict(passed=False,results=results)
    def run(name,options):
        log=output/(name+'.log');saved=output/(name+'.sfe')
        with log.open('w') as stream:
            result=subprocess.run([str(exe),'--interception',str(assets),'--hidden','--save',str(saved),*(['--scenario',str(args.scenario.resolve())] if args.scenario else []),*options],
                cwd=exe.parent,env=env,stdout=stream,stderr=subprocess.STDOUT,timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=log.read_text(errors='replace')
        final=re.search(r'interception_final ticks=(\d+) won=(\d) lost=(\d) home=(\d+) clears=(\d+) state=([0-9a-f]+) hidden=1',text)
        if result.returncode or not final:raise RuntimeError(f'{name} failed; see {log}')
        case=dict(case=name,ticks=int(final[1]),won=bool(int(final[2])),lost=bool(int(final[3])),home=int(final[4]),clears=int(final[5]),state=final[6],
                  save_sha256=hashlib.sha256(saved.read_bytes()).hexdigest())
        results.append(case);print(json.dumps(case),flush=True);return case
    try:
        run('map',['--ticks','1','--capture',str(output/'map.bmp')])
        reference=run('full-60',['--verify-demo','--fps','60','--capture',str(output/'victory.bmp')])
        if not reference['won'] or reference['lost'] or reference['clears']!=2 or reference['home']!=70:
            raise RuntimeError('Expected both boss clears and one concurrent home impact')
        for fps in (30,120):
            case=run('full-'+str(fps),['--verify-demo','--fps',str(fps)])
            if case['save_sha256']!=reference['save_sha256']:raise RuntimeError('Presentation rate changed campaign state')
        if args.scenario and args.scenario.read_bytes()[:8]==b'SFEINT04':
            run('swapped-map',['--verify-demo','--ticks','3','--capture',str(output/'swapped-map.bmp')])
            restored=run('travel-resumed',['--verify-demo','--load',str(output/'swapped-map.sfe'),'--fps','120'])
            if restored['save_sha256']!=reference['save_sha256']:raise RuntimeError('Crew selection changed after travel checkpoint')
        partial=run('midfight',['--verify-demo','--ticks','400','--capture',str(output/'midfight.bmp')])
        if partial['won'] or partial['lost'] or partial['ticks']!=400:raise RuntimeError('Checkpoint did not stop at intended tick')
        resumed=run('resumed',['--verify-demo','--load',str(output/'midfight.sfe'),'--fps','120'])
        if resumed['save_sha256']!=reference['save_sha256']:raise RuntimeError('Fresh-process checkpoint continuation diverged')
        receipt.update(passed=True,scope='Software-window prototype: map, two real co-op boss clears, continuing home pressure, 30/60/120 FPS and fresh-process checkpoint. No physical-controller/mobile/GPU acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
