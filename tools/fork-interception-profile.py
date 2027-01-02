"""Compare bounded software/GPU combat clips without startup or asset-load timing."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','scenario','checkpoint','output'):parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--end-tick',type=int,default=420)
    parser.add_argument('--hardware-label',default='',help='Optional machine/GPU description; no device settings are changed')
    parser.add_argument('--gpu-only-reference',type=Path,help='Reuse a verified final save and measure only the two GPU cases')
    parser.add_argument('--bounded',action='store_true',help='Use bounded GPU model rasterization')
    args=parser.parse_args();output=args.output.resolve()
    for path in (args.exe,args.assets,args.scenario,args.checkpoint):
        if not path.is_file():parser.error('Existing executable, assets, demo scenario and active checkpoint required')
    if args.gpu_only_reference and not args.gpu_only_reference.is_file():parser.error('GPU-only reference must be an existing final save')
    if output.exists() or not 1<=args.end_tick<=100000:parser.error('Choose a fresh output directory and end tick 1..100000')
    output.mkdir(parents=True);env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,hardware=args.hardware_label,cases=[],scope='One short hidden run per mode/cadence; environment-dependent measurements, not device-wide capability ratings. '
                 'Finite unpaced rendering; requested FPS sets sampling cadence, not a real-time speed claim. Loop timing excludes initialization and final save writes. '
                 'Arena draw timing includes scene preparation, both views, HUD and composition; post-first mean excludes the first arena frame only.')
    def run(name,fps,gpu=False,profile=True):
        options=['--profile'] if profile else []
        if gpu:options+=['--gpu']+(['--gpu-bounded'] if args.bounded else [])
        command=[str(args.exe.resolve()),'--interception',str(args.assets.resolve()),'--scenario',str(args.scenario.resolve()),
                 '--load',str(args.checkpoint.resolve()),'--verify-demo','--ticks',str(args.end_tick),'--fps',str(fps),
                 '--save',str(output/(name+'.sfe')),*options]
        with (output/(name+'.log')).open('x') as log:
            process=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,
                timeout=240,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(output/(name+'.log')).read_text(errors='replace')
        final=re.search(r'interception_final ticks=(\d+).*state=([0-9a-f]+)',text)
        if process.returncode or not final or int(final[1])!=args.end_tick:raise RuntimeError(name+' failed; see log')
        saved=(output/(name+'.sfe')).read_bytes()
        row=dict(case=name,requested_fps=fps,state=final[2],save_sha256=hashlib.sha256(saved).hexdigest())
        if profile:
            match=re.search(r'interception_profile frames=(\d+) loop_ns=(\d+) arena_frames=(\d+) arena_render_ns=(\d+) first_arena_render_ns=(\d+) max_arena_render_ns=(\d+)',text)
            if not match:raise RuntimeError('Missing runtime profile')
            frames,loop,count,total,first,maximum=map(int,match.groups())
            if count!=frames or count<2 or loop<=0 or total<first:raise RuntimeError('Use a checkpoint and endpoint wholly inside an active encounter')
            row.update(frames=frames,loop_ms=loop/1e6,observed_loop_fps=frames*1e9/loop,
                       arena_first_frame_ms=first/1e6,arena_post_first_mean_ms=(total-first)/(count-1)/1e6,arena_max_frame_ms=maximum/1e6)
            if gpu:
                driver=re.search(r'interception_geometry=gpu driver=(\S+)',text)
                views=re.search(r'interception_gpu views=(\d+) active=1',text)
                if not driver or not views or int(views[1])!=frames*2:raise RuntimeError('Required GPU did not render both views throughout')
                row.update(driver=driver[1],gpu_views=int(views[1]),bounded=args.bounded)
                costs=re.search(r'interception_gpu_profile prepare_submit_ns=(\d+) complete_readback_ns=(\d+) first_pair_submit_ns=(\d+) first_pair_readback_ns=(\d+)',text)
                if not costs:raise RuntimeError('Missing split GPU profile')
                submit,readback,first_submit,first_readback=map(int,costs.groups())
                if submit<first_submit or readback<first_readback:raise RuntimeError('Invalid GPU stage totals')
                row.update(gpu_prepare_submit_ms=submit/1e6,gpu_complete_readback_ms=readback/1e6,
                           gpu_first_pair_submit_ms=first_submit/1e6,gpu_first_pair_readback_ms=first_readback/1e6,
                           gpu_post_first_submit_ms_per_pair=(submit-first_submit)/(frames-1)/1e6,
                           gpu_post_first_readback_ms_per_pair=(readback-first_readback)/(frames-1)/1e6)
            else:row['driver']='software'
        receipt['cases'].append(row);print(json.dumps(row),flush=True);return saved
    try:
        reference=args.gpu_only_reference.read_bytes() if args.gpu_only_reference else run('unprofiled',60,profile=False)
        cases=[('gpu-60',60,True),('gpu-120',120,True)] if args.gpu_only_reference else [('software-60',60,False),('gpu-60',60,True),('gpu-120',120,True),('software-120',120,False)]
        for name,fps,gpu in cases:
            if run(name,fps,gpu)!=reference:raise RuntimeError('Profiling or renderer/cadence changed simulation')
        receipt['passed']=True
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
