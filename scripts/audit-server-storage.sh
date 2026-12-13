#!/bin/bash
set -euo pipefail
lsblk -b -o NAME,TYPE,SIZE,FSTYPE,MOUNTPOINT
df -h / /mnt/magicbox-build
if command -v vgs >/dev/null; then vgs --units g -o vg_name,vg_size,vg_free; fi
if command -v pvs >/dev/null; then pvs --units g -o pv_name,pv_size,pv_free; fi
