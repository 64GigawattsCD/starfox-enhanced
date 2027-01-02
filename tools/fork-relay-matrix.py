"""Check both relay branches for one seeded example of every boss combination."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent/'campaign'))
from variation import generate
from relay_example import LAYERS
from project import load
from compile import encode
from native import read_bundle


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('checker','assets','source','city-inputs','return-inputs','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--branch-tick',type=int,default=647)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    receipt=dict(passed=False,cases=[],scope='Native two-player simulation; both branches, one seed per boss combination. Not human handling or all seeds.')
    def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
    try:
        source=load(args.source);image,symbols,manifest=read_bundle(args.assets,'ex')
        streams={}
        for key,path in [('city-return',args.city_inputs),('return-flight',args.return_inputs)]:
            lines=path.read_text().splitlines()
            if not lines or lines[0]!=f'SFE_COOP_INPUT_V1 LEVEL1_1 {manifest}':raise ValueError('Input identity mismatch')
            rows=[list(map(int,line.split())) for line in lines[1:]]
            if any(len(row)!=3 or row[0]!=i for i,row in enumerate(rows)) or len(rows)<=args.branch_tick:raise ValueError('Invalid or incomplete native fixture')
            streams[key]=rows
        if args.branch_tick<=0:raise ValueError('Branch tick must be positive')
        options=dict(placement_radius=0,wait_percent=0,route_exits=False,boss_choices=True,campaign_layers=LAYERS+[['ridge'],['core']])
        representatives={}
        for seed in range(32):
            project,report=generate(source,'relay-matrix',seed,options)
            key=tuple((c['mission'],c['variant']) for c in report['boss_selections'])
            representatives.setdefault(key,(seed,project,report))
        if len(representatives)!=8:raise ValueError('Expected all eight relay boss combinations')
        receipt.update(checker_sha256=digest(args.checker),source_sha256=digest(args.source),
                       city_input_sha256=digest(args.city_inputs),return_input_sha256=digest(args.return_inputs))
        for key,(seed,project,report) in sorted(representatives.items()):
            folder=out/('seed-'+str(seed));folder.mkdir()
            (folder/'project.json').write_text(json.dumps(project,indent=2)+'\n')
            (folder/'report.json').write_text(json.dumps(report,indent=2)+'\n')
            pack=folder/'campaign.sfcp';pack.write_bytes(encode(project,image,manifest,symbols))
            opening=next(m for m in project['missions'] if m['id']=='stage')
            for exit_name,prefix in [('native-11','return-flight'),('native-12','city-return')]:
                target=opening['exits'][exit_name]
                if target not in streams:raise ValueError('Unexpected relay branch target')
                # Input before the fork selects its exit; subsequent controls
                # come from the already verified target environment.
                rows=streams[prefix][:args.branch_tick]+streams[target][args.branch_tick:]
                inputs=folder/(exit_name+'.inputs')
                inputs.write_text(f'SFE_COOP_INPUT_V1 LEVEL1_1 {manifest}\n'+''.join(f'{tick} {a} {b}\n' for tick,a,b in rows))
                recording=folder/(exit_name+'-verified.inputs');logpath=folder/(exit_name+'.log')
                with logpath.open('w') as log:
                    run=subprocess.run([str(args.checker.resolve()),str(args.assets.resolve()),str(pack),str(inputs),str(recording)],
                        stdout=log,stderr=subprocess.STDOUT,timeout=90,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
                log=logpath.read_text();clears=re.findall(r'arena-clear tick=(\d+) damage=(\d+),(\d+)',log)
                completed=re.search(r'mixed-route complete=1 ticks=(\d+) clears=5',log)
                visits=re.findall(r'mission-entry tick=\d+ mission=(\d+) arena=([01])',log)
                expected=next(i for i,m in enumerate(project['missions']) if m['id']==target)
                passed=run.returncode==0 and bool(completed) and len(clears)==3 and all(int(a)>0 and int(b)>0 for _,a,b in clears) and len(visits)==5 and int(visits[1][0])==expected
                case=dict(seed=seed,exit=exit_name,target=target,bosses=dict(key),cost=report['boss_route_costs']['maximum'],
                          passed=passed,ticks=int(completed[1]) if completed else None,arena_clears=clears,pack_sha256=digest(pack),input_sha256=digest(inputs))
                receipt['cases'].append(case);print(json.dumps(case),flush=True)
                (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
        receipt['passed']=len(receipt['cases'])==16 and all(case['passed'] for case in receipt['cases'])
    except (OSError,ValueError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
