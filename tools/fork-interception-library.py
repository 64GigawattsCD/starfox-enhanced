"""Hidden campaign-menu launches, automatic strategic checkpoints and Continue."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import struct
from campaign.interception_format import prefix_size


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','assets','scenario','reference','output'):parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args();output=args.output.resolve();output.mkdir(exist_ok=False)
    library=output/'packs';library.mkdir();(library/'patrol.sfei').write_bytes(args.scenario.read_bytes())
    env=os.environ.copy();env.update(STARFOX_TEST_FRAMES='1',STARFOX_TEST_HIDDEN='1',STARFOX_TEST_RENDERER='SOFTWARE',STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),STARFOX_TEST_DATA_DIRECTORY=str(output/'data'),STARFOX_TEST_INTERCEPTION_VERIFY='1',SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    def run(name,ticks,resume=False):
        env['STARFOX_TEST_INTERCEPTION_TICKS']=str(ticks)
        env['STARFOX_TEST_CAMPAIGN_ACTIONS']='0:down,1:down,2:enter,'+('3:down,4:enter' if resume else '3:enter')
        env['STARFOX_TEST_CAMPAIGN_CAPTURE_PATH']=str(output/(name+'-menu.bmp'))
        with (output/(name+'.log')).open('w') as log:
            p=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=240,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        text=(output/(name+'.log')).read_text(errors='replace')
        if p.returncode or 'interception_final' not in text or f'interception_library resume={int(resume)}' not in text:raise RuntimeError(name+' failed; see log')
        saves=list((output/'data').rglob('interception-checkpoint.sfe'))
        if len(saves)!=1:raise RuntimeError('Expected one isolated strategic slot')
        saved=saves[0].read_bytes();receipt['cases'].append(dict(case=name,sha256=hashlib.sha256(saved).hexdigest(),slot=str(saves[0].relative_to(output))))
        return saved
    try:
        expected=args.reference.read_bytes()
        if run('new-full',600)!=expected:raise RuntimeError('Library launch differs from direct scenario')
        partial=run('new-midfight',400)
        if partial==expected:raise RuntimeError('New game did not replace checkpoint with active encounter')
        if run('continue',600,True)!=expected:raise RuntimeError('Continue differs from uninterrupted game')
        if list((output/'data').rglob('campaign-checkpoint.sfe')):raise RuntimeError('Strategic mode wrote a native checkpoint')
        changed=bytearray(args.scenario.read_bytes());struct.pack_into('<H',changed,49+prefix_size(changed)-8,21)
        (library/'patrol.sfei').write_bytes(changed);env['STARFOX_TEST_INTERCEPTION_TICKS']='601'
        failed=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],cwd=args.exe.parent,env=env,capture_output=True,text=True,timeout=60,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        diagnostic=failed.stdout+failed.stderr;(output/'changed-continue.log').write_text(diagnostic)
        if failed.returncode!=1 or 'another scenario' not in diagnostic:raise RuntimeError('Changed scenario checkpoint was not rejected')
        if next((output/'data').rglob('interception-checkpoint.sfe')).read_bytes()!=expected:raise RuntimeError('Failed Continue modified saved progress')
        (library/'patrol.sfei').write_bytes(args.scenario.read_bytes());receipt['changed_continue_preserves_save']=True
        for mode,actions in [('original','0:enter,1:enter'),('ex','0:down,1:enter,2:enter')]:
            env.update(STARFOX_TEST_FRAMES='120',STARFOX_TEST_CAMPAIGN_ACTIONS=actions,STARFOX_TEST_MAP='LEVEL1_1',STARFOX_TEST_SKIP_PREROLL='1',STARFOX_TEST_PREROLL_TICKS='0',STARFOX_TEST_UNPACED='1',STARFOX_CAPTURE_PATH=str(output/(mode+'.bmp')),STARFOX_TEST_CAMPAIGN_CAPTURE_PATH=str(output/(mode+'-menu.bmp')))
            with (output/(mode+'.log')).open('w') as log:
                process=subprocess.run([str(args.exe.resolve()),'--campaign-library',str(library)],cwd=args.exe.parent,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=120,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            if process.returncode or not (output/(mode+'.bmp')).is_file():raise RuntimeError(mode+' menu launch failed')
            receipt['cases'].append(dict(case=mode+'-menu-startup',frames=120))
        receipt['passed']=True
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
