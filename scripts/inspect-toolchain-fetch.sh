#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
systemctl show magicbox-native-build -p ActiveState -p CPUUsageNSec -p MemoryCurrent
python3 - <<'PY'
from pathlib import Path
group='/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs'
for text in Path(group).read_text().split():
    try:
        process=Path('/proc')/text
        args=(process/'cmdline').read_bytes().rstrip(b'\0').decode().split('\0')
        if any(arg.endswith('/bitbake/bin/bitbake') for arg in args):
            print('BUILD_CLIENT',text,repr(args))
            print('\n'.join(line for line in (process/'status').read_text().splitlines() if line.startswith(('SigIgn:','SigCgt:','SigBlk:','SigPnd:','ShdPnd:'))))
        elif args and (args[0].endswith('/git') or args[0]=='git'):
            print('FETCH_PROCESS',text,repr(args))
    except FileNotFoundError:
        pass
base=Path('/mnt/magicbox-build/home/builder/openpli-oe-core')
for path in base.glob('build/tmp/work/x86_64-linux/binutils-cross-mipsel/*/temp/log.do_fetch'):
    print('FETCH_LOG',path.name)
    print('\n'.join(path.read_text(errors='replace').splitlines()[-16:]))
for path in base.glob('sources/git2/*binutils*/objects/pack/*'):
    if path.is_file():
        print('PACK_BYTES',path.name,path.stat().st_size)
log=base/'build/bitbake-cookerdaemon.log'
if log.is_file():
    print('COOKER_LOG_TAIL')
    print('\n'.join(log.read_text(errors='replace').splitlines()[-18:]))
PY
