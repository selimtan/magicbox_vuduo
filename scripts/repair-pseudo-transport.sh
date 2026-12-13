#!/bin/bash
# Repair only the verified stalled Git transport; source revisions stay pinned.
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
chroot "$root" /usr/sbin/runuser -u builder -- timeout 25 git -c credential.helper= -c core.askpass=/bin/false ls-remote https://git.yoctoproject.org/pseudo refs/heads/oe-core
chroot "$root" /usr/sbin/runuser -u builder -- git config --global --replace-all url.https://git.yoctoproject.org/.insteadOf git://git.yoctoproject.org/
python3 - <<'PY'
from pathlib import Path
import os,signal,time
group='/system.slice/magicbox-native-build.service'
pids=Path('/sys/fs/cgroup'+group+'/cgroup.procs').read_text().split()
expected=['git','-c','core.fsyncobjectfiles=0','clone','--bare','--mirror',
          'git://git.yoctoproject.org/pseudo',
          '/home/builder/openpli-oe-core/sources/git2/git.yoctoproject.org.pseudo','--progress']
for text in pids:
    process=int(text)
    cmd=Path('/proc')/text/'cmdline'
    try:
        if cmd.read_bytes().rstrip(b'\0').decode().split('\0') != expected:
            continue
        status=(Path('/proc')/text/'stat').read_text().split()
        if time.clock_gettime(time.CLOCK_BOOTTIME)-int(status[21])/os.sysconf('SC_CLK_TCK') < 180:
            raise RuntimeError('The selected Git request is too recent to classify as stalled')
        time.sleep(2)
        latest=(Path('/proc')/text/'stat').read_text().split()
        if latest[13:15] != status[13:15] or latest[21] != status[21] or cmd.read_bytes().rstrip(b'\0').decode().split('\0') != expected:
            raise RuntimeError('The selected Git request made CPU progress or changed identity')
        # A failed upstream fetch is handled by BitBake's normal mirror/retry
        # path. Never signal BitBake, compilers or another project/process.
        os.kill(process,signal.SIGTERM)
        print('Ended only the confirmed idle git:// pseudo fetch; HTTPS rewrite is installed')
    except FileNotFoundError:
        pass
PY
