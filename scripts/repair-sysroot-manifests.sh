#!/bin/bash
# Preserve evidence of the earlier disk interruption, then stage normal rebuilds.
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(systemctl show magicbox-native-build -p MainPID --value)" = 0
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = failed || test "$state" = inactive
group=/sys/fs/cgroup/system.slice/magicbox-native-build.service/cgroup.procs
test ! -f "$group" || test -z "$(cat "$group")"
python3 - <<'PY'
from pathlib import Path
from datetime import datetime,timezone
import hashlib,json,os,re,shutil
home=Path('/mnt/magicbox-build/home/builder')
tmp=home/'openpli-oe-core/build/tmp'
assert tmp.is_mount() and not tmp.is_symlink()
control=tmp/'sstate-control'
bad=control/'manifest-x86_64_mipsel-binutils-cross-mipsel.populate_sysroot'
assert bad.is_file() and not bad.is_symlink() and bad.read_bytes()==b''
component=tmp/'sysroots-components/x86_64/binutils-cross-mipsel'
assert component.is_dir() and not component.is_symlink()
assert (component/'usr/bin/mipsel-oe-linux/mipsel-oe-linux-as').is_file()
marker=home/'.magicbox-sysroot-repair'
assert not marker.exists()
backup=tmp/('magicbox-recovery-'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ'))
backup.mkdir(mode=0o700)
shutil.copyfile(bad,backup/bad.name)
work=tmp/'work/x86_64-linux/gcc-cross-mipsel/10.3.0-r0'
logs=backup/'gcc-task-logs';logs.mkdir()
for source in (work/'temp').iterdir():
    destination=logs/source.name
    if source.is_symlink(): destination.symlink_to(source.readlink())
    elif source.is_file(): shutil.copyfile(source,destination)
for relative in ('gcc/config.log','gcc/as','mipsel-oe-linux/libgcc/config.log'):
    source=work/'gcc-10.3.0/build.x86_64-linux.mipsel-oe-linux'/relative
    destination=backup/'gcc-configuration'/relative
    destination.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(source,destination)

# staging.bbclass creates a shared cleanup list and hardlinks it to consumers.
# Its data can be regenerated exactly from the intact authoritative MPFR list.
# Updating that inode also repairs existing cleanup hardlinks while no job runs.
mpfr=control/'manifest-x86_64-mpfr-native.populate_sysroot'
sources=mpfr.read_text().splitlines()
prefix='/home/builder/openpli-oe-core/build/tmp/sysroots-components/x86_64/mpfr-native/'
assert sources and all(line.startswith(prefix) for line in sources)
expected=''.join('recipe-sysroot-native/'+line[len(prefix):]+'\n' for line in sources).encode()
pool=tmp/'sysroots-components/manifests'
caches=[path for path in pool.glob('mpfr-native.*') if re.fullmatch(r'mpfr-native\.[0-9a-f]{64}',path.name)]
assert len(caches)==1 and caches[0].is_file() and not caches[0].is_symlink()
cache=caches[0]
assert cache.read_bytes()==b''
shutil.copyfile(cache,backup/cache.name)
with cache.open('r+b') as stream:
    stream.write(expected);stream.truncate();stream.flush();os.fsync(stream.fileno())
assert cache.read_bytes()==expected

for stale in pool.glob('binutils-cross-mipsel.*'):
    if not re.fullmatch(r'binutils-cross-mipsel\.[0-9a-f]{64}',stale.name): continue
    assert stale.is_file() and not stale.is_symlink() and stale.read_bytes()==b''
    shutil.copyfile(stale,backup/stale.name)
    stale.unlink()

# An empty authoritative binutils list cannot safely describe its old outputs.
# Move that component aside; BitBake cleansstate will recreate it and its list.
component.rename(backup/'binutils-component')
marker.write_text('binutils-cross-mipsel gcc-cross-mipsel\n')
os.chown(marker,1000,1000)
record={'created_at':datetime.now(timezone.utc).isoformat(),
        'cause':'empty binutils sysroot manifest after interrupted disk write',
        'mpfr_cleanup_manifest_repaired':True,'mpfr_cleanup_entries':len(sources),
        'mpfr_cleanup_sha256':hashlib.sha256(expected).hexdigest(),
        'rebuild_recipes':['binutils-cross-mipsel','gcc-cross-mipsel'],
        'source_archives_preserved':True,'rebuild_completed':False}
(backup/'repair.json').write_text(json.dumps(record,indent=2)+'\n')
print(json.dumps({'evidence':str(backup),'rebuild_recipes':record['rebuild_recipes'],
                  'mpfr_cleanup_entries':len(sources)}))
PY
