"""Silent overlay checks against established arena and strategic checkpoints."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','arena-reference','strategy-reference','scenario','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    rows=[];receipt=dict(passed=False,cases=rows)
    def run(name,mode,options,reference):
        save=out/(name+'.sfe');capture=out/(name+'.bmp')
        command=[str(args.exe.resolve()),mode,str(args.assets.resolve()),'--hidden','--touch-player','both','--save',str(save),'--capture',str(capture),*options]
        with (out/(name+'.log')).open('w') as log:
            result=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        if result.returncode or not capture.is_file() or save.read_bytes()!=reference.read_bytes():raise RuntimeError(name+': overlay changed checkpoint or run failed')
        rows.append(dict(case=name,save_sha256=hashlib.sha256(save.read_bytes()).hexdigest()))
    try:
        for fps in (30,120):
            run('arena-'+str(fps),'--arena',['--boss','--shield-sentry','--lock-on','--p1-ship','interceptor','--p2-ship','sentinel','--replay',str((args.arena_reference/'lock.inputs').resolve()),'--ticks','400','--require-clear','--fps',str(fps)],args.arena_reference/'software-60.sfe')
        for name,ticks,verify in [('map',1,False),('midfight',400,True),('full-60',600,True)]:
            run('strategy-'+name,'--interception',['--scenario',str(args.scenario.resolve()),'--ticks',str(ticks),*(['--verify-demo'] if verify else [])],args.strategy_reference/(name+'.sfe'))
        receipt.update(passed=True,scope='Hidden desktop overlay and checkpoint parity; SDL touch/controller input is checked separately. No Android hardware acceptance.')
    except (RuntimeError,OSError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
