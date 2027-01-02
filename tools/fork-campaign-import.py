"""Hidden pack-import installation, reimport preservation and touch-launch checks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','scenario','expected-save','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    library=out/'packs';data=out/'data';data.mkdir()
    invalid=out/'invalid.sfei';invalid.write_bytes(b'invalid selected pack')
    env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
    env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',
        STARFOX_TEST_FRAMES='20000',STARFOX_TEST_UNPACED='1',STARFOX_TEST_DATA_DIRECTORY=str(data),
        STARFOX_TEST_INTERCEPTION_TICKS='600',STARFOX_TEST_INTERCEPTION_VERIFY='1',
        SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    try:
        saved=None;installed=None
        for name,source,actions in (
            ('install-and-launch',args.scenario,'0:tap@230@32,1:tap@20@84,2:tap@20@102'),
            ('identical-reimport',args.scenario,'0:import,1:escape'),
            ('invalid-import',invalid,'0:import,1:escape')):
            capture=out/(name+'.bmp')
            case_env=env|dict(STARFOX_TEST_CAMPAIGN_IMPORT=str(source.resolve()),
                STARFOX_TEST_CAMPAIGN_ACTIONS=actions,STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(capture))
            with (out/(name+'.log')).open('w') as log:
                result=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],
                    cwd=args.exe.parent,env=case_env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                    creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if result.returncode or not capture.is_file():raise RuntimeError(name+': UI failed')
            packs=list(library.glob('*.sfei'));saves=list(data.rglob('interception-checkpoint.sfe'))
            if len(packs)!=1 or packs[0].read_bytes()!=args.scenario.read_bytes():raise RuntimeError('Import changed or duplicated pack')
            if len(saves)!=1 or saves[0].read_bytes()!=args.expected_save.read_bytes():raise RuntimeError('Import/launch changed progress')
            if name=='install-and-launch':saved=saves[0].read_bytes();installed=packs[0].stat().st_mtime_ns
            elif saved!=saves[0].read_bytes() or installed!=packs[0].stat().st_mtime_ns:raise RuntimeError('Reimport rewrote installed content or progress')
            if list(library.glob('*.sfe-tmp-*')):raise RuntimeError('Import left a transaction file')
            receipt['cases'].append(dict(case=name,save_sha256=hashlib.sha256(saved).hexdigest()))
        receipt.update(passed=True,scope='Real SDL file reading and atomic installation through hidden UI; picker selection injected, no Android document-picker acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
