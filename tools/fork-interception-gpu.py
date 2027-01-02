"""Hidden interception GPU parity and unavailable-driver fallback checks."""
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
    parser.add_argument('--bounded',action='store_true',help='Test bounded GPU model rasterization')
    parser.add_argument('--layout-scenario',type=Path,help='Optional demo-schedule scenario with authored terrain/interior for pixel parity')
    args=parser.parse_args();output=args.output.resolve();reference=args.reference.resolve()
    for path in (args.exe,args.assets,args.scenario,reference/'alpha-500.bmp',reference/'alpha-500.sfe',reference/'full-30.sfe',reference/'checkpoint.sfe'):
        if not path.is_file():parser.error('Provide existing inputs and a successful software presentation batch directory')
    if args.layout_scenario and not args.layout_scenario.is_file():parser.error('Layout scenario must exist')
    if output.exists():parser.error('Choose a fresh output directory')
    output.mkdir(parents=True);env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    def run(name,options,gpu=True,invalid_driver=False,capture=False,scenario=None):
        child=env.copy()
        if invalid_driver:child['SDL_GPU_DRIVER']='starfox-test-unavailable-driver'
        command=[str(args.exe.resolve()),'--interception',str(args.assets.resolve()),'--scenario',str((scenario or args.scenario).resolve()),
                 '--verify-demo','--save',str(output/(name+'.sfe')),*options]
        if args.bounded and ('--gpu' in options or '--auto-gpu' in options):command.append('--gpu-bounded')
        if capture:command+=['--capture',str(output/(name+'.bmp'))]
        with (output/(name+'.log')).open('x') as log:
            process=subprocess.run(command,cwd=args.exe.parent,env=child,stdout=log,stderr=subprocess.STDOUT,
                timeout=240,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(output/(name+'.log')).read_text(errors='replace')
        if invalid_driver and gpu:
            if process.returncode!=1 or 'interception GPU:' not in text or (output/(name+'.sfe')).exists():raise RuntimeError('Required unavailable GPU did not fail cleanly')
            receipt['cases'].append(dict(case=name,rejected=True));return
        state=re.search(r'interception_final ticks=(\d+) won=(\d) lost=(\d) home=(\d+) clears=(\d+) state=([0-9a-f]+)',text)
        rendered=re.search(r'interception_gpu views=(\d+) active=(\d)',text)
        if process.returncode or not state or not rendered:raise RuntimeError(name+' failed; see log')
        if gpu and (not int(rendered[1]) or rendered[2]!='1' or 'interception_geometry=gpu driver=' not in text):raise RuntimeError('GPU path was not exercised')
        if not gpu and (int(rendered[1]) or rendered[2]!='0'):raise RuntimeError('Software path was not exercised')
        if invalid_driver and not gpu and 'interception_geometry=software fallback=' not in text:raise RuntimeError('Automatic fallback was not exercised')
        saved=(output/(name+'.sfe')).read_bytes()
        row=dict(case=name,ticks=int(state[1]),won=bool(int(state[2])),home=int(state[4]),clears=int(state[5]),state=state[6],
                 gpu_views=int(rendered[1]),save_sha256=hashlib.sha256(saved).hexdigest())
        receipt['cases'].append(row);print(json.dumps(row),flush=True);return saved
    try:
        expected=(reference/'alpha-500.sfe').read_bytes();image=(reference/'alpha-500.bmp').read_bytes()
        saved=run('half-auto',['--auto-gpu','--ticks','40','--capture-alpha','500'],capture=True)
        if saved!=expected or (output/'half-auto.bmp').read_bytes()!=image:raise RuntimeError('GPU midpoint differs from software')
        saved=run('fallback',['--auto-gpu','--ticks','40','--capture-alpha','500'],gpu=False,invalid_driver=True,capture=True)
        if saved!=expected or (output/'fallback.bmp').read_bytes()!=image:raise RuntimeError('Fallback differs from software')
        run('required-unavailable',['--gpu','--ticks','40'],invalid_driver=True)
        final=(reference/'full-30.sfe').read_bytes()
        saved=run('full',['--gpu','--fps','30'])
        if saved!=final:raise RuntimeError('GPU full route changed state')
        saved=run('resumed',['--gpu','--load',str(reference/'checkpoint.sfe'),'--fps','120'])
        if saved!=final:raise RuntimeError('GPU checkpoint continuation changed state')
        if args.layout_scenario:
            layout=run('layout-software',['--ticks','40','--capture-alpha','500'],gpu=False,capture=True,scenario=args.layout_scenario)
            saved=run('layout-gpu',['--gpu','--ticks','40','--capture-alpha','500'],capture=True,scenario=args.layout_scenario)
            if saved!=layout or (output/'layout-gpu.bmp').read_bytes()!=(output/'layout-software.bmp').read_bytes():raise RuntimeError('Authored layout GPU parity failed')
        receipt.update(passed=True,bounded=args.bounded,scope='GPU offscreen geometry with readback composition, midpoint pixel parity, route/save parity and device-creation fallback. No lighting or performance acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
