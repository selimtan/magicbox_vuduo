#!/bin/bash
# Resume the existing cache in the local VM. No server compilation or disk copy.
set -euo pipefail
test "$(id -u)" = 0
test "$(findmnt -n -o SOURCE --target /)" = /dev/vda1
test "$(blkid -s UUID -o value /dev/vdb)" = 4fc4e73f-b60a-4382-885d-f05a5963c874
test "$(blkid -s LABEL -o value /dev/vdb)" = magicbox-tmp
test "$(blockdev --getsize64 /dev/vdb)" = 42949672960
state=$(systemctl show magicbox-local-build -p ActiveState --value)
case "$state" in inactive|failed) ;; *) echo 'Local build already active'; exit 1 ;; esac
test -z "$(pgrep -f '^bitbake-server ' || true)"
fast=/home/builder/openpli-oe-core/build/tmp
test -d "$fast" && test ! -L "$fast"
if ! mountpoint -q "$fast"; then
    test -z "$(findmnt -rn -S /dev/vdb)"
    mount -o noatime /dev/vdb "$fast"
fi
test "$(findmnt -n -o SOURCE --target "$fast")" = /dev/vdb
test -d "$fast/sysroots-components" && test -d "$fast/work"
test -s /home/builder/magicbox-layer.tar.gz
test -s /home/builder/vm-setup-build.sh
test "$(cat /home/builder/.magicbox-fast-tmp)" = '42949672960 /dev/nbd2'
# The marker describes the original cache identity. It is not a device to open.
systemctl reset-failed magicbox-local-build || true
systemd-run --unit=magicbox-local-build --uid=builder --property=MemoryMax=4608M --property=Nice=5 \
    /bin/bash -c 'set -e; cd /home/builder; mkdir -p magicbox-source; tar --no-same-owner -xzf magicbox-layer.tar.gz -C magicbox-source; exec env LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 MAGICBOX_DEPS_READY=1 MAGICBOX_BUILD_JOBS=4 MAGICBOX_BUILD_TARGET=enigma2 bash /home/builder/vm-setup-build.sh'
echo 'LOCAL_ENIGMA2_BUILD_STARTED: cache and compiler run entirely on this PC'
