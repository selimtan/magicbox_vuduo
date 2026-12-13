#!/bin/bash
set -euo pipefail
systemctl show magicbox-native-build -p ActiveState -p MainPID -p Result -p ExecMainStatus
findmnt -R /mnt/magicbox-build -o TARGET,SOURCE,FSTYPE,OPTIONS
lsblk -b -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINT /dev/nbd3
cat /sys/block/nbd3/size
dmesg -T | grep -E 'nbd3|EXT4-fs.*nbd|I/O error|journal.*abort' | tail -n 50
df -h / /mnt/magicbox-build
