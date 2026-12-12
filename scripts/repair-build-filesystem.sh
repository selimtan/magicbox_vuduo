#!/bin/bash
# Check only the disconnected, task-owned Ubuntu build volume.
set -euo pipefail
tools=/opt/magicbox-native-build
device=/dev/nbd3
root=/mnt/magicbox-build
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = failed || test "$state" = inactive
test "$(cat "$tools/device")" = "$device"
test -z "$(findmnt -rn -S "${device}p1")"
test "$(blockdev --getsize64 "$device")" = 0
client=$(command -v nbd-client || echo "$tools/nbd/sbin/nbd-client")
"$client" -N magicbox -timeout 600 127.0.0.1 22026 "$device"
udevadm settle
test "$(blockdev --getsize64 "$device")" = 150323855360
test "$(blkid -s TYPE -o value "${device}p1")" = ext4
test -z "$(findmnt -rn -S "${device}p1")"
set +e
e2fsck -f -p "${device}p1" >"$tools/fsck-20261104.log" 2>&1
result=$?
set -e
cat "$tools/fsck-20261104.log"
test "$result" -le 1
"$client" -d "$device"
udevadm settle
test "$(blockdev --getsize64 "$device")" = 0
MAGICBOX_NBD_PORT=22026 bash "$tools/stage.sh" mount
test "$(findmnt -n -o SOURCE --target "$root")" = "${device}p1"
test "$(findmnt -n -o OPTIONS --target "$root" | tr ',' '\n' | head -n 1)" = rw
echo 'Task build filesystem checked and remounted through native OpenSSH with a 600-second NBD timeout'
