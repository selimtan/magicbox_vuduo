#!/bin/bash
# A fresh 12 GiB task volume or verified expanded volume. Preserve old TMPDIR.
set -euo pipefail
root=/mnt/magicbox-build
tmp="$root/home/builder/openpli-oe-core/build/tmp"
backup="$root/home/builder/openpli-oe-core/build/tmp-hdd-20261104"
device=/dev/nbd2
mountpoint -q "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
test "$(systemctl show magicbox-native-build -p MainPID --value)" = 0
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = inactive || test "$state" = failed
group=/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs
test ! -f "$group" || test -z "$(cat "$group")"
test "$(readlink -f "$tmp")" = "$tmp"
test ! -L "$tmp" && test ! -L "$backup"
command -v rsync >/dev/null
read -r copy_state volume_bytes expected_uuid < <(python3 - <<'PY'
import json
from pathlib import Path
path=Path('/opt/magicbox-native-build/fast-volume.json')
assert not path.is_symlink()
if not path.exists():
    print('new 12884901888 -')
else:
    data=json.loads(path.read_text())
    assert data['device']=='/dev/nbd2' and data['bytes'] in (12884901888,42949672960)
    assert data['tmp']=='/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp'
    assert data['old_tmp']=='/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp-hdd-20261104'
    assert data['bytes']!=42949672960 or data['copy_complete'] is True
    uuid=data.get('filesystem_uuid','-')
    assert data['bytes']!=42949672960 or uuid!='-'
    print(('complete' if data['copy_complete'] else 'partial')+' '+str(data['bytes'])+' '+uuid)
PY
)
if test "$(blockdev --getsize64 "$device")" = 0; then
    client=$(command -v nbd-client || echo /opt/magicbox-native-build/nbd/sbin/nbd-client)
    "$client" -N magicbox-fast-tmp -timeout 600 127.0.0.1 22028 "$device"
    udevadm settle
fi
test "$(blockdev --getsize64 "$device")" = "$volume_bytes"
if ! blkid -p -s TYPE -o value "$device"; then
    test ! -e /opt/magicbox-native-build/fast-volume.json
    test "$volume_bytes" = 12884901888
    python3 - <<'PY'
with open('/dev/nbd2','rb',buffering=0) as stream:
    assert stream.read(4096)==b'\0'*4096, 'The new task volume is not blank'
PY
    # Set this before filesystem activity, while the new queue is idle.
    printf '0\n' > /sys/block/nbd2/queue/wbt_lat_usec
    mkfs.ext4 -q -m 0 -L magicbox-tmp -E lazy_itable_init=0,lazy_journal_init=0 "$device"
fi
test "$(blkid -s TYPE -o value "$device")" = ext4
test "$(blkid -s LABEL -o value "$device")" = magicbox-tmp
if test "$expected_uuid" != -; then
    test "$(blkid -s UUID -o value "$device")" = "$expected_uuid"
fi
if ! mountpoint -q "$tmp"; then
    # The fast SSD export is idle before mounting; retain its selected policy
    # on reconnect, without changing the HDD root disk's read-latency policy.
    printf '0\n' > /sys/block/nbd2/queue/wbt_lat_usec
    if test ! -d "$backup"; then
        test -d "$tmp/work"
        mv -T -- "$tmp" "$backup"
        mkdir -m 0755 "$tmp"
    fi
    test -z "$(find "$tmp" -mindepth 1 -maxdepth 1 -print -quit)"
    mount -o nodev,nosuid "$device" "$tmp"
fi
test "$(findmnt -n -o SOURCE --target "$tmp")" = "$device"
test "$(stat -c %d "$tmp")" != "$(stat -c %d "$backup")"
chown --reference="$backup" "$tmp"
if test "$copy_state" = complete; then
    test "$(cat "$root/home/builder/.magicbox-fast-tmp")" = "$volume_bytes /dev/nbd2"
    echo 'Existing fast work volume restored; newer build outputs were preserved'
    exit 0
fi
python3 - <<'PY'
import json
from pathlib import Path
Path('/opt/magicbox-native-build/fast-volume.json').write_text(json.dumps({
    'device':'/dev/nbd2','bytes':12884901888,'port':22028,'export':'magicbox-fast-tmp',
    'tmp':'/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp',
    'old_tmp':'/mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp-hdd-20261104',
    'copy_complete':False})+'\n')
PY
# The two interrupted unpack areas are recreated from verified downloads.
# Their logs remain intact in the HDD backup; completed recipe outputs remain.
filters=(--exclude=/work/mips32el-oe-linux/linux-libc-headers/5.10-r0/ --exclude=/work-shared/gcc-10.3.0-r0/)
rsync -aH --numeric-ids --info=stats2 "${filters[@]}" "$backup/" "$tmp/"
verification=$(rsync -aHnc --numeric-ids --out-format='%i %n' "${filters[@]}" "$backup/" "$tmp/")
test -z "$verification"
chroot "$root" /usr/sbin/runuser -u builder -- /usr/bin/python3 - <<'PY'
from pathlib import Path
import os
home=Path('/home/builder')
assert os.stat(home/'openpli-oe-core/build/tmp').st_dev != os.stat(home).st_dev
(home/'.magicbox-fast-tmp').write_text('12884901888 /dev/nbd2\n')
(home/'.magicbox-repair-cleanup').write_text('linux-libc-headers gcc-source-10.3.0\n')
PY
python3 - <<'PY'
import json
from pathlib import Path
path=Path('/opt/magicbox-native-build/fast-volume.json')
data=json.loads(path.read_text());data['copy_complete']=True
path.write_text(json.dumps(data)+'\n')
PY
df -h "$root" "$tmp"
echo 'Fast work volume ready; old TMPDIR preserved and copied outputs verified'
