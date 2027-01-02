"""Hidden/silent real arena-host mech combat batch; needs existing user assets."""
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
    parser.add_argument('--ground',action='store_true',help='Use the mixed mech/tank arena and recorded independent turret controls')
    parser.add_argument('--interpolation',action='store_true',help='Also verify moving chassis at bounded sub-tick capture fractions')
    args=parser.parse_args();exe=args.exe.resolve();assets=args.assets.resolve();out=args.output.resolve()
    if not exe.is_file() or not assets.is_file():parser.error('Existing executable and local assets required')
    if out.exists():parser.error('Use a fresh receipt directory')
    out.mkdir(parents=True)
    with assets.open('rb') as source:manifest=struct.unpack_from('<I',source.read(12),8)[0]
    replay=out/'mechs.inputs';rows=[f'SFE_COOP_INPUT_V1 ALL_RANGE_BOSS_V1_{"GROUND" if args.ground else "MECHS"}_V1 {manifest}']
    for tick in range(120):
        masks=[]
        for p in range(2):
            mask=128 if tick==0 else 16384|32768
            if p==0 and 10<=tick<20:mask=2048|32768
            if args.ground and p==1:
                if 1<=tick<=4:mask=16384|4  # brake + aim up, independent of hull throttle
                if 10<=tick<20:mask|=256    # turn hull while gun remains on boss
                if 65<=tick<70:mask|=1
                if 70<=tick<75:mask|=2
            if tick==80+p*10:mask=128
            if tick>80+p*10:mask=16384
            masks.append(mask)
        rows.append(f'{tick} {masks[0]} {masks[1]}')
    replay.write_text('\n'.join(rows)+'\n',encoding='ascii')
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    results=[]
    def run(name,ticks=120,fps=60,gpu=False,load=None,extra=()):
        cmd=[str(exe),'--arena',str(assets),'--hidden','--boss','--ticks',str(ticks),'--fps',str(fps),'--replay',str(replay),
             '--capture',str(out/(name+'.bmp')),'--save',str(out/(name+'.sfe'))]
        cmd+=['--load',str(load)] if load else ['--ground-pair' if args.ground else '--mechs']
        if gpu:cmd+=['--gpu']
        if ticks==120:cmd+=['--require-clear']
        cmd+=list(extra)
        with (out/(name+'.log')).open('w') as log:
            done=subprocess.run(cmd,cwd=exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(out/(name+'.log')).read_text(errors='replace')
        if done.returncode:raise RuntimeError(name+': '+text[-1800:])
        if gpu and 'arena_geometry=gpu' not in text:raise RuntimeError('GPU geometry not selected')
        state=re.search(r'checksum=([0-9a-f]+)',text)
        boss=re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+) hp1=(\d+) hp2=(\d+)',text)
        mech=re.search(r'arena_mechs occupancy=(\d+),(\d+) body10=(\d+),(-?\d+),(-?\d+),(-?\d+) body20=(\d+),(-?\d+),(-?\d+),(-?\d+)',text)
        if not state or not boss or not mech:raise RuntimeError('Missing combat/mech evidence')
        values=list(map(int,boss.groups()));vehicles=list(map(int,mech.groups()))
        if ticks==120 and (values[0] or not all(values[1:])):raise RuntimeError('Two living boss contributors required')
        expected=(10,20) if ticks<=80 else (0,20) if ticks<=90 else (0,0)
        if tuple(vehicles[:2])!=expected:raise RuntimeError('Unexpected dock/eject occupancy')
        if vehicles[5]<=-1400*256 or vehicles[9]!=-1400*256:raise RuntimeError('Independent chassis movement missing')
        if struct.unpack_from('<H',(out/(name+'.sfe')).read_bytes(),8)[0]!=(11 if args.ground else 10):raise RuntimeError('Ground save envelope missing')
        item=dict(case=name,ticks=ticks,fps=fps,gpu=gpu,state=state[1],boss=values,mechs=vehicles)
        results.append(item);print(json.dumps(item),flush=True)
    def equal(a,b):
        for suffix in ('.sfe','.bmp'):
            if (out/(a+suffix)).read_bytes()!=(out/(b+suffix)).read_bytes():raise RuntimeError(a+' differs from '+b+suffix)
    try:
        run('software-60')
        run('software-120',fps=120,extra=('--stalls','--pause-at-frame','13','--pause-frames','9'));equal('software-60','software-120')
        run('gpu-60',gpu=True);equal('software-60','gpu-60')
        run('fight',ticks=30);run('mixed',ticks=85)
        run('resumed',fps=240,load=out/'fight.sfe',extra=('--stalls',));equal('software-60','resumed')
        run('retry',extra=('--retry-on-clear',));equal('software-60','retry')
        if args.interpolation:
            for name,alpha in (('motion-start',0),('motion-half',500),('motion-end',1000)):
                run(name,ticks=15,extra=('--capture-alpha',str(alpha)))
            run('motion-half-fast',ticks=15,fps=240,extra=('--capture-alpha','500','--stalls'))
            run('motion-half-gpu',ticks=15,gpu=True,extra=('--capture-alpha','500'))
            equal('motion-half','motion-half-fast');equal('motion-half','motion-half-gpu')
            save=(out/'motion-half.sfe').read_bytes()
            if any((out/(name+'.sfe')).read_bytes()!=save for name in ('motion-start','motion-end')):
                raise RuntimeError('Interpolation changed authoritative combat save')
            if (out/'motion-start.bmp').read_bytes()==(out/'motion-end.bmp').read_bytes():
                raise RuntimeError('Moving chassis capture endpoints are identical')
        receipt=dict(passed=True,results=results,scope=('Mixed mech/tank controls and barrel weapons. ' if args.ground else '')+'Existing desktop arena: two docked pilots clear the sentry, one chassis moves, both eject independently and leave bodies; cadence/stall/pause, GPU, saved continuation and retry match. Production assets, mobile and human handling remain open; optional interpolation cases compare sub-tick views without changing saves.')
    except Exception as error:receipt=dict(passed=False,results=results,error=str(error))
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(receipt,indent=2));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
