import hashlib
import json
import os
from pathlib import Path
import subprocess


INIT_SCRIPT = """#!/bin/sh
PATH=/sbin:/bin:/usr/sbin:/usr/bin
export PATH

mountpoint=/usr/lib/magicbox/.game-files
archive=/usr/lib/magicbox/game-files.sqfs

case "$1" in
    start)
        if grep -qs " $mountpoint squashfs " /proc/mounts; then
            exit 0
        fi
        modprobe squashfs || exit 1
        mount -t squashfs -o ro,loop "$archive" "$mountpoint"
        ;;
    stop)
        if grep -qs " $mountpoint squashfs " /proc/mounts; then
            umount "$mountpoint"
        fi
        ;;
    *)
        exit 2
        ;;
esac
"""


def pack(image_root, mksquashfs, manifest):
    """Store immutable Games files while preserving their installed paths."""
    root = Path(image_root)
    base = root / 'usr/lib/magicbox'
    games = base / 'games'
    mountpoint = base / '.game-files'
    archive = base / 'game-files.sqfs'
    assert games.is_dir() and not games.is_symlink()
    assert not mountpoint.exists() and not archive.exists()

    entries = {}
    for entry in sorted(games.rglob('*')):
        relative = str(entry.relative_to(games))
        if entry.is_symlink():
            entries[relative] = {'symlink': os.readlink(entry)}
        elif entry.is_file():
            entries[relative] = {
                'sha256': hashlib.sha256(entry.read_bytes()).hexdigest(),
                'bytes': entry.stat().st_size,
                'mode': entry.stat().st_mode & 0o7777,
            }
    assert entries and any('sha256' in value for value in entries.values())

    subprocess.run([
        mksquashfs, str(games), str(archive), '-comp', 'xz',
        '-b', '262144', '-no-exports', '-no-xattrs', '-all-root',
        '-processors', '3', '-no-progress',
    ], check=True)
    mountpoint.mkdir(mode=0o755)
    for relative, metadata in entries.items():
        if 'symlink' in metadata:
            continue
        entry = games / relative
        entry.unlink()
        entry.symlink_to(os.path.relpath(mountpoint / relative, entry.parent))

    init_script = root / 'etc/init.d/magicbox-game-files'
    init_script.write_text(INIT_SCRIPT)
    init_script.chmod(0o755)
    (root / 'etc/rcS.d/S50magicbox-game-files').symlink_to('../init.d/magicbox-game-files')
    Path(manifest).write_text(
        json.dumps(entries, indent=2) + '\n',
    )
