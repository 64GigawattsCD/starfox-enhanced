"""Provision a verified native campaign into an empty Android library without launch."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import uuid
sys.path.insert(0,str(Path(__file__).resolve().parent/'campaign'))
from project import load
from native import read_bundle
from compile import encode

PACKAGE='com.starfox.enhanced'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('adb','serial','product'):
        parser.add_argument('--'+name,required=True)
    for name in ('project','assets','pack','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    receipt=dict(passed=False,installed=False,runtime='Not launched',serial=args.serial)
    token=uuid.uuid4().hex;stage='/data/local/tmp/starfox-campaign-'+token+'.sfcp'
    temporary='files/campaigns/packs/.codex-'+token+'.tmp';staged=False;copied=False
    def call(*command,check=True):
        return subprocess.run([args.adb,'-s',args.serial,*command],capture_output=True,check=check,timeout=90)
    def private(*command,check=True):return call('shell','run-as',PACKAGE,*command,check=check)
    def settings():return call('exec-out','run-as',PACKAGE,'cat','files/pregame.cfg').stdout
    try:
        project=load(args.project);image,symbols,manifest=read_bundle(args.assets,project['base']['experience'])
        payload=args.pack.read_bytes()
        if payload!=encode(project,image,manifest,symbols):raise RuntimeError('Pack differs from the validated project')
        if call('shell','getprop','ro.product.name').stdout.decode().strip()!=args.product:raise RuntimeError('Device product mismatch')
        package=call('shell','dumpsys','package',PACKAGE).stdout.decode(errors='replace')
        version=re.search(r'\bversionCode=(\d+)\b',package)
        if not version or int(version[1])<25:raise RuntimeError('Version 25 or later is required')
        running=call('shell','pidof',PACKAGE,check=False)
        if running.returncode!=1 or running.stdout.strip():raise RuntimeError('Game is running or process check failed; defer campaign install')
        exists=private('test','-e','files/campaigns/packs',check=False)
        if exists.returncode==0:
            if private('ls','-A','files/campaigns/packs').stdout.strip():raise RuntimeError('Campaign library is not empty; existing content preserved')
        elif exists.returncode!=1:raise RuntimeError('Could not inspect campaign library')
        before=settings()
        if not before:raise RuntimeError('Existing settings unavailable')
        (out/'pregame-before.cfg').write_bytes(before)
        destination=f"files/campaigns/packs/pack-{project['id']}-revision-{project['revision']}.sfcp"
        receipt.update(campaign=project['id'],revision=project['revision'],version=int(version[1]),
            destination=destination,pack_sha256=hashlib.sha256(payload).hexdigest(),settings_sha256=hashlib.sha256(before).hexdigest())
        staged=True;call('push',str(args.pack.resolve()),stage)
        private('mkdir','-p','files/campaigns/packs')
        copied=True;private('cp',stage,temporary)
        actual=call('exec-out','run-as',PACKAGE,'cat',temporary).stdout
        if actual!=payload:raise RuntimeError('Staged campaign bytes differ')
        # Toybox supports same-directory rename without overwriting a file or
        # treating an occupied directory as a destination container.
        private('mv','-nT',temporary,destination)
        if private('test','-e',temporary,check=False).returncode!=1:raise RuntimeError('Campaign destination became occupied; existing content preserved')
        copied=False;receipt['installed']=True
        if call('exec-out','run-as',PACKAGE,'cat',destination).stdout!=payload:raise RuntimeError('Installed campaign bytes differ')
        if settings()!=before:raise RuntimeError('Settings changed during provisioning')
        receipt.update(passed=True,settings_preserved=True)
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as error:receipt['error']=str(error)
    finally:
        cleanup=[]
        for path,is_private,needed in ((temporary,True,copied),(stage,False,staged)):
            if not needed:continue
            try:
                result=private('rm','-f',path,check=False) if is_private else call('shell','rm','-f',path,check=False)
                if result.returncode:cleanup.append(path)
            except (OSError,subprocess.SubprocessError):cleanup.append(path)
        if cleanup:receipt.update(passed=False,cleanup_pending=cleanup)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
