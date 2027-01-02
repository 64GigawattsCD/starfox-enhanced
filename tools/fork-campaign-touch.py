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
    parser.add_argument('--touch-players',type=int,choices=range(4),default=0)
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
    launch_actions=['tap@120@230','tap@20@230','tap@20@100']+['tap@20@144']*args.touch_players+['tap@20@102']
    continue_mask=(args.touch_players+1)%4
    continue_actions=['tap@20@100']+['tap@20@144']*continue_mask+['tap@20@116']
    try:
        for name,actions in (
            ('page-and-back','0:tap@-20@52,1:tap@120@230,2:tap@230@230'),
            ('details-and-back','0:tap@20@100,1:tap@230@230,2:tap@230@230'),
            ('strategy-launch',','.join(f'{i}:{action}' for i,action in enumerate(launch_actions))),
            ('strategy-continue',','.join(f'{i}:{action}' for i,action in enumerate(continue_actions)))):
            data=out/name;data.mkdir()
            if name=='strategy-continue':
                previous=next((out/'strategy-launch').rglob('interception-checkpoint.sfe'))
                checkpoint=data/previous.relative_to(out/'strategy-launch');checkpoint.parent.mkdir(parents=True)
                checkpoint.write_bytes(previous.read_bytes())
            case_env=env|dict(STARFOX_TEST_DATA_DIRECTORY=str(data),STARFOX_TEST_CAMPAIGN_ACTIONS=actions,
                STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(data/'menu.bmp'),
                STARFOX_TEST_INTERCEPTION_TICKS='601' if name=='strategy-continue' else '600',STARFOX_TEST_INTERCEPTION_VERIFY='1')
            with (data/'runtime.log').open('w') as log:
                result=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],
                    cwd=args.exe.parent,env=case_env,stdout=log,stderr=subprocess.STDOUT,timeout=180,
                    creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if result.returncode or not (data/'menu.bmp').is_file():raise RuntimeError(name+': menu failed')
            saves=list(data.rglob('interception-checkpoint.sfe'))
            row=dict(case=name)
            if name.startswith('strategy-'):
                if len(saves)!=1 or saves[0].read_bytes()!=args.expected_save.read_bytes():raise RuntimeError('Touch launch changed strategic checkpoint')
                resumed=name=='strategy-continue';mask=continue_mask if resumed else args.touch_players
                if f'interception_library resume={int(resumed)} touch_players={mask} ' not in (data/'runtime.log').read_text(errors='replace'):raise RuntimeError('Library did not forward selected touch ownership')
                row['touch_players']=mask
                row['save_sha256']=hashlib.sha256(saves[0].read_bytes()).hexdigest()
            elif saves:raise RuntimeError('Menu cancellation unexpectedly started a campaign')
            receipt['cases'].append(row)
        receipt.update(passed=True,scope='Synthetic SDL fingers plus emulated-mouse duplicates, hidden desktop menu and deterministic strategy checkpoint; no Android physical acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
