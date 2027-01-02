"""Hidden, silent desktop rendering checks for an existing mixed ground save."""
import argparse, hashlib, json, os, re, subprocess
from pathlib import Path

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','fixture','output'):parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--end-tick',type=int,default=12)
    args=parser.parse_args();out=args.output.resolve()
    if out.exists():parser.error('Use a fresh receipt directory')
    for p in (args.exe,args.assets,args.fixture):
        if not p.is_file():parser.error('Executable, user assets and checkpoint must exist')
    out.mkdir(parents=True)
    env=os.environ.copy();env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipts=[]
    for name,fps,gpu in (('software60',60,False),('software240',240,False),('gpu60',60,True)):
        cmd=[str(args.exe.resolve()),'--arena',str(args.assets.resolve()),'--boss','--hidden','--load',str(args.fixture.resolve()),
             '--ticks',str(args.end_tick),'--fps',str(fps),'--capture-alpha','500','--capture',str(out/(name+'.bmp')),'--save',str(out/(name+'.sfe'))]
        if gpu:cmd+=['--gpu']
        with (out/(name+'.log')).open('w') as log:
            result=subprocess.run(cmd,cwd=args.exe.resolve().parent,env=env,stdout=log,stderr=subprocess.STDOUT,
                timeout=180,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        log=(out/(name+'.log')).read_text(errors='replace')
        if result.returncode:raise RuntimeError(name+': '+log[-2000:])
        if gpu and 'arena_geometry=gpu' not in log:raise RuntimeError('GPU geometry missing')
        if 'arena_mechs occupancy=10,20' not in log:raise RuntimeError('Both occupied bodies required')
        state=re.search(r'checksum=([0-9a-f]+)',log)
        if not state:raise RuntimeError('Missing state hash')
        receipts.append(dict(name=name,state=state[1],save_sha256=hashlib.sha256((out/(name+'.sfe')).read_bytes()).hexdigest(),image_sha256=hashlib.sha256((out/(name+'.bmp')).read_bytes()).hexdigest()))
    if len({r['save_sha256'] for r in receipts})!=1:raise RuntimeError('Render mode changed simulation save')
    if len({r['image_sha256'] for r in receipts})!=1:raise RuntimeError('Render mode changed the fixed-fraction capture')
    (out/'receipt.json').write_text(json.dumps(dict(check='mixed ground rendering',results=receipts),indent=2)+'\n')
    print('Mixed ground rendering passed:',len(receipts),'hidden runs, identical final saves')
if __name__=='__main__':main()
