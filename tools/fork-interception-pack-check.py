"""Reject malformed authored scenarios before opening a game window."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import zlib
from campaign.interception_format import prefix_size


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','assets','scenario','output'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();args.output.mkdir(exist_ok=False)
    source=args.scenario.read_bytes();shift=prefix_size(source)-8;inner=35+shift+source[30+shift]*20
    cases={}
    for end in (0,7,8,24,30,31,50,inner-4,inner-1,len(source)-1):cases['truncated-'+str(end)]=source[:end]
    def change(name,offset,fmt,value):
        data=bytearray(source);struct.pack_into(fmt,data,offset,value)
        if offset>=inner:struct.pack_into('<I',data,len(data)-4,zlib.crc32(data[inner:-4]))
        cases[name]=data
    change('bad-version',7,'B',ord('9'))
    change('no-threats',30+shift,'B',0);change('too-many-threats',30+shift,'B',65)
    change('unknown-encounter',33+shift,'H',65535)
    change('duplicate-threat',51+shift,'H',1)
    change('invalid-speed',47+shift,'H',0)
    change('invalid-home',8+shift,'i',4097)
    change('wrong-manifest',inner+8,'I',0)
    change('wrong-base',inner+12,'I',0)
    change('single-player',inner+28,'I',1)
    if shift:
        change('unknown-ship',8,'B',255)
        if source[7]==ord('4'):
            change('invalid-crew-lock-flag',10,'B',2)
            change('empty-crew-name',11,'B',0)
            change('oversized-crew-name',11,'B',13)
            change('invalid-crew-name',12,'B',ord('!'))
            change('invalid-reserve-class',prefix_size(source)-1,'B',255)
        if source[7]==ord('2'):
            data=bytearray(source);data[8:10]=bytes([0,0]);cases['redundant-class-version']=data
    cases['trailing-byte']=source+b'\0'
    receipt=dict(passed=False,cases=[])
    try:
        for name,data in cases.items():
            path=args.output/(name+'.sfei');path.write_bytes(data)
            process=subprocess.run([str(args.exe),'--interception',str(args.assets),'--scenario',str(path),'--hidden','--ticks','1'],
                cwd=args.exe.parent,capture_output=True,text=True,timeout=20,
                creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            diagnostic=process.stdout+process.stderr
            if process.returncode!=1 or 'Interception prototype:' not in diagnostic or 'interception_final' in diagnostic:
                raise RuntimeError(name+': invalid scenario was not rejected')
            receipt['cases'].append(dict(case=name,error=diagnostic.strip()))
        receipt['passed']=True
    except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:receipt['error']=str(error)
    (args.output/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(json.dumps(receipt));return 0 if receipt['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
