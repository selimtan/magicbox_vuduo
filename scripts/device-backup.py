"""Private, consistent root-volume/kernel backup before a verified image install.

--probe is read-only. An actual backup requires the independently recorded
image SHA256 and a valid original-Duo build archive. It pauses the old GUI,
remounts root read-only while streaming directly to this PC, then restores
the previous running GUI. It does not flash or install anything.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
import uuid
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
import device


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT/'scripts'/filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def probe():
    source = (ROOT/'scripts/receiver-backup-agent.py').read_text(encoding='utf-8')
    source = source.rsplit("\nif __name__ == '__main__':", 1)[0]
    source += "\nprint('MAGICBOX_BACKUP_PROBE='+json.dumps(Receiver().info(),sort_keys=True))\n"
    output = device.script(source)
    return json.loads(next(line.split('=', 1)[1] for line in output.splitlines()
                           if line.startswith('MAGICBOX_BACKUP_PROBE=')))


def command(value):
    output = device.shell(value+'; status=$?; printf "\\nMAGICBOX_COMMAND_RC=%s\\n" "$status"')
    codes = re.findall(r'(?m)^MAGICBOX_COMMAND_RC=([0-9]+)$', output)
    if len(codes) != 1 or codes[0] != '0':
        raise RuntimeError('Receiver command failed: '+value+'\n'+output)


def no_recordings_due():
    with urllib.request.urlopen('http://'+device.HOST+'/web/timerlist', timeout=15) as response:
        timers = ET.fromstring(response.read())
    if timers.tag != 'e2timerlist':
        raise RuntimeError('Recording schedule could not be validated')
    now = int(time.time())
    for timer in timers.findall('e2timer'):
        if timer.findtext('e2disabled') == '1' or timer.findtext('e2justplay') == '1':
            continue
        begin, end = int(timer.findtext('e2timebegin')), int(timer.findtext('e2timeend'))
        if timer.findtext('e2state') == '2' or (begin < now+1200 and end > now):
            raise RuntimeError('A recording is running or scheduled during the backup interval')


def samba_services():
    # Samba keeps writable TDB files on UBIFS even after Enigma2 has stopped.
    # Inspect executable identity, including its renamed worker processes.
    source = """
import json,os,pathlib
services={name:False for name in ('smbd','nmbd','wsdd')}
for proc in pathlib.Path('/proc').glob('[0-9]*'):
    try: executable=os.readlink(str(proc/'exe'))
    except OSError: continue
    for name in services:
        if executable=='/usr/sbin/'+name: services[name]=True
print('MAGICBOX_BACKUP_SERVICES='+json.dumps(services,sort_keys=True))
"""
    output = device.script(source)
    rows = [line.split('=',1)[1] for line in output.splitlines()
            if line.startswith('MAGICBOX_BACKUP_SERVICES=')]
    if len(rows) != 1:
        raise RuntimeError('Cannot inspect receiver sharing services')
    result = json.loads(rows[0])
    if set(result) != {'smbd','nmbd','wsdd'} or any(type(value) is not bool for value in result.values()):
        raise RuntimeError('Unexpected sharing-service state')
    return result


def set_samba_services(expected):
    current = samba_services()
    for name in ('smbd','nmbd','wsdd'):
        if current[name] == expected[name]:
            continue
        action = 'start' if expected[name] else 'stop'
        # The receiver init script's start branch deletes/rebuilds share
        # definitions. Use its exact daemon commands without touching shares.
        command('start-stop-daemon --'+action+' --quiet --exec /usr/sbin/'+name)
    deadline = time.monotonic()+15
    while time.monotonic() < deadline:
        if samba_services() == expected:
            return
        time.sleep(0.25)
    raise RuntimeError('Sharing services did not reach the expected state')


def download(base, token, name, expected, destination):
    request = urllib.request.Request(base+'/export/'+name, headers={'Authorization': 'Bearer '+token})
    digest, count = hashlib.sha256(), 0
    temporary = destination.with_suffix(destination.suffix+'.partial')
    try:
        with urllib.request.urlopen(request, timeout=25) as response, temporary.open('xb') as output:
            if response.status != 200 or int(response.headers['Content-Length']) != expected:
                raise RuntimeError('Unexpected backup stream size')
            progress_at = time.monotonic()+30
            while block := response.read(65536):
                count += len(block)
                if count > expected:
                    raise RuntimeError('Backup stream exceeded the expected size')
                output.write(block)
                digest.update(block)
                if time.monotonic() >= progress_at:
                    print(json.dumps({'backup': name, 'bytes_received': count, 'expected_bytes': expected}), flush=True)
                    progress_at = time.monotonic()+30
            output.flush()
            os.fsync(output.fileno())
        if count != expected:
            raise RuntimeError('Backup stream was truncated')
        result_request = urllib.request.Request(base+'/result/'+name, headers={'Authorization': 'Bearer '+token})
        with urllib.request.urlopen(result_request, timeout=15) as response:
            result = json.load(response)
        local = {'complete': True, 'bytes': count, 'sha256': digest.hexdigest()}
        if result != local:
            raise RuntimeError('Receiver and PC backup completion/digest differ')
        temporary.replace(destination)
        return dict(local, file=destination.name)
    finally:
        temporary.unlink(missing_ok=True)


def validate_backup_headers(folder, facts):
    verifier = module('image_format', 'verify-image.py')
    path = folder/'rootfs.ubifs'
    if path.stat().st_size != facts['root_bytes']:
        raise ValueError('The full root-volume backup is incomplete')
    with path.open('rb') as source:
        header = source.read(4096)
    verifier.require(header[:4] == b'\x31\x18\x10\x06' and header[20] == 6,
                     'Backup root is not a UBIFS superblock')
    verifier.require(verifier.le32(header, 16) == 4096 and
                     verifier.crc(header[8:]) == verifier.le32(header, 4), 'Backup superblock CRC failed')
    verifier.require(verifier.le32(header, 32) == 2048 and verifier.le32(header, 36) == facts['leb_bytes'],
                     'Backup UBIFS geometry differs from the receiver')
    verifier.require(verifier.le32(header, 40) == facts['root_lebs'] and verifier.le32(header, 80) == 4,
                     'Backup UBIFS volume size/version differs from the receiver')
    # The physical MTD kernel contains erased padding after the gzip payload.
    raw = (folder/'kernel-mtd.bin').read_bytes()
    import zlib
    decoder = zlib.decompressobj(16+zlib.MAX_WBITS)
    expanded = decoder.decompress(raw, 32*1024*1024+1)
    verifier.require(decoder.eof and len(expanded) <= 32*1024*1024,
                     'Backed-up kernel is not a complete bounded gzip stream')
    verifier.require(not decoder.unused_data.strip(b'\xff'), 'Non-erased data follows the backed-up kernel')
    payload = raw[:len(raw)-len(decoder.unused_data)] if decoder.unused_data else raw
    result = verifier.validate_kernel(payload)
    (folder/'kernel_cfe_auto.bin').write_bytes(payload)
    return dict(result, bytes=len(payload), sha256=hashlib.sha256(payload).hexdigest())


def configuration_snapshot(frozen=False):
    arguments = [sys.executable, str(ROOT/'scripts/device-preflight.py')]
    if frozen:
        arguments.append('--require-frozen')
    try:
        result = subprocess.run(arguments, check=True, capture_output=True, text=True, encoding='utf-8')
    except subprocess.CalledProcessError as error:
        diagnostics = ROOT/'private'/('configuration-snapshot-error-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6]+'.json')
        diagnostics.parent.mkdir(parents=True, exist_ok=True)
        diagnostics.write_text(json.dumps({'require_frozen':frozen,'exit_code':error.returncode,
                                           'stdout':error.stdout,'stderr':error.stderr},indent=2)+'\n',encoding='utf-8')
        raise RuntimeError('Receiver snapshot failed; private diagnostics: '+str(diagnostics)) from None
    info = json.loads(result.stdout.strip().splitlines()[-1])
    if frozen and info.get('frozen_consistent_snapshot') is not True:
        raise RuntimeError('The private configuration snapshot was not confirmed frozen')
    return info


def validate_target_capacity(image, facts):
    """Keep a new UBI volume within this receiver's measured root allocation.

    A partition-sized UBI container can still reserve too many root LEBs after
    UBI's own tables, wear-leveling and bad-block reserve are accounted for.
    The existing, successfully mounted root volume supplies a conservative bound.
    """
    maximum = facts['root_lebs']
    if (type(maximum) is not int or not 3 <= maximum <= 920 or
            facts['leb_bytes'] != 126976 or facts['root_bytes'] != maximum*126976):
        raise ValueError('Unexpected measured original-Duo root volume')
    required = image['members']['vuplus/duo/root_cfe_auto.jffs2']['reserved_root_eraseblocks']
    if type(required) is not int or not 3 <= required <= maximum:
        raise ValueError('Image root volume exceeds the receiver measured UBI allocation')
    return {'required_root_lebs':required,'available_root_lebs':maximum}


def backup(image, sha256):
    if not re.fullmatch(r'[0-9a-fA-F]{64}', sha256):
        raise ValueError('A trusted 64-digit SHA256 is required')
    image_report = module('image_format', 'verify-image.py').verify(image, sha256)
    facts = probe()
    if facts['root_readonly'] or facts['enigma_stopped']:
        raise RuntimeError('The receiver is not in its expected normal running state')
    validate_target_capacity(image_report, facts)
    if shutil.disk_usage(ROOT).free < facts['root_bytes']+512*1024*1024:
        raise RuntimeError('Insufficient private backup space on this PC')
    no_recordings_due()
    services_before = samba_services()
    snapshot_info = configuration_snapshot()
    folder = ROOT/'private'/('receiver-full-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6])
    folder.mkdir(parents=True)
    (folder/'image-format-check.json').write_text(json.dumps(image_report, indent=2)+'\n', encoding='utf-8')
    remote = '/tmp/magicbox-backup-'+uuid.uuid4().hex
    token = secrets.token_hex(32)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
        route.connect((device.HOST, 80))
        peer = route.getsockname()[0]
    command('mkdir -m 700 '+remote)
    base, pause_attempted, readonly_attempted = None, False, False
    service_freeze_attempted = False
    manifest = {'complete': False, 'scope': facts['scope'], 'receiver': facts,
                'services_before_backup': services_before,
                'configuration_snapshot': snapshot_info['private_snapshot'],
                'configuration_snapshot_before_freeze': snapshot_info['private_snapshot'],
                'configuration_snapshot_frozen': False,
                'started_at': datetime.now(timezone.utc).isoformat(), 'exports': {}}
    try:
        device.put(remote+'/agent.py', (ROOT/'scripts/receiver-backup-agent.py').read_bytes())
        device.put(remote+'/config.json', json.dumps({'token': token, 'peer': peer}).encode())
        command('(nohup python3 '+remote+'/agent.py --config '+remote+'/config.json >'+remote+'/agent.log 2>&1 </dev/null &)' )
        for attempt in range(20):
            try:
                ready = json.loads(device.get(remote+'/ready.json'))
                if not 1024 <= int(ready['port']) <= 65535 or int(ready['pid']) <= 1:
                    raise ValueError('Unexpected backup agent identity')
                base = 'http://%s:%d' % (device.HOST, ready['port'])
                break
            except __import__('ftplib').error_perm:
                time.sleep(0.5)
        if not base:
            raise RuntimeError('The temporary backup agent did not become ready')

        def remote_json(endpoint):
            request = urllib.request.Request(base+endpoint, headers={'Authorization': 'Bearer '+token})
            with urllib.request.urlopen(request, timeout=15) as response:
                return json.load(response)

        no_recordings_due()
        pause_attempted = True
        command('init 4')
        for attempt in range(25):
            if remote_json('/info')['enigma_stopped']:
                break
            time.sleep(0.5)
        else:
            raise RuntimeError('Enigma2 did not stop cleanly')
        service_freeze_attempted = True
        set_samba_services({name:False for name in services_before})
        readonly_attempted = True
        command('sync && mount -o remount,ro /')
        state = remote_json('/info')
        if not state['root_readonly'] or not state['enigma_stopped']:
            raise RuntimeError('The receiver did not enter the consistent backup state')
        # init 4 flushes Enigma2's in-memory settings. The migration source must
        # reflect those final writes, from the same frozen state as the raw OS.
        frozen_snapshot = configuration_snapshot(frozen=True)
        manifest['configuration_snapshot'] = frozen_snapshot['private_snapshot']
        manifest['configuration_snapshot_frozen'] = True
        for name, size, target in (('rootfs', facts['root_bytes'], 'rootfs.ubifs'),
                                   ('kernel', 0x400000-len(facts['kernel_bad_blocks'])*131072, 'kernel-mtd.bin')):
            manifest['exports'][name] = download(base, token, name, size, folder/target)
        manifest['kernel_payload'] = validate_backup_headers(folder, facts)
        manifest['complete'] = True
        manifest['completed_at'] = datetime.now(timezone.utc).isoformat()
    finally:
        # Restore the old receiver even after an interrupted/failed transfer.
        # This script intentionally has no flash invocation.
        recovery_errors = []
        if readonly_attempted:
            try:
                command('mount -o remount,rw /')
            except Exception as error:
                recovery_errors.append(str(error))
        if service_freeze_attempted:
            try:
                set_samba_services(services_before)
                manifest['sharing_services_restored'] = True
            except Exception as error:
                manifest['sharing_services_restored'] = False
                recovery_errors.append(str(error))
        if pause_attempted:
            try:
                command('init 3')
                deadline = time.monotonic()+60
                while time.monotonic() < deadline:
                    try:
                        with urllib.request.urlopen('http://'+device.HOST+'/web/about', timeout=3) as response:
                            if ET.fromstring(response.read()).tag == 'e2abouts':
                                break
                    except (OSError, ET.ParseError):
                        pass
                    time.sleep(1)
                else:
                    raise RuntimeError('The old receiver web interface did not return after restarting Enigma2')
            except Exception as error:
                recovery_errors.append(str(error))
        if base:
            try:
                request = urllib.request.Request(base+'/stop', headers={'Authorization': 'Bearer '+token})
                urllib.request.urlopen(request, timeout=5).close()
            except Exception:
                pass  # The helper also expires by itself; no flash state is held.
        manifest['receiver_recovery_errors'] = recovery_errors
        if recovery_errors:
            manifest['complete'] = False
        # Remove only the four known temporary task files, without recursion.
        try:
            with device.ftp() as client:
                for name in ('agent.py', 'config.json', 'ready.json', 'agent.log'):
                    try:
                        client.delete(remote+'/'+name)
                    except __import__('ftplib').error_perm:
                        pass
                try:
                    client.rmd(remote)
                except __import__('ftplib').error_perm:
                    pass
        except Exception as error:
            manifest['temporary_cleanup_error'] = type(error).__name__
        (folder/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
        if recovery_errors:
            raise RuntimeError('Receiver state recovery failed; inspect private manifest')
    print(json.dumps({'complete': manifest['complete'], 'private_backup': str(folder)}, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', action='store_true')
    parser.add_argument('--image', type=Path)
    parser.add_argument('--sha256')
    args = parser.parse_args()
    if args.probe:
        if args.image or args.sha256:
            parser.error('--probe cannot be combined with backup arguments')
        print(json.dumps(probe(), ensure_ascii=False, sort_keys=True))
    else:
        if not args.image or not args.sha256:
            parser.error('An actual verified image and trusted SHA256 are required before pausing the receiver')
        backup(args.image, args.sha256)
