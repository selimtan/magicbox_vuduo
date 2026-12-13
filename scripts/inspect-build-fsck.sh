#!/bin/bash
set -euo pipefail
ps -eo pid,comm,args | awk '$2 == "e2fsck" && $0 ~ /\/dev\/nbd3p1/ {print}'
tail -n 15 /opt/magicbox-native-build/fsck-20261104.log
cat /sys/block/nbd3/stat
ss -ntp '( sport = :22026 )'
