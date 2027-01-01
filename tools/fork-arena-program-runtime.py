"""Hidden/silent programmed sentry telegraph, co-op clear and checkpoint checks."""
import argparse,json,os,re,struct,subprocess
from pathlib import Path

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','assets','output'):parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--patrol',action='store_true',help='Validate the moving sentry preset')
    parser.add_argument('--shields',action='store_true',help='Validate independent shield weak points')
    args=parser.parse_args();exe=args.exe.resolve();assets=args.assets.resolve();out=args.output.resolve()
    if args.patrol and args.shields:parser.error('Choose patrol or shield preset')
    if not exe.is_file() or not assets.is_file():parser.error('Existing executable and assets required')
    if out.exists():parser.error('Use a fresh output directory')
    out.mkdir(parents=True);results=[]
    preset='--shield-sentry' if args.shields else '--patrol-sentry' if args.patrol else '--pulse-sentry'
    final_ticks=360 if args.patrol or args.shields else 240
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    def execute(name,options):
        with (out/(name+'.log')).open('w') as log:
            done=subprocess.run([str(exe),'--arena',str(assets),'--hidden','--boss',*options],cwd=exe.parent,
                env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(out/(name+'.log')).read_text(errors='replace')
        if done.returncode:raise RuntimeError(name+': '+text[-1800:])
        return text
    def decode(path):
        data=path.read_bytes()
        if int.from_bytes(data[8:10],'little')!=(7 if args.shields else 6 if args.patrol else 5):raise RuntimeError('Program save version mismatch')
        count=data[246];at=247+14*count
        health=struct.unpack_from('<H',data,at+42)[0]
        delay=struct.unpack_from('<H',data,at+44)[0]
        program=at+3512;phases=data[program];runtime=program+1+14*phases+(4 if args.patrol or args.shields else 0)
        parts=[]
        if args.shields:
            count=data[runtime];runtime+=1
            for i in range(count):
                part=struct.unpack_from('<3H3hH',data,runtime);runtime+=14
                parts.append(dict(id=part[0],maximum=part[1],radius=part[2],offset=part[3:6],health=part[6]))
        return dict(health=health,delay=delay,phase=data[runtime],stage=data[runtime+1],target=data[runtime+2],
                    aim=struct.unpack_from('<iii',data,runtime+3),phases=phases,parts=parts)
    try:
        execute('identity',[preset,'--ticks','1','--record',str(out/'identity.inputs')])
        header=(out/'identity.inputs').read_text().splitlines()[0]
        if ('ALL_RANGE_PROGRAM_V3_' if args.shields else 'ALL_RANGE_PROGRAM_V2_' if args.patrol else 'ALL_RANGE_PROGRAM_V1_') not in header:raise RuntimeError('Program recording identity missing')
        replay=out/'fight.inputs';rows=[header]
        for tick in range(final_ticks):
            masks=[]
            for p in range(2):
                mask=128 if tick==0 else 0
                if tick>=15:mask|=16384
                if 15<=tick<23+p:mask|=2048
                if tick>=26:mask|=32768
                masks.append(mask)
            rows.append(f'{tick} {masks[0]} {masks[1]}')
        replay.write_text('\n'.join(rows)+'\n')
        def run(name,ticks=final_ticks,fps=60,gpu=False,load=None,extra=()):
            opts=['--ticks',str(ticks),'--fps',str(fps),'--replay',str(replay),'--capture',str(out/(name+'.bmp')),'--save',str(out/(name+'.sfe'))]
            opts+=['--load',str(load)] if load else [preset]
            if gpu:opts.append('--gpu')
            if ticks==final_ticks:opts.append('--require-clear')
            opts+=list(extra);text=execute(name,opts)
            state=re.search(r'checksum=([0-9a-f]+)',text)
            boss=re.search(r'arena_boss_health=(\d+) clear_tick=(\d+) damage1=(\d+) damage2=(\d+) hp1=(\d+) hp2=(\d+)',text)
            if not state or not boss or (gpu and 'arena_geometry=gpu' not in text):raise RuntimeError('Missing runtime evidence')
            if ticks==final_ticks and (int(boss[1]) or not all(map(int,boss.groups()[1:]))):raise RuntimeError('Two living contributors did not clear')
            saved=decode(out/(name+'.sfe'))
            item=dict(case=name,ticks=ticks,fps=fps,gpu=gpu,state=state[1],boss=list(map(int,boss.groups())),saved=saved)
            results.append(item);print(json.dumps(item),flush=True)
        def equal(a,b):
            for suffix in ('.bmp','.sfe'):
                if (out/(a+suffix)).read_bytes()!=(out/(b+suffix)).read_bytes():raise RuntimeError(a+' differs from '+b+suffix)
        run('software-60')
        for fps in (30,120,240):
            run('software-'+str(fps),fps=fps,extra=('--stalls','--pause-at-frame','13','--pause-frames','9') if fps==120 else ())
            equal('software-60','software-'+str(fps))
        run('gpu-60',gpu=True);equal('software-60','gpu-60')
        run('charge',ticks=8);run('charge-gpu',ticks=8,gpu=True);equal('charge','charge-gpu')
        if decode(out/'charge.sfe')['stage']!=1:raise RuntimeError('Charge capture missed telegraph')
        run('recovery',ticks=20);run('recovery-gpu',ticks=20,gpu=True);equal('recovery','recovery-gpu')
        if decode(out/'recovery.sfe')['stage']!=2:raise RuntimeError('Recovery capture missed open core')
        late_tick=144 if not args.patrol else 30
        run('late-charge',ticks=late_tick);run('late-charge-gpu',ticks=late_tick,gpu=True);equal('late-charge','late-charge-gpu')
        if not args.patrol and (decode(out/'late-charge.sfe')['phase']!=2 or decode(out/'late-charge.sfe')['stage']!=1):raise RuntimeError('Late capture missed final-phase telegraph')
        if args.shields:
            run('parts-damaged',ticks=45);run('parts-damaged-gpu',ticks=45,gpu=True);equal('parts-damaged','parts-damaged-gpu')
            parts=decode(out/'parts-damaged.sfe')['parts']
            if not all(0<p['health']<p['maximum'] for p in parts):raise RuntimeError('Capture missed independently damaged parts')
            run('parts-resumed',load=out/'parts-damaged.sfe',fps=120);equal('software-60','parts-resumed')
        run('resumed',load=out/'charge.sfe',fps=120,extra=('--stalls',));equal('software-60','resumed')
        run('retry',extra=('--retry-on-clear',));equal('software-60','retry')
        receipt=dict(passed=True,results=results,scope='Three-phase sentry (optional patrol or independent shields): two-player clear, telegraph/recovery captures, program-bound replay, exact cadence/GPU/save/retry comparisons. Mission authoring and general boss variety remain separate.')
    except Exception as error:receipt=dict(passed=False,results=results,error=str(error))
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
