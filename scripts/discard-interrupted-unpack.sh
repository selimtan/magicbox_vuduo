#!/bin/bash
# Discard only generated, incomplete source trees excluded from the fast copy.
set -euo pipefail
python3 -u - <<'PY'
from pathlib import Path
import shutil
import subprocess

root=Path('/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp-hdd-20261104')
assert root.resolve()==root and not root.is_symlink()
assert subprocess.check_output(['systemctl','show','magicbox-native-build','-p','MainPID','--value'],text=True).strip()=='0'
group=Path('/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs')
assert not group.exists() or not group.read_text().strip()
assert subprocess.check_output(['findmnt','-n','-o','SOURCE','--target',str(root)],text=True).strip()=='/dev/nbd3p1'
targets=(('linux-libc-headers','work/mips32el-oe-linux/linux-libc-headers/5.10-r0/linux-5.10'),
         ('gcc-source','work-shared/gcc-10.3.0-r0/gcc-10.3.0'))
for label,relative in targets:
    target=root/relative
    if not target.exists():
        print(label+': unpack tree absent',flush=True)
        continue
    assert target.resolve()==target and not target.is_symlink() and target.is_dir()
    assert not target.is_mount() and target.stat().st_dev==root.stat().st_dev
    print(label+': discarding incomplete unpack tree',flush=True)
    shutil.rmtree(target)
    print(label+': done; download archive and recipe logs retained',flush=True)
PY
