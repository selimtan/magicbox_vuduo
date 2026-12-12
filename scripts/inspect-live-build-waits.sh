#!/bin/bash
set -euo pipefail
systemctl show magicbox-native-build -p ActiveState -p MainPID -p Result -p CPUUsageNSec
python3 -u - <<'PY'
from pathlib import Path
import subprocess
group=Path('/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs')
for pid in group.read_text().split():
    process=Path('/proc')/pid
    try:
        name=(process/'comm').read_text().strip()
        wait=(process/'wchan').read_text().strip()
        state=next(line for line in (process/'status').read_text().splitlines() if line.startswith('State:'))
        args=(process/'cmdline').read_bytes().replace(b'\0',b' ').decode(errors='replace')
        print('TASK',pid,name,state,wait,args[:280],flush=True)
    except FileNotFoundError:
        pass
lines=subprocess.check_output(['ss','-tinpH'],text=True).splitlines()
for index,line in enumerate(lines[:-1]):
    if 'pid=2445064,' in line:
        print('DISK_TUNNEL_TCP',lines[index+1].strip(),flush=True)
for name in ('max_sectors_kb','nr_requests','rotational'):
    print('NBD_QUEUE',name,Path('/sys/block/nbd3/queue',name).read_text().strip(),flush=True)
base=Path('/mnt/magicbox-build/home/builder/openpli-oe-core')
for pattern in ('build/tmp/work-shared/gcc-10.3.0-r0/temp/log.do_fetch',
                'build/tmp/work/*/gcc-source-10.3.0/*/temp/log.do_fetch',
                'build/tmp/work/*/linux-libc-headers/*/temp/log.do_unpack'):
    for path in base.glob(pattern):
        print('TASK_LOG',str(path.relative_to(base)),flush=True)
        print('\n'.join(path.read_text(errors='replace').splitlines()[-10:]),flush=True)
PY
dmesg -T | grep -E 'nbd3|EXT4-fs.*nbd|I/O error|journal.*abort' | tail -n 5
