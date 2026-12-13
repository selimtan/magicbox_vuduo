"""Read-only build-capacity audit of the already authorized update server."""
import getpass
import pathlib
import sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]/'tools/ssh-runtime'))
import paramiko

client = paramiko.SSHClient()
client.load_host_keys(str(pathlib.Path(__file__).resolve().parents[2]/'.magicbox-server-known-hosts'))
client.set_missing_host_key_policy(paramiko.RejectPolicy())
client.connect('45.87.174.241', username='root', password=getpass.getpass('SSH password: '), timeout=15, allow_agent=False, look_for_keys=False)
try:
    for command in ['cat /etc/os-release', 'ls -l /dev/nbd* /dev/kvm 2>/dev/null || true', 'command -v nbd-client; command -v qemu-nbd; command -v gcc', 'find /lib/modules/$(uname -r) -name "nbd.ko*" -print', 'test ! -e /mnt/magicbox-build && echo magicbox-build-path-unused']:
        _, out, error = client.exec_command(command, timeout=15)
        print(command+':\n'+out.read().decode(), flush=True)
finally:
    client.close()
