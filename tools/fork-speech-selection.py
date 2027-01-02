"""Hidden speech-menu launch, native fallback and mid-dialogue Continue checks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','reference','replay','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    reference=json.loads((args.reference/'receipt.json').read_text())
    if not reference['passed']:raise RuntimeError('Successful speech runtime reference required')
    original=(args.reference/'original/runtime.log').read_text()
    expected=re.findall(r'^coop-replay tick=(\d+) state=([0-9a-f]+)',original,re.M)
    expected_audio=re.findall(r'^audio-frame:.*$',original,re.M)
    # Read pack identity from the validated reference's isolated settings folder.
    identity=next((args.reference/'original/campaigns').iterdir()).name
    revision=next((args.reference/'original/campaigns'/identity).iterdir()).name
    library=out/'packs';library.mkdir()
    (library/'campaign.sfcp').write_bytes((args.reference/'campaign.sfcp').read_bytes())
    (library/'campaign.sfevoice').write_bytes((args.reference/'valid.sfevoice').read_bytes())
    saved=next((args.reference/'cached/slots').glob('*.sfe')).read_bytes()
    results=[];receipt=dict(passed=False,cases=results)
    try:
        cached_audio=None
        for name in ('original','cached','continue','cached-30','cached-120'):
            fps=30 if name=='cached-30' else 120 if name=='cached-120' else 60
            folder=out/name;folder.mkdir();settings=folder/'campaigns'/identity/revision;settings.mkdir(parents=True)
            (settings/'pregame.cfg').write_text('SFE_PREGAME_V15\nTIMING_MODE 0\nPRESENTATION_FPS 60\nMUSIC_VOLUME 0\nSFX_VOLUME 100\nMSU1_MUSIC 0\nON_SCREEN_CONTROLS 0\nGOD_MODE 0\nVSYNC 0\n')
            if name=='continue':(settings/'campaign-checkpoint.sfe').write_bytes(saved)
            keys=['down','down','enter']
            if name!='original':keys+=['down','down','down','right','down','left','up','up','up']
            if name!='continue' and name!='original':keys+=['up']
            keys+=['enter']
            env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
            env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',STARFOX_TEST_FRAMES='20000',STARFOX_TEST_DATA_DIRECTORY=str(folder),STARFOX_TEST_MAP='LEVEL1_1',STARFOX_TEST_SKIP_PREROLL='1',STARFOX_TEST_PREROLL_TICKS='0',STARFOX_TEST_WINDOW_SIZE='640x480',STARFOX_TEST_RENDERER='SOFTWARE',STARFOX_TEST_PRESENTATION_FPS='60',STARFOX_TEST_UNPACED='1',STARFOX_TEST_COOP_REPLAY=str(args.replay.resolve()),STARFOX_TEST_TIMING_MODE='UNLOCKED',STARFOX_TEST_AUDIO_SIGNATURES='1',STARFOX_TEST_CAMPAIGN_ACTIONS=','.join(f'{i}:{key}' for i,key in enumerate(keys)),STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(folder/'menu.bmp'),SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
            env['STARFOX_TEST_PRESENTATION_FPS']=str(fps)
            for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
            command=[str(args.exe.resolve()),'--campaign-library',str(library)]
            with (folder/'runtime.log').open('w') as log:
                process=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            text=(folder/'runtime.log').read_text(errors='replace')
            actual=re.findall(r'^coop-replay tick=(\d+) state=([0-9a-f]+)',text,re.M)
            wanted=expected if name!='continue' else [row for row in expected if int(row[0])>333]
            if process.returncode or actual!=wanted or not (folder/'menu.bmp').is_file():raise RuntimeError(name+': menu launch or gameplay trace failed')
            triggers=re.findall(r'^speech-trigger .*$',text,re.M)
            signatures=re.findall(r'^audio-frame:.*$',text,re.M)
            if name=='original':
                if triggers or 'speech-cache clips=' in text or signatures!=expected_audio:raise RuntimeError('Default menu choice changed native audio')
            else:
                count=reference['expected_triggers']-(1 if name=='continue' else 0)
                if len(triggers)!=count or 'matched=1 volume=90' not in text:raise RuntimeError(name+': selection, volume or loaded-line cancellation failed')
                if name=='continue' and 'campaign-resumed mission=0 clears=0 tick=333' not in text:raise RuntimeError('Continue did not load the mid-dialogue checkpoint')
                if name=='cached':cached_audio=signatures
                elif name.startswith('cached-') and signatures!=cached_audio:raise RuntimeError(name+': presentation rate changed speech/audio output')
            results.append(dict(case=name,fps=fps,checkpoints=len(actual),final_state=actual[-1][1],triggers=len(triggers),menu_sha256=hashlib.sha256((folder/'menu.bmp').read_bytes()).hexdigest()))
        receipt['passed']=True
    except (RuntimeError,OSError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
