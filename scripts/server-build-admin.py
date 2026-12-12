"""Inspect or synchronize only the task's remote build workspace."""
import argparse
from datetime import datetime, timezone
import getpass
import pathlib
import shutil
import sys
import tarfile
import tempfile
import time
import uuid

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / 'tools/ssh-runtime'))
import paramiko

parser = argparse.ArgumentParser()
parser.add_argument('action', choices=['status', 'sync', 'script', 'restart', 'watch'])
parser.add_argument('--script', type=pathlib.Path)
parser.add_argument('--sync-stage', action='store_true', help='Upload the task mount helper with a recovery script')
parser.add_argument('--journal', action='store_true', help='Observe task journal as well as status, without a disk tunnel')
parser.add_argument('--unit', choices=['magicbox-native-build', 'magicbox-fast-copy'], default='magicbox-native-build')
parser.add_argument('--log-dir', type=pathlib.Path, default=ROOT/'build-vm')
parser.add_argument('--host-free-guard', action='store_true', help='Stop only the watched task if the fast-volume host has less than 8 GiB free')
args = parser.parse_args()
if args.unit != 'magicbox-native-build' and args.action not in ('watch','status'):
    parser.error('--unit applies only to status/watch')
if args.host_free_guard and args.action != 'watch':
    parser.error('--host-free-guard applies only to watch')
if args.action == 'watch':
    args.log_dir.mkdir(parents=True,exist_ok=True)
client = paramiko.SSHClient()
client.load_host_keys(str(ROOT.parent / '.magicbox-server-known-hosts'))
client.set_missing_host_key_policy(paramiko.RejectPolicy())
client.connect('45.87.174.241', username='root', password=getpass.getpass('SSH password: '), timeout=20, allow_agent=False, look_for_keys=False)
client.get_transport().set_keepalive(15)

def run(command):
    channel = client.get_transport().open_session()
    channel.set_combine_stderr(True)
    channel.exec_command(command)
    while True:
        block = channel.recv(65536)
        if not block:
            break
        print(block.decode('utf-8', 'replace'), end='', flush=True)
    code = channel.recv_exit_status()
    if code:
        raise RuntimeError('Remote task command failed: %s' % code)

try:
    if args.action in ('sync', 'restart'):
        run('mountpoint -q /mnt/magicbox-build && test -d /mnt/magicbox-build/home/builder')
        with tempfile.TemporaryDirectory(prefix='magicbox-build-sync-') as temporary:
            archive = pathlib.Path(temporary)/'layer.tar.gz'
            with tarfile.open(archive, 'w:gz') as bundle:
                bundle.add(ROOT/'meta-magicbox', arcname='meta-magicbox')
            with client.open_sftp() as sftp:
                sftp.put(str(archive), '/mnt/magicbox-build/home/builder/magicbox-layer.tar.gz.new')
                sftp.posix_rename('/mnt/magicbox-build/home/builder/magicbox-layer.tar.gz.new', '/mnt/magicbox-build/home/builder/magicbox-layer.tar.gz')
                sftp.put(str(ROOT/'scripts/vm-setup-build.sh'), '/mnt/magicbox-build/home/builder/vm-setup-build.sh.new')
                sftp.posix_rename('/mnt/magicbox-build/home/builder/vm-setup-build.sh.new', '/mnt/magicbox-build/home/builder/vm-setup-build.sh')
        print('Updated the task input archive; running compiler sources were not overwritten.', flush=True)
        if args.action == 'restart':
            with client.open_sftp() as sftp:
                sftp.put(str(ROOT/'scripts/restart-native-build.sh'), '/opt/magicbox-native-build/restart.sh')
            run('bash /opt/magicbox-native-build/restart.sh')
    elif args.action == 'script':
        if not args.script or not args.script.is_file():
            raise ValueError('A saved task script is required')
        remote_script = '/opt/magicbox-native-build/admin-'+uuid.uuid4().hex+'.sh'
        with client.open_sftp() as sftp:
            sftp.put(str(args.script), remote_script)
            if args.sync_stage:
                sftp.put(str(ROOT/'scripts/native-server-stage.sh'), '/opt/magicbox-native-build/stage.sh.new')
                sftp.posix_rename('/opt/magicbox-native-build/stage.sh.new', '/opt/magicbox-native-build/stage.sh')
        try:
            run('bash '+remote_script)
        finally:
            try:
                with client.open_sftp() as sftp:
                    sftp.remove(remote_script)
            except Exception:
                pass
    elif args.action == 'watch':
        journal_cursor = None
        log_prefix = 'native' if args.unit == 'magicbox-native-build' else 'fast-copy'
        cursor_path = args.log_dir/(log_prefix+'-journal.cursor')
        if args.journal and cursor_path.is_file():
            journal_cursor = cursor_path.read_text().strip()
        while client.get_transport().is_active():
            _, output, _ = client.exec_command('systemctl show '+args.unit+' -p ActiveState -p SubState -p MainPID -p TasksCurrent -p MemoryCurrent -p CPUUsageNSec -p Result -p ExecMainStatus', timeout=30)
            fields = dict(line.split('=',1) for line in output.read().decode().splitlines() if '=' in line)
            _, disk_stats, _ = client.exec_command('cat /sys/block/nbd3/stat /sys/block/nbd2/stat', timeout=30)
            for prefix, row in zip(('disk_','fast_disk_'),disk_stats.read().decode().splitlines()):
                counters = row.split()
                if len(counters) >= 11 and all(value.isdigit() for value in counters):
                    fields.update({prefix+'read_bytes':int(counters[2])*512,
                                   prefix+'written_bytes':int(counters[6])*512,
                                   prefix+'io_inflight':int(counters[8])})
            fast_path = ROOT/'build-vm/fast-disk-path.txt'
            if fast_path.is_file():
                fast_disk = pathlib.Path(fast_path.read_text().strip())
                fields['host_fast_volume_free_bytes'] = shutil.disk_usage(fast_disk.parent).free
                if args.host_free_guard and fields['host_fast_volume_free_bytes'] < 8*1024**3 and fields.get('ActiveState') in ('active','activating'):
                    run('systemctl stop --no-block '+args.unit)
                    fields['host_space_guard_stop_requested'] = True
            fields['observed_at'] = datetime.now(timezone.utc).isoformat()
            import json
            line = json.dumps(fields, sort_keys=True)
            print(line, flush=True)
            with (args.log_dir/(log_prefix+'-status.log')).open('a', encoding='utf-8') as log:
                log.write(line+'\n')
            if args.journal:
                import shlex
                position = '--after-cursor='+shlex.quote(journal_cursor) if journal_cursor else '-n 80'
                _, journal, _ = client.exec_command('journalctl -u '+args.unit+' --no-pager -o cat --show-cursor '+position, timeout=30)
                for entry in journal.read().decode('utf-8', 'replace').splitlines():
                    if entry.startswith('-- cursor: '):
                        journal_cursor = entry[11:]
                        cursor_path.write_text(journal_cursor+'\n')
                    else:
                        print(entry, flush=True)
                        with (args.log_dir/(log_prefix+'-build.log')).open('a', encoding='utf-8') as log:
                            log.write(entry+'\n')
            if fields.get('ActiveState') in ('failed', 'inactive'):
                break
            time.sleep(30)
    else:
        run('systemctl show '+args.unit+' -p ActiveState -p SubState -p MainPID -p TasksCurrent -p MemoryCurrent -p CPUUsageNSec -p Result -p ExecMainStatus; journalctl -u '+args.unit+' -n 20 --no-pager; df -h / /mnt/magicbox-build')
finally:
    client.close()
