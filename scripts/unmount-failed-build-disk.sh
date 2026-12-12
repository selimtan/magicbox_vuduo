#!/bin/bash
# Detach only the stopped task filesystem before checking/changing its export.
set -euo pipefail
keep_fast=0
case "${1:-}" in
    '') ;;
    --keep-fast-connected) keep_fast=1 ;;
    *) echo 'Unexpected unmount mode'; exit 2 ;;
esac
root=/mnt/magicbox-build
tools=/opt/magicbox-native-build
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = failed || test "$state" = inactive
test "$(systemctl show magicbox-native-build -p MainPID --value)" = 0
group=/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs
test ! -f "$group" || test -z "$(cat "$group")"
test "$(cat "$tools/device")" = /dev/nbd3
test "$(readlink -m "$root")" = /mnt/magicbox-build
test ! -L "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
findmnt -R "$root" -o TARGET,SOURCE,FSTYPE,OPTIONS
fast_present=0
volume_bytes=0
if test -f "$root/home/builder/.magicbox-fast-tmp"; then
    fast_present=1
    volume_bytes=$(blockdev --getsize64 /dev/nbd2)
    case "$volume_bytes" in 12884901888|42949672960) ;; *) exit 1 ;; esac
    test "$(cat "$root/home/builder/.magicbox-fast-tmp")" = "$volume_bytes /dev/nbd2"
    test "$(blkid -s TYPE -o value /dev/nbd2)" = ext4
    test "$(blkid -s LABEL -o value /dev/nbd2)" = magicbox-tmp
    # The expanded disk includes newer writes in its C: overlay. Validate the
    # saved identity before detaching; neither layer may be replaced here.
    python3 - "$volume_bytes" "$(blkid -s UUID -o value /dev/nbd2)" <<'PY'
import json
from pathlib import Path
import sys
path = Path('/opt/magicbox-native-build/fast-volume.json')
assert not path.is_symlink()
data = json.loads(path.read_text())
assert data['device'] == '/dev/nbd2' and data['bytes'] == int(sys.argv[1])
assert data['copy_complete'] is True
assert data['tmp'] == '/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp'
assert data.get('filesystem_uuid', sys.argv[2]) == sys.argv[2]
assert data['bytes'] != 42949672960 or data['filesystem_uuid'] == sys.argv[2]
PY
    fast="$root/home/builder/openpli-oe-core/build/tmp"
    if mountpoint -q "$fast"; then
        test "$(findmnt -n -o SOURCE --target "$fast")" = /dev/nbd2
        umount "$fast"
    fi
fi
test "$keep_fast" = 0 || test "$fast_present" = 1
for target in "$root/run" "$root/dev/shm" "$root/dev/pts" "$root/dev" "$root/sys" "$root/proc" "$root"; do
    if mountpoint -q "$target"; then umount "$target"; fi
done
test -z "$(findmnt -rn -S /dev/nbd3p1)"
client=$(command -v nbd-client || echo "$tools/nbd/sbin/nbd-client")
if test "$fast_present" = 1 && test "$keep_fast" = 0; then
    test -z "$(findmnt -rn -S /dev/nbd2)"
    "$client" -d /dev/nbd2
    test "$(blockdev --getsize64 /dev/nbd2)" = 0
fi
"$client" -d /dev/nbd3
udevadm settle
test "$(blockdev --getsize64 /dev/nbd3)" = 0
echo 'Task filesystem unmounted and nbd3 disconnected; the Windows image may now be checked'
if test "$keep_fast" = 1; then
    test "$(blockdev --getsize64 /dev/nbd2)" = "$volume_bytes"
    test -z "$(findmnt -rn -S /dev/nbd2)"
    echo 'nbd2 remains connected but unmounted. Keep its Windows fast NBD process and SSH tunnel alive.'
fi
