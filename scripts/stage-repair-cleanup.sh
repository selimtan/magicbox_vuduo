#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
test "$(findmnt -n -o OPTIONS --target "$root" | tr ',' '\n' | head -n 1)" = rw
chroot "$root" /usr/sbin/runuser -u builder -- /usr/bin/python3 - <<'PY'
from pathlib import Path
Path('/home/builder/.magicbox-repair-cleanup').write_text('libmpc-native linux-libc-headers gcc-source-10.3.0\n')
PY
echo 'Only the three failed recipe work areas are selected for cleanup at the next build start'
