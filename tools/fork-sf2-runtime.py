"""Hidden, silent SF2 library launch/return and isolated battery checks."""
import argparse,hashlib,json,os,re,subprocess,time
from pathlib import Path

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','rom','output','script'):parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--frames',type=int,default=3600,help='Scripted session length, 600..12000')
    args=parser.parse_args()
    if not 600<=args.frames<=12000:parser.error('--frames must be 600..12000')
    exe,rom,output,script=(getattr(args,k).resolve() for k in ('exe','rom','output','script'))
    if not all(p.is_file() for p in (exe,rom,script)):parser.error('Existing executable, ROM and script required')
    if output.exists():parser.error('Use a fresh output directory; existing results are preserved')
    output.mkdir(parents=True);data=output/'data';packs=output/'packs';packs.mkdir()
    sf2=data/'campaigns'/'builtin-sf2';sf2.mkdir(parents=True)
    (sf2/'rom-path.txt').write_text(str(rom)+'\n',encoding='utf-8')
    siblings=[]
    for mode in ('builtin-original','builtin-ex'):
        p=data/'campaigns'/mode/'pregame.cfg';p.parent.mkdir();p.write_text('SF2 isolation sentinel '+mode,encoding='utf-8');siblings.append(p)
    protected={str(p):digest(p) for p in [rom,*siblings,sf2/'rom-path.txt']}
    runs=[]
    for label,frames,unpaced in [('scripted',args.frames,True),('reopen',120,False)]:
        folder=output/label;folder.mkdir();env=os.environ.copy()
        for key in list(env):
            if key.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_')) or key=='STARFOX_SF2_ROM':env.pop(key)
        env.update(STARFOX_TEST_FRAMES='600',STARFOX_TEST_HIDDEN='1',STARFOX_TEST_DATA_DIRECTORY=str(data),
            STARFOX_TEST_CAMPAIGN_ACTIONS='0:down,1:down,2:enter,5:enter',STARFOX_TEST_CAMPAIGN_REOPEN_ACTIONS='0:escape',
            STARFOX_TEST_CAMPAIGN_CAPTURE_FRAME='3',STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(folder/'library.bmp'),
            STARFOX_TEST_SF2_FRAMES=str(frames),STARFOX_TEST_SF2_CAPTURE=str(folder/'game.bmp'),
            SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
        if unpaced:env.update(STARFOX_TEST_UNPACED='1',STARFOX_TEST_SF2_INPUT=str(script))
        for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
        battery=sf2/'battery.srm';before=digest(battery) if battery.exists() else None
        started=time.monotonic()
        with (folder/'stdout.log').open('w',encoding='utf-8') as stdout,(folder/'stderr.log').open('w',encoding='utf-8') as stderr:
            run=subprocess.run([str(exe),'--campaign-library',str(packs)],cwd=exe.parent,env=env,stdout=stdout,stderr=stderr,
                timeout=max(180,frames/20+30),creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        log=(folder/'stderr.log').read_text(encoding='utf-8',errors='replace')
        match=re.search(r'sf2-host frames=(\d+) clock=(\d+) video=([0-9a-f]+) battery=([0-9a-f]+) audio_frames=(\d+) return_library=1',log)
        passed=run.returncode==0 and bool(match) and int(match[1])==frames and 'campaign-library returned=builtin-sf2' in log
        passed=passed and battery.is_file() and battery.stat().st_size==65536 and all(digest(Path(p))==sha for p,sha in protected.items())
        passed=passed and all((folder/name).is_file() for name in ('game.bmp','library.bmp'))
        result=dict(mode=label,passed=passed,frames=frames,seconds=round(time.monotonic()-started,3),exit_code=run.returncode,
            host=match.group(0) if match else None,battery_before=before,battery_after=digest(battery) if battery.exists() else None)
        runs.append(result);print(json.dumps(result),flush=True)
        if not passed:break
    receipt=dict(passed=len(runs)==2 and all(r['passed'] for r in runs),runs=runs,protected_files_unchanged=all(digest(Path(p))==sha for p,sha in protected.items()))
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    return 0 if receipt['passed'] else 1
if __name__=='__main__':raise SystemExit(main())
