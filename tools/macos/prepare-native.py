"""Freeze checked C++ inputs and queue the local Ubuntu/MIPS core build."""
from datetime import datetime,timezone
import argparse,hashlib,io,json,os,shlex,subprocess,sys,tarfile,uuid
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SSH=['ssh','-F',str(ROOT/'build-vm/macos/ssh_config'),'magicbox-build-mac']
PRIVATE=ROOT/'private/macos-nostalji'
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def main(backend='qemu'):
    os.umask(0o077)
    if backend=='docker20':
        result=subprocess.run(['docker','exec','magicbox-vuduo-build20','cat','/home/builder/native-cpp-status.json'],capture_output=True,text=True)
        if result.returncode==0 and json.loads(result.stdout)['SubState']=='running':raise RuntimeError('Stop the existing local build before replacing its frozen inputs')
    report=json.loads((PRIVATE/'cpp-host-tests.json').read_text())
    if report.get('passed') is not True:raise RuntimeError('Native host checks have not passed')
    for row in report['files']:
        if digest(ROOT/row['path'])!=row['sha256']:raise RuntimeError('Source changed after the host checks: '+row['path'])
    if 'StartEnigma' in (ROOT/'enigma2/main/enigma.cpp').read_text():raise RuntimeError('Python startup remains in the application entry')
    if any('Py_Initialize(' in p.read_text(errors='replace') for p in (ROOT/'enigma2').rglob('*.cpp')):raise RuntimeError('An interpreter initialization call remains in the core')
    manifest=json.loads((ROOT/'source-manifest.json').read_text())
    for row in manifest['files']:
        if digest(ROOT/row['path'])!=row['sha256']:raise RuntimeError('Layer manifest differs: '+row['path'])
    patch=ROOT/'meta-magicbox/recipes-openpli/enigma2/files/magicbox-native.patch'
    if digest(patch)!=manifest['patch_sha256']:raise RuntimeError('Native patch differs')
    if '.magicbox31' not in (ROOT/'meta-magicbox/recipes-openpli/enigma2/enigma2.bbappend').read_text():raise RuntimeError('Expected native C++ package revision 31')
    profile=dict(machine='vuduo',chipset='7335',runtime='cpp',python_bridge=False,python_startup_enabled=False,swig_module_built=False,receiver_playback_verified=False,full_image_built=False,build_task='package')
    archive=PRIVATE/'native-cpp-inputs.tar.gz'
    with tarfile.open(archive,'w:gz') as output:
        for relative in ['meta-magicbox','source-manifest.json','scripts/vm-setup-build.sh']:
            output.add(ROOT/relative,arcname=relative,filter=lambda item:None if Path(item.name).name=='.DS_Store' or '__pycache__' in Path(item.name).parts or Path(item.name).suffix in ('.pyc','.pyo') else item)
        data=(json.dumps(profile,indent=2)+'\n').encode();item=tarfile.TarInfo('native-profile.json');item.size=len(data);item.mode=0o644;output.addfile(item,io.BytesIO(data))
    checksum=digest(archive);remote='/home/builder/native-cpp-'+checksum[:16]+'.tar.gz'
    if backend=='docker20':
        record=dict(prepared_at=datetime.now(timezone.utc).isoformat(),phase='frozen',build_backend='docker20',build_log='/home/builder/native-cpp.log',archive=str(archive),archive_sha256=checksum,patch_sha256=manifest['patch_sha256'],host_checks_at=report['verified_at'],remaining_image_work_percent_estimate=60,**profile)
        previous=PRIVATE/'native-cpp-inputs.json'
        if previous.exists():
            old=json.loads(previous.read_text())
            for key in ('host_build_overrides','build_resources'):
                if key in old:record[key]=old[key]
        (PRIVATE/'native-cpp-inputs.json').write_text(json.dumps(record,indent=2)+'\n')
        subprocess.run([sys.executable,str(ROOT/'tools/macos/start-build20.py')],check=True)
        return
    subprocess.run(['scp','-F',str(ROOT/'build-vm/macos/ssh_config'),str(archive),'magicbox-build-mac:'+remote],check=True)
    program=r'''
import hashlib,json,pathlib,subprocess,sys
request=json.load(sys.stdin)
archive=pathlib.Path(request['archive'])
assert hashlib.sha256(archive.read_bytes()).hexdigest()==request['sha256']
state=subprocess.check_output(['systemctl','show','magicbox-native-cpp','-p','ActiveState'],text=True).strip()
assert state not in ('ActiveState=active','ActiveState=activating'),'A native C++ build already exists'
path=pathlib.Path('/home/builder/run-native-cpp.sh')
path.write_text(request['script']);path.chmod(0o700)
subprocess.run(['sudo','systemd-run','--unit=magicbox-native-cpp','--property=User=builder','--property=MemoryMax=7G','--property=Nice=5','--property=RemainAfterExit=yes','/bin/bash',str(path)],check=True)
print('LOCAL_CPP_BUILD_QUEUED')
'''
    script='''#!/bin/bash
set -euo pipefail
exec > "$HOME/native-cpp.log" 2>&1
export LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8
printf 'Waiting for the existing dependency preparation to finish.\\n'
while test "$(systemctl show magicbox-native-deps -p SubState --value)" = running;do sleep 10;done
test "$(systemctl show magicbox-native-deps -p Result --value)" = success
test "$(systemctl show magicbox-native-deps -p ExecMainStatus --value)" = 0
printf 'Dependencies completed; applying frozen native C++ inputs.\\n'
python3 - <<'GUEST'
import hashlib,json,pathlib,shutil,tarfile
archive=pathlib.Path(ARCHIVE)
assert hashlib.sha256(archive.read_bytes()).hexdigest()==CHECKSUM
base=pathlib.Path.home();incoming=base/('magicbox-cpp-frozen-'+CHECKSUM[:16])
assert not incoming.exists();incoming.mkdir()
with tarfile.open(archive) as source:source.extractall(incoming)
manifest=json.loads((incoming/'source-manifest.json').read_text())
for row in manifest['files']:
 p=incoming/row['path'];assert hashlib.sha256(p.read_bytes()).hexdigest()==row['sha256'],row['path']
import subprocess
for directory,revision in {'.':manifest['oe_core'],**manifest['layers']}.items():
 assert subprocess.check_output(['git','-C',str(base/'openpli-oe-core'/directory),'rev-parse','HEAD'],text=True).strip()==revision,directory
layer=base/'openpli-oe-core/meta-magicbox';layer.rename(base/('meta-magicbox-before-cpp-'+CHECKSUM[:16]))
shutil.copytree(incoming/'meta-magicbox',layer)
source=base/'magicbox-source';source.rename(base/('magicbox-source-before-cpp-'+CHECKSUM[:16]));shutil.copytree(incoming,source)
GUEST
source "$HOME/openpli-oe-core/build/env.source"
cd "$HOME/openpli-oe-core/build"
export MACHINE=vuduo
bitbake -c package enigma2 magicbox-present magicbox-fba-sega
printf 'NATIVE_CPP_CORE_PACKAGE_COMPLETED\\n'
'''.replace('ARCHIVE',repr(remote)).replace('CHECKSUM',repr(checksum))
    result=subprocess.run(SSH+['python3 -c '+shlex.quote(program)],input=json.dumps(dict(archive=remote,sha256=checksum,script=script)),capture_output=True,text=True,check=True)
    print(result.stdout.strip())
    record=dict(prepared_at=datetime.now(timezone.utc).isoformat(),phase='queued-after-dependencies',unit='magicbox-native-cpp.service',build_log='/home/builder/native-cpp.log',archive=str(archive),archive_sha256=checksum,patch_sha256=manifest['patch_sha256'],host_checks_at=report['verified_at'],remaining_image_work_percent_estimate=60,**profile)
    (PRIVATE/'native-cpp-inputs.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps({key:record[key] for key in ('phase','runtime','python_bridge','patch_sha256','receiver_playback_verified')}))
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--backend',choices=('qemu','docker20'),default='qemu');main(parser.parse_args().backend)
