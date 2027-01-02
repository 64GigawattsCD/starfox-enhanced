"""Hidden speech-sidecar import checks; synthetic silence, no audio playback."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import zlib


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    library=out/'packs';library.mkdir();data=out/'data';data.mkdir()
    u32=lambda n:struct.pack('<I',n)
    text=lambda s:u32(len(s))+s.encode()
    seal=lambda b:b+u32(zlib.crc32(b))
    # Decoder-valid native pack, never launched: no private assets or music.
    pack=b'SFECPK04'+b''.join(map(u32,(123,0,8,1,1,3)))
    pack+=text('voiced')+text('Speech import fixture')+text('LEVEL1_1')+u32(0)+u32(1)+u32(2)+text('radio-check')+u32(0)
    campaign=library/'voiced.sfcp';campaign.write_bytes(seal(pack))
    short=lambda s:struct.pack('<H',len(s))+s.encode()
    def voice(campaign_id='voiced',sample=0):
        raw=b'SFEVOICE1'+short(campaign_id)+u32(1)+u32(123)+u32(0)
        raw+=struct.pack('<H',1)+short('pilot')+short('Synthetic silent test fixture')
        raw+=struct.pack('<H',1)+short('radio-check')+short('RADIO CHECK')+short('pilot')+bytes([1])
        return seal(raw+u32(600000)+struct.pack('<h',sample)*600000)
    source=out/'selected.sfevoice';source.write_bytes(voice())
    conflict=out/'conflict.sfevoice';conflict.write_bytes(voice(sample=1))
    foreign=out/'foreign.sfevoice';foreign.write_bytes(voice('absent'))
    invalid=out/'invalid.sfevoice';invalid.write_bytes(b'SFEVOICE1invalid')
    oversized=out/'oversized.sfcp';oversized.write_bytes(b'SFECPK04'+bytes(1200000))
    target=library/'voiced.sfevoice';sentinel=data/'existing-save';sentinel.write_bytes(b'preserve existing progress')
    before=campaign.read_bytes();receipt=dict(passed=False,cases=[])
    env={k:v for k,v in os.environ.items() if not k.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_'))}
    env.update(STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_HIDDEN='1',STARFOX_TEST_FRAMES='100',
        STARFOX_TEST_UNPACED='1',STARFOX_TEST_DATA_DIRECTORY=str(data),SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    try:
        stamp=None
        for name,path in [('install',source),('identical',source),('conflict',conflict),('foreign',foreign),('invalid',invalid),('oversized-campaign',oversized)]:
            capture=out/(name+'.bmp')
            case=env|dict(STARFOX_TEST_CAMPAIGN_IMPORT=str(path),STARFOX_TEST_CAMPAIGN_ACTIONS='0:import,1:escape',STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(capture))
            with (out/(name+'.log')).open('w') as log:
                result=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],cwd=args.exe.parent,env=case,
                    stdout=log,stderr=subprocess.STDOUT,timeout=120,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if result.returncode or not capture.is_file():raise RuntimeError(name+': UI failed')
            if target.read_bytes()!=source.read_bytes():raise RuntimeError(name+': installed cache changed')
            if stamp is None:stamp=target.stat().st_mtime_ns
            elif stamp!=target.stat().st_mtime_ns:raise RuntimeError(name+': existing cache rewritten')
            if campaign.read_bytes()!=before or sentinel.read_bytes()!=b'preserve existing progress':raise RuntimeError('Campaign or save changed')
            if sorted(p.name for p in library.iterdir())!=['voiced.sfcp','voiced.sfevoice']:raise RuntimeError('Unexpected library file')
            receipt['cases'].append(name)
        receipt.update(passed=True,bytes=target.stat().st_size,sha256=hashlib.sha256(target.read_bytes()).hexdigest(),
            scope='Actual SDL reading and atomic speech import over 1 MiB; picker selection injected; no voice playback or Android provider acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
