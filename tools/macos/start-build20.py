"""Build frozen native inputs in the validated local Ubuntu 20 amd64 container.

The container lives inside the Mac's Linux VM. Firmware sources and work files
stay on its Linux volume; this does not build BitBake on macOS.
"""
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
PRIVATE = ROOT / 'private/macos-nostalji'
CONTAINER = 'magicbox-vuduo-build20'


def main():
    inputs = json.loads((PRIVATE / 'native-cpp-inputs.json').read_text())
    checks = json.loads((PRIVATE / 'cpp-host-tests.json').read_text())
    assert checks['passed'] and inputs['runtime'] == 'cpp'
    for row in checks['files']:
        assert hashlib.sha256((ROOT / row['path']).read_bytes()).hexdigest() == row['sha256'], row['path']
    manifest = json.loads((ROOT / 'source-manifest.json').read_text())
    for row in manifest['files']:
        assert hashlib.sha256((ROOT / row['path']).read_bytes()).hexdigest() == row['sha256'], row['path']
    assert manifest['patch_sha256'] == inputs['patch_sha256']
    archive = Path(inputs['archive'])
    assert hashlib.sha256(archive.read_bytes()).hexdigest() == inputs['archive_sha256']
    remote = '/home/builder/native-cpp-' + inputs['archive_sha256'][:16] + '.tar.gz'
    subprocess.run(['docker', 'cp', str(archive), CONTAINER + ':' + remote], check=True)
    subprocess.run(['docker', 'exec', CONTAINER, 'chown', 'builder:builder', remote], check=True)
    program = r'''
import hashlib,json,os,pathlib,shutil,subprocess,sys,tarfile
request=json.load(sys.stdin)
assert os.uname().machine=='x86_64'
release=pathlib.Path('/etc/os-release').read_text()
assert 'ID=ubuntu\n' in release and 'VERSION_ID="20.04"' in release
base=pathlib.Path.home();oe=base/'openpli-oe-core'
status=base/'native-cpp-status.json'
if status.exists():
 previous=json.loads(status.read_text())
 assert previous['SubState']!='running','A native build already exists'
 suffix=previous['archive_sha256'][:16]
 shutil.copy2(status,base/('native-cpp-status-'+suffix+'.json'))
 if (base/'native-cpp.log').exists():shutil.copy2(base/'native-cpp.log',base/('native-cpp-'+suffix+'.log'))
archive=pathlib.Path(request['archive'])
assert hashlib.sha256(archive.read_bytes()).hexdigest()==request['sha256']
incoming=base/('magicbox-cpp-frozen-'+request['sha256'][:16])
assert not incoming.exists();incoming.mkdir()
with tarfile.open(archive) as source:source.extractall(incoming)
manifest=json.loads((incoming/'source-manifest.json').read_text())
for row in manifest['files']:
 assert hashlib.sha256((incoming/row['path']).read_bytes()).hexdigest()==row['sha256'],row['path']
for directory,revision in {'.':manifest['oe_core'],**manifest['layers']}.items():
 assert subprocess.check_output(['git','-C',str(oe/directory),'rev-parse','HEAD'],text=True).strip()==revision,directory
if (oe/'meta-magicbox').exists():(oe/'meta-magicbox').rename(base/('meta-magicbox-before-'+request['sha256'][:16]))
if (base/'magicbox-source').exists():(base/'magicbox-source').rename(base/('magicbox-source-before-'+request['sha256'][:16]))
shutil.copytree(incoming/'meta-magicbox',oe/'meta-magicbox')
shutil.copytree(incoming,base/'magicbox-source')
# These optional channel-list recipes use AUTOREV on an unrelated server.
# They are outside the native package targets; do not apply this mask to R10.
(base/'magicbox-native-parse.conf').write_text('BBMASK += "enigma2-channelsettings/enigma2-plugin-settings-hans-.*\\\\.bb$"\n')
for repository in (oe,oe/'openembedded-core'):
 subprocess.run(['git','config','--global','--add','safe.directory',str(repository)],check=True)
subprocess.run(['git','config','--global','--replace-all','url.https://github.com/openembedded/.insteadOf','https://git.openembedded.org/'],check=True)
subprocess.run(['git','config','--global','--add','url.https://github.com/openembedded/.insteadOf','git://git.openembedded.org/'],check=True)
subprocess.run(['git','config','--global','--replace-all','url.https://git.yoctoproject.org/.insteadOf','git://git.yoctoproject.org/'],check=True)
runner=base/'run-native-cpp.py'
runner.write_text(request['runner']);runner.chmod(0o700)
print('PINNED_NATIVE_CPP_INPUTS_VALIDATED')
'''
    runner = '''import datetime,json,os,pathlib,subprocess
base=pathlib.Path.home();status=base/'native-cpp-status.json'
record=dict(ActiveState='active',SubState='running',Result='pending',ExecMainStatus='',archive_sha256=CHECKSUM,pid=os.getpid(),started_at=datetime.datetime.now(datetime.timezone.utc).isoformat())
def save():
 temporary=status.with_suffix('.tmp');temporary.write_text(json.dumps(record,indent=2)+'\\n');temporary.replace(status)
save()
environment=dict(os.environ,LANG='en_US.UTF-8',LC_ALL='en_US.UTF-8',MACHINE='vuduo',GIT_TERMINAL_PROMPT='0',GIT_ASKPASS='/bin/false')
with (base/'native-cpp.log').open('w') as output:
 result=subprocess.run(['/bin/bash','-lc','set -euo pipefail; source "$HOME/openpli-oe-core/build/env.source"; cd "$HOME/openpli-oe-core/build"; bitbake -R "$HOME/magicbox-native-parse.conf" -c package enigma2 enigma-info magicbox-config magicbox-bootlogo base-files os-release magicbox-games magicbox-fba-cps1 magicbox-fba-cps2 magicbox-fba-cps3 magicbox-fba-neogeo magicbox-fba-sega magicbox-fba-atari magicbox-present magicbox-gamepads magicbox-amiga magicbox-c64 magicbox-computers magicbox-amiga-firmware'],env=environment,stdout=output,stderr=subprocess.STDOUT)
 if result.returncode==0:output.write('NATIVE_CPP_CORE_PACKAGE_COMPLETED\\n')
record.update(SubState='exited',Result='success' if result.returncode==0 else 'exit-code',ExecMainStatus=str(result.returncode),finished_at=datetime.datetime.now(datetime.timezone.utc).isoformat());save()
'''.replace('CHECKSUM', repr(inputs['archive_sha256']))
    subprocess.run(['docker', 'exec', '-i', '-u', 'builder', CONTAINER, 'python3', '-c', program],
                   input=json.dumps(dict(archive=remote, sha256=inputs['archive_sha256'], runner=runner)), text=True, check=True)
    subprocess.run(['docker', 'exec', '-d', '-u', 'builder', CONTAINER, 'python3', '/home/builder/run-native-cpp.py'], check=True)
    inputs.update(build_backend='docker20', container=CONTAINER, phase='building-core-package',
                  environment='Ubuntu 20.04 x86_64 userspace, emulated in the local Docker Desktop Linux ARM VM',
                  previous_qemu_build='stopped-before-native-core; disk and completed caches preserved')
    inputs.setdefault('host_build_overrides',{})['unused_hans_channel_settings_parse']='Native package targets only: BBMASK optional Hans AUTOREV recipes via magicbox-native-parse.conf; full-image targets are unchanged.'
    (PRIVATE / 'native-cpp-inputs.json').write_text(json.dumps(inputs, indent=2) + '\n')
    print('LOCAL_UBUNTU20_NATIVE_CPP_BUILD_STARTED')


if __name__ == '__main__':
    main()
