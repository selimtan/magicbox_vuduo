#!/bin/bash
# Only this task's network build disk: keep all durability/flush behavior.
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
test "$(blockdev --getsize64 /dev/nbd3)" = 150323855360
test "$(findmnt -n -o OPTIONS --target "$root" | tr ',' '\n' | head -n 1)" = rw
test -d "$root/home/builder/openpli-oe-core/build/tmp"
python3 -u - "$@" <<'PY'
import json
from pathlib import Path
import sys
import time
queue=Path('/sys/block/nbd3/queue')
setting=queue/'wbt_lat_usec'
before=setting.read_text().strip()
assert before in ('2000','0'), 'Unexpected existing queue policy'
record=Path('/opt/magicbox-native-build/nbd-writeback-policy.json')
assert not record.is_symlink()
if not record.exists():
    with record.open('x') as output:
        json.dump({'device':'/dev/nbd3','previous_wbt_lat_usec':before,
                   'scheduler_unchanged':(queue/'scheduler').read_text().strip()},output)
        output.write('\n')
assert sys.argv[1:]==['--restore'], 'This HDD experiment is retired; only restoring the original policy is supported'
target='2000'
setting.write_text(target+'\n')
assert setting.read_text().strip()==target
print(json.dumps({'task_device':'/dev/nbd3','previous_wbt_lat_usec':before,
                  'current_wbt_lat_usec':int(target),'flush_and_cache_policy_changed':False}),flush=True)
stats=Path('/sys/block/nbd3/stat')
start=list(map(int,stats.read_text().split()))
started=time.monotonic()
time.sleep(30)
end=list(map(int,stats.read_text().split()))
seconds=time.monotonic()-started
print(json.dumps({'sample_seconds':round(seconds,3),
                  'read_mib':round((end[2]-start[2])*512/1048576,3),
                  'written_mib':round((end[6]-start[6])*512/1048576,3),
                  'write_mib_per_second':round((end[6]-start[6])*512/1048576/seconds,3),
                  'io_inflight':end[8]}),flush=True)
PY
