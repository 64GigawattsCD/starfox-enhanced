"""Hidden/silent interpolation, timing and checkpoint checks for the demo schedule."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','scenario','reference','output'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();output=args.output.resolve()
    for path in (args.exe,args.assets,args.scenario,args.reference):
        if not path.is_file():parser.error('Existing executable, assets, demo scenario and historical final save required')
    if output.exists():parser.error('Choose a fresh output directory')
    output.mkdir(parents=True)
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    def run(name,options,capture=False):
        command=[str(args.exe.resolve()),'--interception',str(args.assets.resolve()),'--scenario',str(args.scenario.resolve()),
                 '--verify-demo','--save',str(output/(name+'.sfe')),*options]
        if capture:command+=['--capture',str(output/(name+'.bmp'))]
        with (output/(name+'.log')).open('x') as log:
            process=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,
                                   timeout=180,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(output/(name+'.log')).read_text(errors='replace')
        state=re.search(r'interception_final ticks=(\d+) won=(\d) lost=(\d) home=(\d+) clears=(\d+) state=([0-9a-f]+)',text)
        visual=re.search(r'interception_presentation blended_frames=(\d+) paused_frames=(\d+) interpolation=(\d)',text)
        if process.returncode or not state or not visual:raise RuntimeError(name+' failed; see log')
        saved=(output/(name+'.sfe')).read_bytes()
        row=dict(case=name,ticks=int(state[1]),won=bool(int(state[2])),home=int(state[4]),clears=int(state[5]),state=state[6],
                 blended_frames=int(visual[1]),paused_frames=int(visual[2]),interpolation=bool(int(visual[3])),save_sha256=hashlib.sha256(saved).hexdigest())
        receipt['cases'].append(row);print(json.dumps(row),flush=True)
        return saved,row
    try:
        reference=None
        for alpha in (0,500,1000):
            saved,row=run('alpha-'+str(alpha),['--ticks','40','--capture-alpha',str(alpha)],True)
            if reference is None:reference=saved
            if saved!=reference or not row['blended_frames']:raise RuntimeError('Interpolation changed state or never blended')
        images=[(output/('alpha-'+str(alpha)+'.bmp')).read_bytes() for alpha in (0,500,1000)]
        if len(set(images))!=3:raise RuntimeError('Expected three distinct moving flight poses')
        saved,row=run('disabled',['--ticks','40','--capture-alpha','500','--no-interpolation'],True)
        if saved!=reference or row['blended_frames'] or (output/'disabled.bmp').read_bytes()!=images[2]:raise RuntimeError('Disabled interpolation changed endpoint/state')
        for fps in (30,120,240):
            saved,row=run('half-'+str(fps),['--ticks','40','--capture-alpha','500','--fps',str(fps)],True)
            if saved!=reference or (output/('half-'+str(fps)+'.bmp')).read_bytes()!=images[1]:raise RuntimeError('Capture fraction depends on FPS')
        saved,row=run('pause-stalls',['--ticks','40','--capture-alpha','500','--pause-at-frame','100','--pause-frames','9','--stalls'],True)
        if saved!=reference or row['paused_frames']!=9 or (output/'pause-stalls.bmp').read_bytes()!=images[1]:raise RuntimeError('Pause/stall continuation diverged')
        historical=args.reference.read_bytes()
        for fps in (30,120):
            saved,row=run('full-'+str(fps),['--fps',str(fps)])
            if saved!=historical or not row['won'] or row['clears']!=2:raise RuntimeError('Complete route differs from historical state')
        run('checkpoint',['--ticks','400'])
        saved,row=run('resumed',['--load',str(output/'checkpoint.sfe'),'--fps','120'])
        if saved!=historical:raise RuntimeError('Fresh-process saved continuation diverged')
        receipt.update(passed=True,scope='Software combat interpolation, four rates, pause/stalls and saved continuation; no GPU or physical-controller acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
