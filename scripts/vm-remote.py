"""Control this task's build VM through its pinned, build-only SSH key."""
import argparse
import pathlib
import sys
import tarfile
import tempfile
import uuid

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'tools/ssh-runtime'))
import paramiko

parser = argparse.ArgumentParser()
parser.add_argument('action', choices=['status', 'setup', 'sync', 'poweroff', 'script'])
parser.add_argument('--script', type=pathlib.Path)
args = parser.parse_args()
client = paramiko.SSHClient()
client.load_host_keys(str(ROOT/'build-vm/known_hosts'))
client.set_missing_host_key_policy(paramiko.RejectPolicy())
key = paramiko.Ed25519Key.from_private_key_file(str(ROOT/'build-vm/builder_ed25519'))
client.connect('127.0.0.1', port=22022, username='builder', pkey=key, allow_agent=False, look_for_keys=False, timeout=30, banner_timeout=60, auth_timeout=60)
client.get_transport().set_keepalive(15)
remote_script = None
try:
    if args.action in ('setup', 'sync'):
        with tempfile.TemporaryDirectory(prefix='magicbox-vm-sync-') as temporary:
            archive = pathlib.Path(temporary)/'layer.tar.gz'
            with tarfile.open(archive, 'w:gz') as tar:
                tar.add(ROOT/'meta-magicbox', arcname='meta-magicbox')
            with client.open_sftp() as sftp:
                for local, remote in [(archive, '/home/builder/magicbox-layer.tar.gz'), (ROOT/'scripts/vm-setup-build.sh', '/home/builder/vm-setup-build.sh')]:
                    temporary_remote = remote+'.new-'+uuid.uuid4().hex
                    sftp.put(str(local), temporary_remote)
                    sftp.posix_rename(temporary_remote, remote)
        command = 'true' if args.action == 'sync' else 'mkdir -p /home/builder/magicbox-source && tar -xzf /home/builder/magicbox-layer.tar.gz -C /home/builder/magicbox-source && bash /home/builder/vm-setup-build.sh'
    elif args.action == 'script':
        if not args.script or not args.script.is_file():
            raise ValueError('A saved local VM administration script is required')
        remote_script = '/home/builder/magicbox-local-admin-'+uuid.uuid4().hex+'.sh'
        with client.open_sftp() as sftp:
            sftp.put(str(args.script), remote_script)
        command = 'sudo -n /bin/bash '+remote_script
    elif args.action == 'poweroff':
        command = 'sudo poweroff'
    else:
        command = 'uname -a; free -m; df -h / /home/builder/openpli-oe-core/build/tmp; systemctl show magicbox-local-build -p ActiveState -p MainPID -p Result -p MemoryCurrent -p CPUUsageNSec -p InvocationID; journalctl -u magicbox-local-build -n 15 --no-pager -o cat'
    transport = client.get_transport()
    channel = transport.open_session()
    channel.set_combine_stderr(True)
    channel.exec_command(command)
    while True:
        data = channel.recv(65536)
        if not data:
            break
        sys.stdout.write(data.decode('utf-8', 'replace'))
        sys.stdout.flush()
    code = channel.recv_exit_status()
    if code and args.action != 'poweroff':
        raise SystemExit(code)
finally:
    if remote_script:
        try:
            with client.open_sftp() as sftp:
                sftp.remove(remote_script)
        except Exception:
            pass
    client.close()
