"""Stage an already verified original-Duo image and run ofgwrite in no-write mode.

This command never starts a flash. It writes only two public image files into
a new task directory on the receiver's existing writable /media/hdd mount.
It refuses insufficient space; it never formats or remounts a data disk.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import re
import sys
import uuid
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
import device


def load(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT/'scripts'/filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def stage_path(value):
    if not re.fullmatch(r'/(?:media/hdd|var/volatile/tmp)/magicbox-install-[0-9a-f]{16}-[0-9a-f]{12}', value):
        raise ValueError('Unexpected task image directory')
    return value


def required_space(report):
    members = report['members']
    if set(members) != {'vuplus/duo/root_cfe_auto.jffs2', 'vuplus/duo/kernel_cfe_auto.bin'}:
        raise ValueError('Only the two original Duo image members can be staged')
    return sum(entry['bytes'] for entry in members.values())+8*1024*1024


def validate_nowrite(output, directory):
    directory = stage_path(directory)
    # A device-selection override, an ambiguous selection or even a successful
    # exit with an error line must never become a usable installation plan.
    if re.search(r'\b(error|failed|aborting|cannot|couldn.t|unable|not supported)\b', output, re.I):
        raise ValueError('The no-write report contains an error')
    expected = {
        'Found kernel file': directory+'/kernel_cfe_auto.bin',
        'Found rootfs file': directory+'/root_cfe_auto.jffs2',
        'Using kernel mtd device': '/dev/mtd1',
        'Using rootfs mtd device': '/dev/mtd0',
    }
    for label, value in expected.items():
        matches = re.findall(r'(?m)^'+re.escape(label)+r':\s*([^\r\n]+)', output)
        if [match.strip() for match in matches] != [value]:
            raise ValueError('The no-write report has an unexpected '+label.lower())
    if 'Found UBIFS rootfs' not in output or 'ofgwrite Utility v4.8.2' not in output:
        raise ValueError('Unexpected receiver filesystem or flash utility version')
    if not re.search(r'(?m)^Flashing rootfs: ubiformat /dev/mtd0 -f '+re.escape(directory+'/root_cfe_auto.jffs2')+r'\s*$', output):
        raise ValueError('The no-write root operation is not the verified UBI plan')
    if not re.search(r'(?m)^Flashing kernel: nandwrite -pm /dev/mtd1 '+re.escape(directory+'/kernel_cfe_auto.bin')+r'\s*$', output):
        raise ValueError('The no-write kernel operation is not the verified NAND plan')
    return {'root': '/dev/mtd0', 'kernel': '/dev/mtd1', 'flash_written': False}


def receiver_script(source, timeout=180):
    remote = '/tmp/magicbox-control-'+uuid.uuid4().hex+'.py'
    # OpenPLi's Python defaults to optimization level 1: assert is removed.
    # Administrative preconditions must remain executable in that interpreter.
    validation = "def require(value, message='Receiver validation failed'):\n    if not value:\n        raise ValueError(message)\n"
    device.put(remote, (validation+source).encode('utf-8'))
    try:
        output = device.shell('python3 '+remote, timeout=timeout)
        lines = [line.split('=',1)[1] for line in output.splitlines() if line.startswith('MAGICBOX_STAGE_RESULT=')]
        if len(lines) != 1:
            raise RuntimeError('The receiver inspection did not complete: '+output[-1500:])
        return json.loads(lines[0])
    finally:
        with device.ftp() as client:
            client.delete(remote)


def storage_prepare(directory, space):
    directory = stage_path(directory)
    return receiver_script('''
import json,os,pathlib
mounts=[line.split() for line in pathlib.Path('/proc/mounts').read_text().splitlines() if line.split()[1]=='/media/hdd']
require(len(mounts)==1 and mounts[0][2]=='vfat' and 'rw' in mounts[0][3].split(','), 'Expected the existing writable FAT staging mount')
base=pathlib.Path('/media/hdd')
require(not base.is_symlink() and str(base.resolve())=='/media/hdd')
stat=os.statvfs(str(base))
available=stat.f_bavail*stat.f_frsize
require(available >= REQUIRED, 'Insufficient space on the existing staging mount')
target=pathlib.Path(DIRECTORY)
require(str(target.parent)==str(base) and not target.exists() and not target.is_symlink())
target.mkdir(mode=0o700)
print('MAGICBOX_STAGE_RESULT='+json.dumps({'available_bytes':available,'required_bytes':REQUIRED,'mount':mounts[0][:4]}))
'''.replace('REQUIRED',repr(space)).replace('DIRECTORY',repr(directory)))


def inspect_staged(directory, expected):
    directory = stage_path(directory)
    return receiver_script('''
import hashlib,json,os,pathlib,stat
require(pathlib.Path('/proc/stb/info/vumodel').read_text().strip()=='duo')
require(pathlib.Path('/proc/stb/info/chipset').read_text().strip()=='7335')
target=pathlib.Path(DIRECTORY)
require(str(target.resolve())==DIRECTORY and not target.is_symlink())
require(set(os.listdir(str(target)))==set(EXPECTED))
result={'files':{},'tools':{},'mac':pathlib.Path('/sys/class/net/eth0/address').read_text().strip()}
for name, expected in EXPECTED.items():
    path=target/name
    require(stat.S_ISREG(path.lstat().st_mode) and path.stat().st_size==expected['bytes'])
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda:stream.read(65536),b''):
            digest.update(block)
    actual={'bytes':path.stat().st_size,'sha256':digest.hexdigest()}
    require(actual==expected, 'Staged image digest differs')
    result['files'][name]=actual
for name in ('ofgwrite','ofgwrite_bin'):
    path=pathlib.Path('/usr/bin')/name
    require(stat.S_ISREG(path.lstat().st_mode))
    result['tools'][name]=hashlib.sha256(path.read_bytes()).hexdigest()
print('MAGICBOX_STAGE_RESULT='+json.dumps(result,sort_keys=True))
'''.replace('DIRECTORY',repr(directory)).replace('EXPECTED',repr(expected)))


def stage(image, sha256):
    if not re.fullmatch(r'[0-9a-fA-F]{64}', sha256):
        raise ValueError('An independently recorded image SHA256 is required')
    report = load('duo_image_format','verify-image.py').verify(image, sha256)
    backup = load('duo_backup_tools','device-backup.py')
    facts = backup.probe()
    if facts['enigma_stopped'] or facts['root_readonly']:
        raise RuntimeError('The receiver must be running normally before staging')
    backup.validate_target_capacity(report,facts)
    backup.no_recordings_due()
    directory = stage_path('/media/hdd/magicbox-install-'+report['sha256'][:16]+'-'+uuid.uuid4().hex[:12])
    space = storage_prepare(directory, required_space(report))
    expected = {}
    with zipfile.ZipFile(image) as archive, device.ftp() as client:
        for name, entry in report['members'].items():
            filename = name.rsplit('/',1)[-1]
            payload = archive.read(name)
            expected[filename] = {key:entry[key] for key in ('bytes','sha256')}
            client.storbinary('STOR '+directory+'/'+filename+'.part',io.BytesIO(payload))
            client.rename(directory+'/'+filename+'.part',directory+'/'+filename)
            print(json.dumps({'staged':filename,'bytes':len(payload)}),flush=True)
    identity = inspect_staged(directory,expected)
    # -n is deliberately fixed. This script contains no flash-mode invocation.
    output = device.shell('/usr/bin/ofgwrite -n -r -k '+directory+'; result=$?; printf "\\nMAGICBOX_NOWRITE_RC=%s\\n" "$result"',timeout=180)
    if re.findall(r'(?m)^MAGICBOX_NOWRITE_RC=([0-9]+)$',output) != ['0']:
        raise RuntimeError('The no-write flash mapping command did not succeed')
    mapping = validate_nowrite(output,directory)
    folder = ROOT/'private'/('receiver-stage-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6])
    folder.mkdir(parents=True)
    (folder/'nowrite.log').write_text(output,encoding='utf-8')
    result = {'staged_at':datetime.now(timezone.utc).isoformat(),'directory':directory,
              'image_sha256':report['sha256'],'receiver':facts,'storage':space,
              'identity':identity,'mapping':mapping,'nowrite_log_sha256':hashlib.sha256(output.encode()).hexdigest(),
              'flash_started':False}
    (folder/'manifest.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'stage_record':str(folder),'flash_started':False,'mapping':mapping}),flush=True)


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image',type=Path,required=True)
    parser.add_argument('--sha256',required=True)
    args=parser.parse_args()
    stage(args.image,args.sha256)
