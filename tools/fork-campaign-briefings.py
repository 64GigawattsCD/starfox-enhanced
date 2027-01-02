"""Hidden campaign briefing navigation and read-only library checks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','pack','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--pages',type=int,default=2,choices=range(2,33),help='Expected briefing pages to inspect')
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    library=out/'packs';library.mkdir();installed=library/'briefed.sfcp';installed.write_bytes(args.pack.read_bytes())
    original=installed.read_bytes();stamp=installed.stat().st_mtime_ns
    data=out/'data';data.mkdir();sentinel=data/'existing-progress';sentinel.write_bytes(b'keep progress')
    env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
    env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',STARFOX_TEST_FRAMES='100',
        STARFOX_TEST_UNPACED='1',STARFOX_TEST_DATA_DIRECTORY=str(data),SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[]);hashes={}
    try:
        cases=[
            ('touch-first',1,'0:tap@20@84,1:tap@20@145,4:escape,5:escape,6:escape'),
            ('touch-next',2,'0:tap@20@84,1:tap@20@145,2:tap@120@230,4:escape,5:escape,6:escape'),
            ('keyboard-first',6,'0:down,1:down,2:enter,3:down,4:down,5:down,6:enter,9:escape,10:escape,11:escape')]
        for page in range(3,args.pages+1):
            actions='0:tap@20@84,1:tap@20@145,'+','.join(f'{tick}:tap@120@230' for tick in range(2,page+1))
            actions+=f',{page+2}:escape,{page+3}:escape,{page+4}:escape'
            cases.append((f'touch-page-{page}',page,actions))
        for name,frame,actions in cases:
            capture=out/(name+'.bmp');case=env|dict(STARFOX_TEST_CAMPAIGN_ACTIONS=actions,
                STARFOX_TEST_CAMPAIGN_CAPTURE_FRAME=str(frame),STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(capture))
            with (out/(name+'.log')).open('w') as log:
                result=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],cwd=args.exe.parent,env=case,
                    stdout=log,stderr=subprocess.STDOUT,timeout=90,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if result.returncode or not capture.is_file():raise RuntimeError(name+': briefing UI failed')
            if installed.read_bytes()!=original or installed.stat().st_mtime_ns!=stamp:raise RuntimeError('Viewing rewrote campaign')
            if sentinel.read_bytes()!=b'keep progress' or list(data.rglob('*.sfe')):raise RuntimeError('Viewing changed progress')
            hashes[name]=hashlib.sha256(capture.read_bytes()).hexdigest();receipt['cases'].append(name)
        if hashes['touch-first']!=hashes['keyboard-first']:raise RuntimeError('Touch and keyboard show different pages')
        if hashes['touch-first']==hashes['touch-next']:raise RuntimeError('Next did not change page')
        if len({value for name,value in hashes.items() if name!='keyboard-first'})!=args.pages:raise RuntimeError('Expected distinct briefing pages')
        receipt.update(passed=True,pages=args.pages,capture_hashes=hashes,scope='Hidden desktop touch/keyboard navigation; no launch or gameplay changes; physical input and Android acceptance pending.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
