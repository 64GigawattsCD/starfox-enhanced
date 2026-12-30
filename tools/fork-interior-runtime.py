"""Hidden/silent two-player walker-room acceptance batch; needs user-owned assets."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','output'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();exe=args.exe.resolve();assets=args.assets.resolve();out=args.output.resolve()
    if not exe.is_file() or not assets.is_file():parser.error('Existing executable and user assets required')
    if out.exists():parser.error('Use a fresh output directory')
    out.mkdir(parents=True)
    with assets.open('rb') as source:header=source.read(12)
    manifest=struct.unpack_from('<I',header,8)[0]
    replay=out/'room.inputs'
    rows=[f'SFE_COOP_INPUT_V1 ALL_RANGE_BOSS_V1 {manifest}']
    for tick in range(240):
        masks=[]
        for p in range(2):
            start,stop=15+p*4,145+p*4
            mask=128 if tick==0 else 0
            if start<=tick<stop+16:mask|=2048
            if tick>=stop:mask|=16384
            if tick>=stop+16:mask|=32768
            masks.append(mask)
        rows.append(f'{tick} {masks[0]} {masks[1]}')
    replay.write_text('\n'.join(rows)+'\n',encoding='ascii')
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    results=[]
    def run(name,ticks=240,fps=60,gpu=False,load=None,extra=()):
        cmd=[str(exe),'--arena',str(assets),'--hidden','--boss','--ticks',str(ticks),'--fps',str(fps),
             '--replay',str(replay),'--capture',str(out/(name+'.bmp')),'--save',str(out/(name+'.sfe'))]
        cmd+=['--load',str(load)] if load else ['--interior-room']
        if gpu:cmd+=['--gpu']
        if ticks==240:cmd+=['--require-clear']
        cmd+=list(extra)
        with (out/(name+'.log')).open('w') as log:
            done=subprocess.run(cmd,cwd=exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(out/(name+'.log')).read_text(errors='replace')
        if done.returncode:raise RuntimeError(name+': '+text[-1800:])
        if gpu and 'arena_geometry=gpu' not in text:raise RuntimeError('GPU geometry was not selected')
        state=re.search(r'checksum=([0-9a-f]+)',text)
        boss=re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+) hp1=(\d+) hp2=(\d+)',text)
        if not state or not boss:raise RuntimeError('Missing runtime evidence')
        values=list(map(int,boss.groups()))
        if ticks==240 and (values[0] or not all(values[1:])):raise RuntimeError('Clear did not retain two contributors and living pilots')
        data=(out/(name+'.sfe')).read_bytes()
        if struct.unpack_from('<H',data,8)[0]!=4 or data[246]!=9:raise RuntimeError('Room layout was not preserved')
        positions=[struct.unpack_from('<iii',data,32+p*24) for p in range(2)]
        if ticks>=80 and any(position[2]<=-960*256 for position in positions):raise RuntimeError('Both pilots did not enter the chamber')
        if any(data[80+p*2]!=2 for p in range(2)):raise RuntimeError('Pilots did not remain walkers')
        item=dict(case=name,ticks=ticks,fps=fps,gpu=gpu,state=state[1],boss=values,positions=positions)
        results.append(item);print(json.dumps(item),flush=True)
    def equal(a,b):
        for suffix in ('.sfe','.bmp'):
            if (out/(a+suffix)).read_bytes()!=(out/(b+suffix)).read_bytes():raise RuntimeError(a+' differs from '+b+suffix)
    try:
        run('software-60')
        for fps in (30,120,240):
            run('software-'+str(fps),fps=fps,extra=('--stalls','--pause-at-frame','13','--pause-frames','9') if fps==120 else ())
            equal('software-60','software-'+str(fps))
        run('gpu-60',gpu=True);equal('software-60','gpu-60')
        for tick,label in ((80,'doorway'),(180,'fight')):
            run(label,ticks=tick,extra=('--capture-alpha','500'))
            run(label+'-gpu',ticks=tick,fps=120,gpu=True,extra=('--capture-alpha','500','--stalls'))
            equal(label,label+'-gpu')
        run('resumed',fps=240,load=out/'doorway.sfe',extra=('--stalls',));equal('software-60','resumed')
        run('retry',extra=('--retry-on-clear',));equal('software-60','retry')
        receipt=dict(passed=True,results=results,scope='Two independently timed walkers enter separate low doors and clear the sentry; cadence, midpoint GPU and checkpoint comparisons. Physical handling, lifecycle and campaign/editor acceptance remain separate.')
    except Exception as error:receipt=dict(passed=False,results=results,error=str(error))
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(json.dumps(receipt,indent=2));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
