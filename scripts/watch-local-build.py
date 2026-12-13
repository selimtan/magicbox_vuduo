"""Observe the local build and stop its unit if host SSD free space is low."""
from datetime import datetime, timezone
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'tools/ssh-runtime'))
import paramiko

parser=argparse.ArgumentParser()
parser.add_argument('--unit',choices=('magicbox-local-build','magicbox-native-key-routing','magicbox-emc-build','magicbox-preview-engine-build'),default='magicbox-local-build')
parser.add_argument('--min-host-free-gib',type=int,choices=range(6,65),default=8)
args=parser.parse_args()
unit=args.unit
prefix={'magicbox-local-build':'local-native','magicbox-native-key-routing':'native-key-routing','magicbox-emc-build':'emc','magicbox-preview-engine-build':'preview-engine'}[unit]

cache = Path(os.environ['LOCALAPPDATA'])/'CodexBuildCache/magicbox-vuduo-01a1a15f'
client = paramiko.SSHClient()
client.load_host_keys(str(ROOT/'build-vm/known_hosts'))
client.set_missing_host_key_policy(paramiko.RejectPolicy())
client.connect('127.0.0.1', port=22022, username='builder',
               pkey=paramiko.Ed25519Key.from_private_key_file(str(ROOT/'build-vm/builder_ed25519')),
               allow_agent=False, look_for_keys=False, timeout=30, banner_timeout=60, auth_timeout=60)
client.get_transport().set_keepalive(15)
cursor = None
try:
    while True:
        _, out, _ = client.exec_command('systemctl show '+unit+' -p ActiveState -p SubState -p MainPID -p MemoryCurrent -p Result -p ExecMainStatus', timeout=30)
        fields = dict(line.split('=', 1) for line in out.read().decode().splitlines() if '=' in line)
        fields['observed_at'] = datetime.now(timezone.utc).isoformat()
        fields['host_ssd_free_bytes'] = shutil.disk_usage(cache).free
        fields['host_space_guard_gib'] = args.min_host_free_gib
        if fields['host_ssd_free_bytes'] < args.min_host_free_gib*1024**3 and fields.get('ActiveState') in ('active', 'activating'):
            _, stop, error = client.exec_command('sudo -n systemctl stop --no-block '+unit, timeout=30)
            if stop.channel.recv_exit_status() != 0:
                raise RuntimeError('Could not stop the local build on the host space guard')
            fields['host_space_guard_stop_requested'] = True
        print(json.dumps(fields), flush=True)
        with (cache/'logs'/(prefix+'-status.log')).open('a', encoding='utf-8') as log:
            log.write(json.dumps(fields)+'\n')
        position = '--after-cursor='+cursor if cursor else '-n 30'
        _, out, _ = client.exec_command('journalctl -u '+unit+' --no-pager -o cat --show-cursor '+position, timeout=30)
        with (cache/'logs'/(prefix+'-build.log')).open('a', encoding='utf-8') as log:
            for line in out.read().decode('utf-8', 'replace').splitlines():
                if line.startswith('-- cursor: '):
                    cursor = line[11:]
                else:
                    print(line, flush=True)
                    log.write(line+'\n')
        if fields.get('ActiveState') in ('failed', 'inactive'):
            break
        time.sleep(15)
finally:
    client.close()
