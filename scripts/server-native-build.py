"""Keep an encrypted, localhost-only build disk tunnel to the owned server.

The task filesystem stays on H:. The server executes the build with explicit
CPU/memory limits; no other server filesystems are used as build storage.
"""
import getpass
import pathlib
import shlex
import socket
import sys
import tarfile
import tempfile
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'tools/ssh-runtime'))
import paramiko


def forward(channel, origin, destination):
    try:
        connection = socket.create_connection(('127.0.0.1', 22025), timeout=10)
        connection.settimeout(None)
        def outbound():
            try:
                while True:
                    data = connection.recv(262144)
                    if not data:
                        break
                    channel.sendall(data)
            finally:
                channel.close()
        threading.Thread(target=outbound, daemon=True).start()
        try:
            while True:
                data = channel.recv(262144)
                if not data:
                    break
                connection.sendall(data)
        finally:
            connection.close()
            channel.close()
    except Exception as error:
        print('Build disk connection ended:', type(error).__name__, flush=True)


client = paramiko.SSHClient()
client.load_host_keys(str(ROOT.parent/'.magicbox-server-known-hosts'))
client.set_missing_host_key_policy(paramiko.RejectPolicy())
client.connect('45.87.174.241', username='root', password=getpass.getpass('SSH password: '), timeout=20, allow_agent=False, look_for_keys=False)
transport = client.get_transport()
transport.set_keepalive(15)
transport.request_port_forward('127.0.0.1', 22024, handler=lambda c,o,d: threading.Thread(target=forward,args=(c,o,d),daemon=True).start())


def command(text):
    channel = transport.open_session()
    channel.set_combine_stderr(True)
    channel.exec_command(text)
    while True:
        block = channel.recv(65536)
        if not block:
            break
        print(block.decode('utf-8', 'replace'), end='', flush=True)
    code = channel.recv_exit_status()
    if code:
        raise RuntimeError('Build host command failed: %d' % code)


try:
    command('install -d -m 700 /opt/magicbox-native-build')
    with client.open_sftp() as sftp:
        sftp.put(str(ROOT/'scripts/native-server-stage.sh'), '/opt/magicbox-native-build/stage.sh')
    command('MAGICBOX_NBD_PORT=22024 bash /opt/magicbox-native-build/stage.sh mount')
    with tempfile.TemporaryDirectory(prefix='magicbox-native-sync-') as temporary:
        archive = pathlib.Path(temporary)/'layer.tar.gz'
        with tarfile.open(archive,'w:gz') as bundle:
            bundle.add(ROOT/'meta-magicbox',arcname='meta-magicbox')
        with client.open_sftp() as sftp:
            sftp.put(str(archive), '/mnt/magicbox-build/home/builder/magicbox-layer.tar.gz')
            sftp.put(str(ROOT/'scripts/vm-setup-build.sh'), '/mnt/magicbox-build/home/builder/vm-setup-build.sh')
    command('bash /opt/magicbox-native-build/stage.sh start')
    print('Native build started. Encrypted build disk tunnel remains active.',flush=True)
    cursor = None
    while transport.is_active():
        time.sleep(30)
        arguments = '--after-cursor='+shlex.quote(cursor) if cursor else '-n 80'
        _, output, _ = client.exec_command('journalctl -u magicbox-native-build --no-pager -o cat --show-cursor '+arguments, timeout=20)
        for line in output.read().decode('utf-8','replace').splitlines():
            if line.startswith('-- cursor: '):
                cursor = line[11:]
            else:
                print(line, flush=True)
                with (ROOT/'build-vm/native-build.log').open('a',encoding='utf-8') as log:
                    log.write(line+'\n')
except Exception:
    # A failed setup retains this tunnel for inspection/recovery of the task mount.
    import traceback
    traceback.print_exc()
    print('Build setup needs attention; retaining the encrypted disk connection.',flush=True)
    while transport.is_active():
        time.sleep(30)
finally:
    client.close()
