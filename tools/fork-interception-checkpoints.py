"""Silent campaign-menu Continue checks for strategic lifecycle checkpoints."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent/'campaign'))
from interception_project import example,encode
from native import read_bundle


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','probe','assets','output'):parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args();output=args.output.resolve();output.mkdir(exist_ok=False)
    source=example();source.update(id='checkpoint-lifecycle',title='Checkpoint lifecycle',lock_on=True)
    source['threats']=source['threats'][:1];source['threats'][0]['damage']=100
    source['crew']=dict(pilots=['FOX','FALCO'],reserves=[dict(name='PEPPY',ship='sentinel'),dict(name='SLIPPY',ship='interceptor')])
    (output/'scenario.json').write_text(json.dumps(source,indent=2)+'\n')
    image,symbols,manifest=read_bundle(args.assets,'ex');library=output/'packs';library.mkdir()
    scenario=library/'lifecycle.sfei';scenario.write_bytes(encode(source,image,manifest,symbols))
    env=os.environ.copy();env.update(STARFOX_TEST_FRAMES='1',STARFOX_TEST_HIDDEN='1',STARFOX_TEST_RENDERER='SOFTWARE',STARFOX_ASSET_BUNDLE=str(args.assets.resolve()),SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    env.pop('STARFOX_TEST_INTERCEPTION_VERIFY',None)
    for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    receipt=dict(passed=False,cases=[])
    def run(command,log):
        with log.open('w') as stream:
            result=subprocess.run(command,cwd=args.exe.parent,env=env,stdout=stream,stderr=subprocess.STDOUT,timeout=120,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        if result.returncode:raise RuntimeError('Run failed; see '+str(log))
        return log.read_text(errors='replace')
    try:
        fixtures=output/'fixtures'
        run([str(args.probe.resolve()),str(args.assets.resolve()),str(scenario),str(fixtures)],output/'probe.log')
        for case in json.loads((fixtures/'fixtures.json').read_text()):
            name=case['name'];data=output/name/'data';slot=data/'campaigns'/'interception-checkpoint-lifecycle'/'revision-1'/'interception-checkpoint.sfe'
            slot.parent.mkdir(parents=True);slot.write_bytes((fixtures/(name+'.sfe')).read_bytes())
            env.update(STARFOX_TEST_DATA_DIRECTORY=str(data),STARFOX_TEST_INTERCEPTION_TICKS=str(case['limit']),STARFOX_TEST_CAMPAIGN_ACTIONS='0:down,1:down,2:enter,3:down,4:enter')
            diagnostic=run([str(args.exe.resolve()),'--campaign-library',str(library)],output/name/'continue.log')
            final=re.search(r'interception_final ticks=(\d+) won=(\d) lost=(\d)',diagnostic)
            if 'interception_library resume=1' not in diagnostic or f"interception_loaded tick={case['start_tick']}\n" not in diagnostic or not final:
                raise RuntimeError(name+': did not Continue expected checkpoint')
            if [int(v) for v in final.groups()]!=[case['end_tick'],case['won'],case['lost']]:raise RuntimeError(name+': wrong final outcome/clock')
            actual=slot.read_bytes()
            if actual!=(fixtures/(name+'-expected.sfe')).read_bytes():raise RuntimeError(name+': menu continuation differs from core simulation')
            receipt['cases'].append(dict(**case,sha256=hashlib.sha256(actual).hexdigest()))
        receipt.update(passed=True,scope='Real asset-backed simulation creates travel, natural no-fire team defeat/retreat, co-op victory and unopposed home-loss saves. Hidden silent menu Continue matches 20 further core ticks, including frozen terminal outcomes. No physical-input or mobile acceptance.')
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt));return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
