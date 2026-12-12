#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
systemctl show magicbox-native-build -p ActiveState -p MainPID -p CPUQuotaPerSecUSec -p MemoryMax
for file in "$root/home/builder/openpli-oe-core/build/conf/local.conf" "$root/home/builder/openpli-oe-core/site.conf"; do
    if test -f "$file"; then
        grep -n -E 'BB_NUMBER_THREADS|PARALLEL_MAKE|include.*site|require.*site' "$file" || true
    fi
done
sha256sum "$root/home/builder/openpli-oe-core/meta-magicbox/recipes-openpli/enigma2/files/magicbox-native.patch"
python3 - <<'PY'
from pathlib import Path
group='/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs'
for pid in Path(group).read_text().split():
    try:
        args=(Path('/proc')/pid/'cmdline').read_bytes().rstrip(b'\0').decode().split('\0')
        if any(arg.endswith('/bitbake/bin/bitbake') or 'bitbake-server' in arg for arg in args):
            print('BUILD_CLIENT',pid,repr(args))
    except FileNotFoundError:
        pass
PY
