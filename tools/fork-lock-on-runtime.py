"""Silent desktop lock-on checks: co-op, cadence, checkpoint, retry and identity."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    exe,assets,output=(getattr(args,k).resolve() for k in ('exe','assets','output'))
    if not exe.is_file() or not assets.is_file() or output.exists():
        parser.error('Existing executable/assets and a fresh output directory required')
    output.mkdir(parents=True)
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):
        env['SDL_JOYSTICK_'+driver]='0'
    fresh=['--shield-sentry','--lock-on','--p1-ship','interceptor','--p2-ship','sentinel']
    results=[]

    def invoke(name,options,valid=True):
        log=output/(name+'.log')
        with log.open('w') as stream:
            process=subprocess.run([str(exe),'--arena',str(assets),'--boss','--hidden',*options],
                cwd=exe.parent,env=env,stdout=stream,stderr=subprocess.STDOUT,timeout=240,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=log.read_text(errors='replace')
        if (process.returncode==0)!=valid:raise RuntimeError(f'{name}: unexpected exit {process.returncode}: {text[-2000:]}')
        return text

    identity=output/'identity.inputs'
    invoke('identity',[*fresh,'--ticks','1','--record',str(identity)])
    header=identity.read_text(encoding='ascii').splitlines()[0]
    if '_SHIPS_V1_1_2_LOCK_V1 ' not in header:raise RuntimeError('Missing independent replay identity')
    replay=output/'lock.inputs'
    rows=[header]
    for tick in range(400):
        # Transform once; hold independently owned locks and fire after acquisition.
        mask=16|16384|(128 if tick==0 else 0)|(32768 if tick>=9 else 0)
        rows.append(f'{tick} {mask} {mask}')
    replay.write_text('\n'.join(rows)+'\n',encoding='ascii')

    def run(name,extra=(),ticks=400):
        save,capture=output/(name+'.sfe'),output/(name+'.bmp')
        text=invoke(name,[*(fresh if '--load' not in extra else []),'--replay',str(replay),
            '--ticks',str(ticks),'--save',str(save),'--capture',str(capture),
            *(['--require-clear'] if ticks==400 else []),*extra])
        state=re.search(r'arena_ticks=(\d+).*checksum=([0-9a-f]+) hidden=1',text)
        boss=re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+)',text)
        if not state or int(state[1])!=ticks or not boss:raise RuntimeError('Missing runtime metrics')
        if ticks==400 and (int(boss[1]) or not all(int(boss[i]) for i in (2,3,4))):raise RuntimeError('Both players must damage and clear boss')
        data=save.read_bytes()
        if data[8]!=9 or data[12]!=9 or data[25:27]!=bytes([1,2]):raise RuntimeError('Lost lock rules or ship classes')
        receipt=dict(case=name,state=state[2],clear_tick=int(boss[2]),damage=[int(boss[3]),int(boss[4])],
            save=hashlib.sha256(data).hexdigest(),capture=hashlib.sha256(capture.read_bytes()).hexdigest())
        results.append(receipt);print(json.dumps(receipt),flush=True)
        return receipt

    try:
        reference=run('software-60',['--fps','60'])
        for name,extra in [('software-30',['--fps','30']),
                           ('software-120-stalls',['--fps','120','--stalls','--pause-at-frame','40','--pause-frames','9']),
                           ('software-240',['--fps','240']),('retry',['--fps','60','--retry-on-clear'])]:
            actual=run(name,extra)
            if any(actual[k]!=reference[k] for k in ('state','save','capture')):raise RuntimeError(name+' diverged')
        if 'arena_retry count=1' not in (output/'retry.log').read_text():raise RuntimeError('Retry did not execute')
        acquiring=run('acquiring',['--fps','60'],ticks=9)
        gpu=run('acquiring-gpu',['--fps','60','--gpu'],ticks=9)
        if any(gpu[k]!=acquiring[k] for k in ('state','save','capture')):raise RuntimeError('GPU targeting view diverged')
        run('guided',['--fps','60'],ticks=11)
        resumed=run('resumed',['--fps','120','--stalls','--load',str(output/'guided.sfe')])
        if any(resumed[k]!=reference[k] for k in ('state','save','capture')):raise RuntimeError('Checkpoint continuation diverged')
        text=invoke('wrong-mode',['--shield-sentry','--p1-ship','interceptor','--p2-ship','sentinel','--replay',str(replay),'--ticks','1'],False)
        if 'Replay header does not match' not in text:raise RuntimeError('Wrong mode failed for unexpected reason')
        receipt=dict(passed=True,runs=results)
    except (RuntimeError,OSError,subprocess.TimeoutExpired) as error:
        receipt=dict(passed=False,error=str(error),runs=results)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    if not receipt['passed']:raise RuntimeError(receipt['error'])


if __name__=='__main__':main()
