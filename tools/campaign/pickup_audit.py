"""Inspect native pickup bindings in an existing companion; copy no assets."""
import argparse
import json
import zlib
from pathlib import Path
from native import read_bundle,offset
from project import require

# Names reviewed in the pinned EX source. Table membership is checked against
# the actual companion, not inferred from an exported symbol's existence.
CANDIDATES=(('bomb','ITEM_5','ITEM5_ISTRAT'),
            ('wireframe','ITEM_6','ITEM6_ISTRAT'),
            ('laser-or-wing-repair','ITEM_7','ITEM7_ISTRAT'),
            ('repair','ITEM_4','ITEM4_ISTRAT'),
            ('small-health','ITEM_3','ITEM3_ISTRAT'),
            ('extra-life','MYSHIP_4','ITEM0_ISTRAT'))

def inspect(bundle):
    image,symbols,manifest=read_bundle(bundle,'ex')
    def table(name,count,stride,width):
        entries=set(symbols.get(name,[]))
        require(len(entries)==1,name,'missing or ambiguous native table')
        start=offset(entries.pop(),len(image))
        require(start+count*stride<=len(image),name,'truncated native table')
        return [int.from_bytes(image[start+i*stride:start+i*stride+width],'little') for i in range(count)]
    shapes=table('SHAPES',256,2,2);strategies=table('ISTRATS',256,4,3)
    def binding(name,entries):
        values=set(symbols.get(name,[]))
        matches=values.intersection(entries)
        return dict(symbol=name,exported=bool(values),unique_table_binding=len(matches)==1,
                    table_slots=[i for i,value in enumerate(entries) if value in matches])
    candidates=[]
    for kind,shape,strategy in CANDIDATES:
        model=binding(shape,shapes);behavior=binding(strategy,strategies)
        candidates.append(dict(kind=kind,shape=model,strategy=behavior,
            native_spawn_binding=model['unique_table_binding'] and behavior['unique_table_binding'],
            collection_tested=False))
    return dict(experience='ex',manifest=manifest,crc32=zlib.crc32(image),candidates=candidates,
                scope='Table bindings only. Collection, reward ownership and co-op behavior need gameplay tests.')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path)
    args=parser.parse_args()
    try:print(json.dumps(inspect(args.bundle),indent=2))
    except (OSError,ValueError) as error:parser.exit(1,str(error)+'\n')

if __name__=='__main__':main()
