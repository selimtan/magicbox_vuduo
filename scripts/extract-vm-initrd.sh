#!/bin/bash
set -euo pipefail
work=/home/magicbox-builder/vm-bootstrap
mkdir -p "$work"
if ! test -s "$work/base.raw"; then
    qemu-img convert -f qcow2 -O raw /mnt/h/vuduo/magicbox-os/downloads/ubuntu-20.04-minimal-cloudimg-amd64.img "$work/base.raw"
fi
python3 - "$work" <<'PY'
import pathlib, struct, sys
work = pathlib.Path(sys.argv[1])
with (work/'base.raw').open('rb') as source:
    source.seek(512)
    gpt = source.read(512)
    assert gpt[:8] == b'EFI PART'
    table, count, size = struct.unpack_from('<QII', gpt, 72)
    source.seek(table*512)
    entries = source.read(count*size)
    for i in range(count):
        entry = entries[i*size:(i+1)*size]
        start, end = struct.unpack_from('<QQ', entry, 32)
        if start and end-start > 1000000:
            print('Root partition sectors:', start, end)
            source.seek(start*512)
            with (work/'rootfs.raw').open('wb') as target:
                left = (end-start+1)*512
                while left:
                    chunk = source.read(min(left, 4*1024*1024))
                    if not chunk: raise EOFError()
                    if any(chunk): target.write(chunk)
                    else: target.seek(len(chunk), 1)
                    left -= len(chunk)
                target.truncate()
            break
    else: raise RuntimeError('Root partition not found')
PY
debugfs -R 'ls -l /boot' "$work/rootfs.raw"
debugfs -R 'ls -l /etc/cloud' "$work/rootfs.raw"
