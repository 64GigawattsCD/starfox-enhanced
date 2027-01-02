"""Validate and update an existing Android installation without launching it."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
from check_android_package import check, source_backdrops

PACKAGE='com.starfox.enhanced'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('adb','aapt','zipalign','serial','product'):
        parser.add_argument('--'+name,required=True)
    for name in ('apk','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--version',type=int,required=True)
    parser.add_argument('--abi',choices=('arm64-v8a','armeabi-v7a'),required=True)
    parser.add_argument('--native-marker',action='append',default=[])
    args=parser.parse_args();out=args.output.resolve();out.mkdir(exist_ok=False)
    receipt=dict(passed=False,installed=False,serial=args.serial,version=args.version,abi=args.abi,
                 runtime='Not launched; runtime acceptance is separate')
    def run(command):
        return subprocess.run(command,capture_output=True,check=True,timeout=180).stdout
    def adb(*command):return run([args.adb,'-s',args.serial,*command])
    def settings():return adb('exec-out','run-as',PACKAGE,'cat','files/pregame.cfg')
    def version(text):
        found=re.search(r'\bversionCode=(\d+)\b',text)
        if not found:raise RuntimeError('Existing package version is unavailable')
        return int(found[1])
    try:
        repo=Path(__file__).resolve().parent.parent
        receipt['backdrops']=check(args.apk,source_backdrops(repo),args.native_marker,args.abi)
        receipt['native_markers']=len(args.native_marker)
        run([args.zipalign,'-c','-P','16','4',str(args.apk)])
        badging=run([args.aapt,'dump','badging',str(args.apk)]).decode(errors='replace')
        if not re.search(r"package: name='"+re.escape(PACKAGE)+r"' versionCode='"+str(args.version)+r"'",badging):
            raise RuntimeError('APK package/version differs from requested update')
        if adb('shell','getprop','ro.product.name').decode().strip()!=args.product:raise RuntimeError('Device product mismatch')
        if args.abi not in adb('shell','getprop','ro.product.cpu.abilist').decode().strip().split(','):raise RuntimeError('Device ABI mismatch')
        disk=adb('shell','df','-k','/data').decode().splitlines()[-1].split()
        if len(disk)<4 or not disk[3].isdigit():raise RuntimeError('Device free-space check could not be parsed')
        receipt['device_free_bytes']=int(disk[3])*1024
        if receipt['device_free_bytes']<max(256*1024*1024,args.apk.stat().st_size*4):raise RuntimeError('Insufficient device update space')
        before_version=version(adb('shell','dumpsys','package',PACKAGE).decode(errors='replace'))
        if before_version>=args.version:raise RuntimeError('Device already has this or a newer version; refusing a redundant update/downgrade')
        activity=adb('shell','dumpsys','activity','activities').decode(errors='replace')
        foreground=[line for line in activity.splitlines() if 'mResumedActivity:' in line or 'topResumedActivity=' in line]
        if any(PACKAGE in line for line in foreground):raise RuntimeError('Game is foregrounded; update deferred')
        original=settings()
        if not original:raise RuntimeError('Existing settings are empty; inspect before updating')
        (out/'pregame-before.cfg').write_bytes(original)
        receipt.update(previous_version=before_version,settings_sha256=hashlib.sha256(original).hexdigest(),
                       apk_sha256=hashlib.sha256(args.apk.read_bytes()).hexdigest(),elf_alignment=True,zip_alignment=True)
        result=adb('install','-r',str(args.apk));(out/'install.log').write_bytes(result)
        receipt['installed']=True
        if version(adb('shell','dumpsys','package',PACKAGE).decode(errors='replace'))!=args.version:raise RuntimeError('Installed version mismatch')
        if settings()!=original:raise RuntimeError('Settings checksum changed after installation')
        receipt.update(passed=True,settings_preserved=True)
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as error:
        receipt['error']=str(error)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n');print(json.dumps(receipt))
    return 0 if receipt['passed'] else 1


if __name__=='__main__':raise SystemExit(main())
