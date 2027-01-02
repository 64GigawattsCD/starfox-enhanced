"""Hidden/silent presentation checks for independently turning stationary walkers."""
import argparse,json,os,re,struct,subprocess
from pathlib import Path

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','assets','output'):parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--ship-classes',action='store_true',help='Use Interceptor P1 and Sentinel P2')
    args=parser.parse_args();exe=args.exe.resolve();assets=args.assets.resolve();out=args.output.resolve()
    if not exe.is_file() or not assets.is_file():parser.error('Existing executable and assets required')
    if out.exists():parser.error('Use a fresh output directory')
    out.mkdir(parents=True)
    with assets.open('rb') as source:manifest=struct.unpack_from('<I',source.read(12),8)[0]
    replay=out/'turn.inputs';identity='ALL_RANGE_V1'+('_SHIPS_V1_1_2' if args.ship_classes else '');rows=[f'SFE_COOP_INPUT_V1 {identity} {manifest}']
    for tick in range(64):
        p1=p2=128 if tick==0 else 0
        if 15<=tick<32:p1|=256;p2|=512
        if 32<=tick<48:p1|=512
        rows.append(f'{tick} {p1} {p2}')
    replay.write_text('\n'.join(rows)+'\n',encoding='ascii')
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    results=[]
    def run(name,ticks=18,fps=60,gpu=False,load=None,extra=()):
        command=[str(exe),'--arena',str(assets),'--hidden','--ticks',str(ticks),'--fps',str(fps),
                 '--replay',str(replay),'--capture-alpha','500','--capture',str(out/(name+'.bmp')),
                 '--save',str(out/(name+'.sfe'))]
        if args.ship_classes and not load:command+=['--p1-ship','interceptor','--p2-ship','sentinel']
        if gpu:command.append('--gpu')
        if load:command+=['--load',str(load)]
        command+=list(extra)
        with (out/(name+'.log')).open('w') as log:
            done=subprocess.run(command,cwd=exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=120,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(out/(name+'.log')).read_text(errors='replace')
        match=re.search(r'checksum=([0-9a-f]+)',text)
        if done.returncode or not match or (gpu and 'arena_geometry=gpu' not in text):raise RuntimeError(name+': '+text[-1600:])
        paused=int(re.search(r'paused_frames=(\d+)',text)[1])
        if '--pause-frames' in extra and paused!=9:raise RuntimeError('Scheduled pause was not exercised')
        data=(out/(name+'.sfe')).read_bytes()
        if struct.unpack_from('<H',data,8)[0]!=(8 if args.ship_classes else 2):raise RuntimeError('Unexpected save format change')
        offset=3 if args.ship_classes else 0
        if args.ship_classes and data[24:27]!=bytes([2,1,2]):raise RuntimeError('Ship class identity was not saved')
        positions=[struct.unpack_from('<iii',data,32+offset+p*24) for p in range(2)]
        if positions!=[(-32*256,-24*256,0),(32*256,-24*256,0)]:raise RuntimeError('Turning moved a pilot')
        if any(data[80+offset+p*2]!=2 for p in range(2)):raise RuntimeError('Walker mode lost')
        item=dict(case=name,ticks=ticks,fps=fps,gpu=gpu,paused_frames=paused,state=match[1],positions=positions)
        results.append(item);print(json.dumps(item),flush=True)
    def equal(a,b):
        for suffix in ('.bmp','.sfe'):
            if (out/(a+suffix)).read_bytes()!=(out/(b+suffix)).read_bytes():raise RuntimeError(a+' differs from '+b+suffix)
    try:
        run('turn-60')
        for fps in (30,120,240):
            run('turn-'+str(fps),fps=fps,extra=('--stalls','--pause-at-frame','80','--pause-frames','9') if fps==120 else ())
            equal('turn-60','turn-'+str(fps))
        run('turn-gpu',gpu=True);equal('turn-60','turn-gpu')
        run('checkpoint',ticks=16)
        run('resumed',load=out/'checkpoint.sfe',fps=120,extra=('--stalls',));equal('turn-60','resumed')
        run('independent-stop',ticks=34)
        run('independent-stop-gpu',ticks=34,gpu=True);equal('independent-stop','independent-stop-gpu')
        run('settled',ticks=64)
        run('settled-gpu',ticks=64,gpu=True);equal('settled','settled-gpu')
        receipt=dict(passed=True,results=results,scope='Independent turn/reverse/stop presentation; stationary positions and saved ship/vehicle identity; software/GPU and cadence equality. Restored presentation history rebuilds over two observed ticks.')
    except Exception as error:receipt=dict(passed=False,results=results,error=str(error))
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
