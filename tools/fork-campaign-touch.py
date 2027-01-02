"""Hidden, silent campaign-library finger navigation and strategic launch checks."""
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
    library=out/'packs';library.mkdir();(library/'b-patrol.sfei').write_bytes(args.scenario.read_bytes())
    (library/'a-invalid.sfcp').write_bytes(b'invalid test pack')
    # Malformed entries remain visible but cannot launch; enough entries to
    # exercise paging without duplicating a ROM or inventing accepted packs.
    for n in range(9):(library/f'z{n}.sfcp').write_bytes(b'invalid test pack')
    env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
    env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',
               STARFOX_TEST_FRAMES='20000',STARFOX_TEST_UNPACED='1',
               SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    try:
        for name,actions in (
            ('page-and-back','0:tap@-20@52,1:tap@120@230,2:tap@230@230'),
            ('details-and-back','0:tap@20@100,1:tap@230@230,2:tap@230@230'),
            ('strategy-launch','0:tap@120@230,1:tap@20@230,2:tap@20@100,3:tap@20@102')):
            data=out/name;data.mkdir()
            case_env=env|dict(STARFOX_TEST_DATA_DIRECTORY=str(data),STARFOX_TEST_CAMPAIGN_ACTIONS=actions,
                STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(data/'menu.bmp'),
                STARFOX_TEST_INTERCEPTION_TICKS='600',STARFOX_TEST_INTERCEPTION_VERIFY='1')
            with (data/'runtime.log').open('w') as log:
                result=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],
                    cwd=args.exe.parent,env=case_env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                    creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if result.returncode or not (data/'menu.bmp').is_file():raise RuntimeError(name+': menu failed')
            saves=list(data.rglob('interception-checkpoint.sfe'))
            row=dict(case=name)
            if name=='strategy-launch':
                if len(saves)!=1 or saves[0].read_bytes()!=args.expected_save.read_bytes():raise RuntimeError('Touch launch changed strategic checkpoint')
                row['save_sha256']=hashlib.sha256(saves[0].read_bytes()).hexdigest()
            elif saves:raise RuntimeError('Menu cancellation unexpectedly started a campaign')
            receipt['cases'].append(row)
        receipt.update(passed=True,scope='Synthetic SDL fingers plus emulated-mouse duplicates, hidden desktop menu and deterministic strategy checkpoint; no Android physical acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
