"""Bounded native radio text replacement; original speaker and sound stay intact."""
from project import obj, ident, integer, require
from native import offset

def validate(line):
    obj(line,'id table index text','dialogue')
    ident(line['id'],'dialogue.id')
    require(line['table'] in ('MESSAGES','MESSAGES2'),line['id'],'unsupported radio table')
    integer(line['index'],1,255,line['id']+'.index')
    require(type(line['text']) is str and 1<=len(line['text'])<=255
            and all(32<=ord(c)<=126 for c in line['text']),line['id'],
            'native radio text requires 1 to 255 printable ASCII characters')
    return line

def binding(line,image,symbols):
    validate(line)
    values=set(symbols.get(line['table'],[]))
    require(len(values)==1,line['id'],'missing or ambiguous radio table')
    table=values.pop();at=offset(table,len(image));entry=at+(line['index']-1)*2
    # Stop at the next exported ROM symbol, and never leave this bank. Native
    # table IDs are byte-sized; each selected entry must point to a valid body.
    following=[offset(v,len(image)) for vs in symbols.values() for v in vs
               if table<v<((table|0xffff)+1) and (v&0xffff)>=0x8000]
    limit=min(following+[min((at//0x8000+1)*0x8000,len(image))])
    require(entry+2<=limit,line['id'],'radio index leaves the bounded table')
    pointer=int.from_bytes(image[entry:entry+2],'little')
    require(pointer>=0x8000,line['id'],'radio entry has no ROM body')
    body=offset((table&0xff0000)|pointer,len(image))
    # Both supported native tables store bodies before their pointer table.
    require(body+4<=at,line['id'],'radio body must precede its pointer table')
    end=image.find(b'\0',body+3,min(body+259,at))
    require(end>=body+4,line['id'],'missing or empty bounded radio text')
    require(all(32<=c<=126 for c in image[body+3:end]),line['id'],'unsupported native radio control bytes')
    require(len(line['text'])<=end-body-3,line['id'],
            f'text needs {len(line["text"])} characters; native slot allows {end-body-3}')
    return body+2,end

def patches(line,image,symbols):
    colour,end=binding(line,image,symbols)
    start=colour+1
    replacement=line['text'].encode('ascii')+bytes(end-start+1-len(line['text']))
    source=image[start:end+1]
    result=[] if source==replacement else [{'offset':start,'expected':source.hex(),'replacement':replacement.hex()}]
    return result,(colour,end+1),{'id':line['id'],'offset':colour}


def inspect_slot(image,symbols,table,index):
    line={'id':f'radio-{table.lower()}-{index:03d}','table':table,'index':index,'text':'X'}
    colour,end=binding(line,image,symbols)
    line['text']=bytes(image[colour+1:end]).decode('ascii')
    return line,{'offset':colour,'capacity':end-colour-1,
                 'speaker':image[colour-2],'sound':image[colour-1],'colour':image[colour]}

def main():
    import argparse
    import json
    from pathlib import Path
    from native import read_bundle
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle',type=Path)
    parser.add_argument('table',choices=('MESSAGES','MESSAGES2'))
    parser.add_argument('index',type=int)
    parser.add_argument('--output',type=Path,help='Write an editable dialogue entry for the editor')
    args=parser.parse_args()
    try:
        image,symbols,_=read_bundle(args.bundle,'ex')
        line,slot=inspect_slot(image,symbols,args.table,args.index)
        if args.output:
            args.output.write_text(json.dumps(line,indent=2)+'\n',encoding='utf-8')
        print(json.dumps({'dialogue':line,'slot':slot},indent=2))
    except (OSError,ValueError) as error:
        parser.exit(1,str(error)+'\n')

if __name__=='__main__':main()
