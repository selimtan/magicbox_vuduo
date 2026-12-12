#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(findmnt -n -o SOURCE --target "$root")" = /dev/nbd3p1
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = failed || test "$state" = inactive
chroot "$root" /usr/sbin/runuser -u builder -- /usr/bin/python3 - <<'PY'
from datetime import datetime
import hashlib
import os
from pathlib import Path
import tempfile

control = Path('/home/builder/openpli-oe-core/build/tmp/sstate-control')
path = control/'index-x86_64'
assert path.is_file() and not path.is_symlink()
data = path.read_bytes()
valid = []
invalid = []
for number, line in enumerate(data.splitlines(keepends=True), 1):
    fields = line.split()
    if len(fields) == 3 and b'\x00' not in line:
        assert all(field.startswith(b'/home/builder/openpli-oe-core/build/tmp/') for field in fields)
        assert not invalid, 'Refuse corruption before a later valid entry'
        valid.append(line)
    else:
        invalid.append((number, line))
assert len(valid) == 24 and len(invalid) == 1
assert set(invalid[0][1]) <= {0, 10}, 'Only the observed zero-filled final record may be removed'
for other in control.glob('index-*'):
    if other == path or other.name.startswith('index-machine-'):
        continue
    assert all(len(line.split()) == 3 and b'\x00' not in line for line in other.read_bytes().splitlines()), other.name
backup_dir = Path('/home/builder/.magicbox-recovery')
backup_dir.mkdir(mode=0o700, exist_ok=True)
backup = backup_dir/('sstate-index-x86_64-'+datetime.now().strftime('%Y%m%dT%H%M%S')+'.bin')
with backup.open('xb') as stream:
    stream.write(data)
    stream.flush()
    os.fsync(stream.fileno())
payload = b''.join(valid)
fd, temp = tempfile.mkstemp(prefix='.repair-', dir=str(control))
try:
    with os.fdopen(fd, 'wb') as stream:
        stream.write(payload)
        stream.flush()
        os.fsync(stream.fileno())
    os.chmod(temp, path.stat().st_mode & 0o777)
    os.replace(temp, path)
    directory = os.open(str(control), os.O_DIRECTORY | os.O_RDONLY)
    try:
        os.fsync(directory)
    finally:
        os.close(directory)
finally:
    if os.path.exists(temp):
        os.unlink(temp)
print('INDEX_REPAIRED', 'retained_records', len(valid), 'removed_zero_tail_bytes', sum(len(line) for _,line in invalid))
print('FORENSIC_BACKUP', str(backup), hashlib.sha256(data).hexdigest())
PY
