"""Offline seeded boss choices budgeted per scheduled interception, not per asset."""
import argparse
import copy
import json
from collections import Counter
from pathlib import Path
from arena_boss import validate_program_layout
from boss_pools import sentry_pool
from interception_project import validate,pressure_report
from project import require,integer,ident
from variation import draw,source_digest


def generate(source,identity,seed,max_cost,patrol=False,shields=False):
    validate(source);ident(identity,'id');integer(seed,0,2**32-1,'seed')
    integer(max_cost,1,256000,'max_cost')
    require(type(patrol) is bool and type(shields) is bool,'options','expected boolean choices')
    require(identity!=source['id'],'id','use a distinct scenario ID to isolate saves')
    weights=Counter(t['mission'] for t in source['threats'])
    require(max_cost>=sum(weights.values()),'max_cost','cannot fill every scheduled threat')
    variants=sorted(sentry_pool([],max_cost,patrol,shields)['variants'],key=lambda v:v['id'])
    missions={m['id']:m for m in source['missions']}
    # Explicit choices must work with every targeted layout. Do not silently
    # discard incompatible alternatives and change the meaning of a seed.
    for mid in sorted(weights):
        for variant in variants:
            if variant['program'] is not None:validate_program_layout(variant['program'],missions[mid],mid+'.'+variant['id'])
    result=copy.deepcopy(source);result['id']=identity;result['revision']=1
    selected={m['id']:m for m in result['missions']}
    remaining=max_cost;reserve=sum(weights.values());choices=[]
    for mid in sorted(weights):
        count=weights[mid];reserve-=count
        eligible=[v for v in variants if v['cost']*count+reserve<=remaining]
        variant=eligible[draw(seed,['interception-boss-v1',mid],0,len(eligible)-1)]
        cost=variant['cost']*count;remaining-=cost
        if variant['program'] is None:selected[mid].pop('boss_program',None)
        else:selected[mid]['boss_program']=copy.deepcopy(variant['program'])
        choices.append(dict(mission=mid,variant=variant['id'],cost_per_threat=variant['cost'],scheduled_threats=count,cost=cost))
    validate(result)
    report=dict(generator='interception-boss-variation',version=1,seed=seed,
                source_sha256=source_digest(source),result_sha256=source_digest(result),
                options=dict(max_cost=max_cost,patrol=patrol,shields=shields),
                selections=choices,budget=dict(maximum=max_cost,used=max_cost-remaining),pressure=pressure_report(result),
                scope='Boss programs vary on referenced encounters; schedules, geometry, fleet classes, targeting rules and unused encounters are preserved. '
                      'Costs count each scheduled threat once, exclude lock-on effects/retries and are estimates, not measured difficulty.')
    return result,report


def save_variant(output,result,report):
    output=Path(output);receipt=output.with_name(output.stem+'.generation.json')
    for path in (output,receipt):require(not path.exists(),'output','choose fresh scenario and generation-report paths')
    payloads=[json.dumps(value,indent=2,ensure_ascii=False)+'\n' for value in (result,report)]
    for path,text in zip((output,receipt),payloads):
        with path.open('x',encoding='utf-8') as stream:stream.write(text)
    return receipt


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project',type=Path);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--id',required=True);parser.add_argument('--seed',type=int,required=True)
    parser.add_argument('--max-cost',type=int,required=True)
    parser.add_argument('--patrol',action='store_true');parser.add_argument('--shields',action='store_true')
    args=parser.parse_args()
    try:
        require(args.project.stat().st_size<=1024*1024,'source','exceeds 1 MiB')
        source=json.loads(args.project.read_text(encoding='utf-8'))
        result,report=generate(source,args.id,args.seed,args.max_cost,args.patrol,args.shields)
        receipt=save_variant(args.output,result,report)
        print(f'Generated {args.id}: boss budget {report["budget"]["used"]}/{args.max_cost}; report {receipt}')
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')


if __name__=='__main__':main()
