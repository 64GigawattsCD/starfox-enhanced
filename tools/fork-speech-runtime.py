"""Hidden, dummy-device speech routing checks against an existing co-op replay."""
import argparse
import copy
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent/'campaign'))
from project import load
from compile import encode
from native import read_bundle
from speech_cache import compile_cache


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','project','replay','wav','output','dialogue-reference'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    project=load(args.project);image,symbols,manifest=read_bundle(args.assets,'ex')
    pack=out/'campaign.sfcp';pack.write_bytes(encode(project,image,manifest,symbols))
    line=project['dialogue'][0]
    edges=args.dialogue_reference.read_text(errors='replace')
    expected_triggers=len(re.findall(r'^dialogue-edge tick=\d+ active=1 visible=1 alternate=[01] address=\d+ id='+re.escape(line['id'])+r'$',edges,re.M))
    if not expected_triggers:raise RuntimeError('Independent native dialogue reference has no matching activations')
    recipe=dict(format_version=1,profiles=[dict(id='test-pilot',description='Synthetic PCM test fixture; not a generated voice')],clips=[dict(dialogue=line['id'],profile='test-pilot',file=args.wav.name,priority=2)])
    valid=out/'valid.sfevoice';valid.write_bytes(compile_cache(project,recipe,args.wav.parent)[0])
    changed=copy.deepcopy(project);changed['dialogue'][0]['text']='STALE TEST LINE'
    stale=out/'stale.sfevoice';stale.write_bytes(compile_cache(changed,recipe,args.wav.parent)[0])
    results=[];receipt=dict(passed=False,cases=results)
    try:
        reference=None;audio_reference=None;save_reference=None;muted_audio=None
        for name,cache,volume in [('original',None,100),('cached',valid,100),('muted',valid,0),('stale',stale,100)]:
            folder=out/name;folder.mkdir();settings=folder/'campaigns'/('pack-'+project['id'])/('revision-'+str(project['revision']));settings.mkdir(parents=True)
            (settings/'pregame.cfg').write_text('SFE_PREGAME_V15\nTIMING_MODE 0\nPRESENTATION_FPS 60\nMUSIC_VOLUME 0\nSFX_VOLUME 100\nMSU1_MUSIC 0\nON_SCREEN_CONTROLS 0\nGOD_MODE 0\nVSYNC 0\n')
            env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
            env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',STARFOX_TEST_FRAMES='20000',STARFOX_TEST_DATA_DIRECTORY=str(folder),STARFOX_TEST_MAP='LEVEL1_1',STARFOX_TEST_SKIP_PREROLL='1',STARFOX_TEST_PREROLL_TICKS='0',STARFOX_TEST_WINDOW_SIZE='640x480',STARFOX_TEST_RENDERER='SOFTWARE',STARFOX_TEST_PRESENTATION_FPS='60',STARFOX_TEST_UNPACED='1',STARFOX_TEST_COOP_REPLAY=str(args.replay.resolve()),STARFOX_TEST_TIMING_MODE='UNLOCKED',STARFOX_TEST_AUDIO_SIGNATURES='1',STARFOX_TEST_STATE_ACTIONS='1000:1',STARFOX_TEST_STATE_DIRECTORY=str(folder/'slots'),SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
            for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
            command=[str(args.exe.resolve()),'--campaign',str(pack),'--players','2']
            if cache:command+=['--speech-cache',str(cache),'--speech-volume',str(volume)]
            with (folder/'runtime.log').open('w') as log:
                process=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            text=(folder/'runtime.log').read_text(errors='replace')
            trace=re.findall(r'^coop-replay tick=(\d+) state=([0-9a-f]+)',text,re.M)
            signatures=re.findall(r'^audio-frame:.*$',text,re.M)
            saved=list((folder/'slots').glob('*.sfe'))
            if process.returncode or not trace or not signatures or len(saved)!=1:raise RuntimeError(name+': missing successful replay/audio/save evidence')
            checkpoint=saved[0].read_bytes();triggers=re.findall(r'^speech-trigger .*$',text,re.M)
            if name=='original':reference=trace;audio_reference=signatures;save_reference=checkpoint
            elif trace!=reference or checkpoint!=save_reference:raise RuntimeError(name+': speech changed simulation or saved native audio state')
            if name in ('cached','muted') and (len(triggers)!=expected_triggers or any('accepted=1' not in trigger for trigger in triggers) or 'matched=1' not in text):raise RuntimeError(name+': cached activations differ from independent native reference')
            if name=='muted':
                muted_audio=signatures
                if signatures==audio_reference:raise RuntimeError('Matched chatter was not audibly suppressed')
            if name=='stale' and (triggers or signatures!=audio_reference or 'matched=0' not in text):raise RuntimeError('Stale text did not retain exact native fallback')
            results.append(dict(case=name,checkpoints=len(trace),final_state=trace[-1][1],audio_blocks=len(signatures),triggers=len(triggers),save_sha256=hashlib.sha256(checkpoint).hexdigest()))
        cached_text=(out/'cached/runtime.log').read_text(errors='replace')
        if re.findall(r'^audio-frame:.*$',cached_text,re.M)==muted_audio:raise RuntimeError('Cached PCM volume did not affect output')
        receipt.update(passed=True,expected_triggers=expected_triggers,scope='Existing synthetic PCM fixture only. Exact replay/native-state parity, native dialogue activation count, audible chatter suppression, speech volume and stale-text fallback. No spoken-word listening or mobile acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
