#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
systemctl show magicbox-native-build -p ActiveState -p MainPID -p Result
chroot "$root" /usr/sbin/runuser -u builder -- /usr/bin/python3 - <<'PY'
from pathlib import Path
root = Path('/home/builder/openpli-oe-core')
site = (root/'site.conf').read_text()
for line in site.splitlines():
    if line.startswith(('BB_NUMBER_THREADS', 'PARALLEL_MAKE', 'RM_WORK_EXCLUDE')):
        print('CONFIG', line)
control = root/'build/tmp/sstate-control'
for path in sorted(control.glob('index-*')):
    data = path.read_bytes()
    print('INDEX', path.name, len(data), 'bytes', len(data.splitlines()), 'lines')
    if path.name.startswith('index-machine-'):
        continue
    for number, line in enumerate(data.splitlines(), 1):
        if len(line.split()) != 3:
            print('NON_THREE_FIELD_LINE', number, repr(line[:240]))
source = root/'openembedded-core/meta/classes/sstate.bbclass'
lines = source.read_text().splitlines()
for index, line in enumerate(lines):
    if 'Invalid line' in line:
        print('SSTATE_SOURCE', '\n'.join('%s: %s' % (i+1, lines[i]) for i in range(max(0,index-20), min(len(lines),index+15))))
marker = Path('/home/builder/.magicbox-repair-cleanup')
print('RECIPE_CLEANUP_PENDING', marker.is_file())
PY
dmesg -T | grep -E 'nbd3|EXT4-fs.*nbd|I/O error|journal.*abort' | tail -n 10
