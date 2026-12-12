"""Resume the same frozen native package build after a stopped container.

Refuses concurrent workers, changed inputs, or an unwritable Linux build volume.
Does not restart Docker Desktop or replace source directories.
"""
from pathlib import Path
import hashlib,json,subprocess,shutil
ROOT=Path(__file__).resolve().parents[2]
CONTAINER='magicbox-vuduo-build20'
def main():
 if shutil.disk_usage(ROOT).free < 5*1024**3:
  raise RuntimeError('Native package build needs at least 5 GiB free on this Mac')
 inputs=json.loads((ROOT/'private/macos-nostalji/native-cpp-inputs.json').read_text())
 assert inputs['build_backend']=='docker20' and inputs['container']==CONTAINER
 manifest=json.loads((ROOT/'source-manifest.json').read_text())
 assert manifest['patch_sha256']==inputs['patch_sha256']
 for row in manifest['files']:
  assert hashlib.sha256((ROOT/row['path']).read_bytes()).hexdigest()==row['sha256'],row['path']
 assert hashlib.sha256(Path(inputs['archive']).read_bytes()).hexdigest()==inputs['archive_sha256']
 program=r'''
from pathlib import Path
import os,json,hashlib,sys,shutil,datetime,fcntl,uuid
request=json.load(sys.stdin);base=Path('/home/builder');oe=base/'openpli-oe-core'
assert 'VERSION_ID="20.04"' in Path('/etc/os-release').read_text() and os.uname().machine=='x86_64'
for p in Path('/proc').glob('[0-9]*/cmdline'):
 if int(p.parent.name)==os.getpid():continue
 try:args=p.read_bytes().split(bytes([0]))
 except OSError:continue
 assert not any(a.endswith(b'/run-native-cpp.py') or b'/bitbake/bin/bitbake' in a for a in args), 'An owned build worker is still live'
probe=base/('.magicbox-resume-rw-'+uuid.uuid4().hex)
with probe.open('xb') as f:f.write(b'RW\n');f.flush();os.fsync(f.fileno())
assert probe.read_bytes()==b'RW\n';probe.unlink()
archive=base/('native-cpp-'+request['sha256'][:16]+'.tar.gz')
assert hashlib.sha256(archive.read_bytes()).hexdigest()==request['sha256']
for row in request['files']:
 rel=Path(row['path']);assert rel.parts[0]=='meta-magicbox'
 for actual in (oe/rel,base/'magicbox-source'/rel):
  assert hashlib.sha256(actual.read_bytes()).hexdigest()==row['sha256'],str(actual)
status=base/'native-cpp-status.json';record=json.loads(status.read_text())
assert record['archive_sha256']==request['sha256']
runner=base/'run-native-cpp.py';text=runner.read_text()
assert request['sha256'] in text and 'bitbake -c package enigma2' in text and 'magicbox-present' in text
stamp=datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
shutil.copy2(status,base/('native-cpp-interrupted-'+stamp+'.json'))
shutil.copy2(base/'native-cpp.log',base/('native-cpp-interrupted-'+stamp+'.log'))
# The stopped container killed all clients and its cooker. Lock the actual
# file before removing only the stale socket, never another live server's lock.
with (oe/'build/bitbake.lock').open('a+') as lock:
 fcntl.flock(lock.fileno(),fcntl.LOCK_EX|fcntl.LOCK_NB)
 socket=oe/'build/bitbake.sock'
 if socket.exists():socket.unlink()
record.update(SubState='exited',Result='interrupted',ExecMainStatus='255',interrupted_by='host disk exhaustion; stopped container verified; resuming identical input')
status.write_text(json.dumps(record,indent=2)+'\n')
print('FROZEN_INPUTS_AND_RW_VOLUME_VERIFIED')
'''
 r=subprocess.run(['docker','exec','-i','-u','builder',CONTAINER,'python3','-c',program],input=json.dumps(dict(sha256=inputs['archive_sha256'],files=manifest['files'])),text=True,capture_output=True,check=True)
 print(r.stdout.strip())
 subprocess.run(['docker','exec','-d','-u','builder',CONTAINER,'python3','/home/builder/run-native-cpp.py'],check=True)
 print('SAME_FROZEN_PACKAGE_BUILD_RESUMED')
if __name__=='__main__':main()
