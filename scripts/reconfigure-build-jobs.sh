#!/bin/bash
# Ask this task's BitBake client to finish its current work and exit normally.
# The NBD tunnel, mounted filesystem and completed task cache stay in place.
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
if ! grep -q '^BB_NUMBER_THREADS = "1"$' "$root/home/builder/openpli-oe-core/site.conf" &&
   ! grep -q '^BB_NUMBER_THREADS = "1"$' "$root/home/builder/openpli-oe-core/build/conf/local.conf"; then
    echo 'The expected single-task configuration is absent; no signal sent' >&2
    exit 1
fi
python3 - <<'PY'
from pathlib import Path
import os,signal
expected=['python3','/home/builder/openpli-oe-core/bitbake/bin/bitbake','magicbox-image']
group='/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs'
matches=[]
for text in Path(group).read_text().split():
    try:
        if (Path('/proc')/text/'cmdline').read_bytes().rstrip(b'\0').decode().split('\0') == expected:
            matches.append(int(text))
    except FileNotFoundError:
        pass
if len(matches)!=1:
    raise RuntimeError('Expected exactly one verified Magic Box BitBake client')
os.kill(matches[0],signal.SIGINT)
print('Requested normal BitBake cancellation once; current tasks may finish before exit')
PY
