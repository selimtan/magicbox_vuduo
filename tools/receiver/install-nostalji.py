"""Install a collected native build on the original Duo with verified rollback."""
import argparse
from datetime import datetime, timezone
from ftplib import error_perm
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import sys
import time
import urllib.request
import uuid
import xml.etree.ElementTree as ET

import device

ROOT = Path(__file__).resolve().parents[2]
BASELINE_CORE = "28db8ed3f17e87b96bd3c75a835b5e9b482cba1264cd1c103001300ae066d917"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def optional(path):
    try:
        return device.get(path)
    except error_perm as error:
        if str(error).startswith("550"):
            return None
        raise


def baseline_before_install(native):
    if not native:
        return BASELINE_CORE, None
    index = ROOT / 'private/nostalji-active-transaction.json'
    if not index.is_file():
        raise RuntimeError('No verified previous native installation is recorded')
    previous = json.loads(index.read_text())
    directory = Path(previous['directory']).resolve()
    if not directory.is_relative_to((ROOT / 'private').resolve()):
        raise RuntimeError('Previous native transaction escaped the private workspace')
    record = json.loads((directory / 'manifest.json').read_text())
    if (record.get('phase') != 'installed-home-ready' or record.get('host') != device.HOST
            or record.get('runtime') != 'cpp' or record.get('python_initialized') is not False):
        raise RuntimeError('Previous native installation is not verified for this receiver')
    cores = [row['sha256'] for row in record['rows'] if row['target'] == '/usr/bin/enigma2']
    expected=record.get('installed_core_sha256')
    if expected is None and len(cores)==1:expected=cores[0]
    if (len(cores)>1 or not isinstance(expected,str) or len(expected)!=64
            or any(c not in '0123456789abcdef' for c in expected)
            or cores and cores[0]!=expected):
        raise RuntimeError('Previous native core hash is invalid')
    return expected, previous


def volume_state():
    if device.native_available():
        state=device.native_request();return state['volume'],state['muted']
    value=ET.fromstring(urllib.request.urlopen('http://'+device.HOST+'/web/vol',timeout=8).read())
    return int(value.findtext('e2current')),value.findtext('e2ismuted')=='True'


def restore_volume(initial):
    if device.native_available():device.native_request('volume',level=initial[0],muted=initial[1])
    else:
        volume,muted=volume_state()
        if volume!=initial[0]:urllib.request.urlopen('http://'+device.HOST+'/web/vol?set=set'+str(initial[0]),timeout=8).read()
        if muted!=initial[1]:urllib.request.urlopen('http://'+device.HOST+'/web/vol?set=mute',timeout=8).read()
    if volume_state()!=initial:raise RuntimeError('Original volume/mute state could not be restored')


def control(source, timeout=25):
    output = device.script(source, timeout=timeout)
    rows = [line.split("=", 1)[1] for line in output.splitlines() if line.startswith("NOSTALJI_RESULT=")]
    if len(rows) != 1:
        raise RuntimeError("Receiver control did not complete: " + output[-1200:])
    return json.loads(rows[0])


def idle_receiver():
    if device.native_available():
        state=device.native_request()
        if state.get('recordings') or state.get('recording_due_soon') or state.get('critical_operation') or state.get('timeshift_enabled') or state.get('game_active'):
            raise RuntimeError('Recording or critical operation in progress; leave the receiver running')
    else:
        timers=ET.fromstring(urllib.request.urlopen('http://'+device.HOST+'/web/timerlist',timeout=10).read())
        now=time.time()
        for timer in timers.findall('.//e2timer'):
            if timer.findtext('e2disabled')=='1' or timer.findtext('e2justplay')=='1':continue
            begin=int(timer.findtext('e2timebegin') or '0');end=int(timer.findtext('e2timeend') or '0')
            if timer.findtext('e2state')=='2' or begin<=now+600 and end>now:raise RuntimeError('Recording active or due within ten minutes; leave the receiver running')
    control(device.identity_source()+'''import json
for p in Path('/proc').glob('[0-9]*/comm'):
    try:
        if p.read_text().strip()!='enigma2':continue
        assert b'MAGICBOX_MEDIA_DIAGNOSTIC=' not in (p.parent/'environ').read_bytes(), 'Finish the owned diagnostic GUI before managed installation'
        for fd in (p.parent/'fd').iterdir():
            try:target=str(fd.resolve())
            except OSError:continue
            assert '/timeshift' not in target.lower(), 'Active timeshift; do not restart'
    except FileNotFoundError:pass
print('NOSTALJI_RESULT='+json.dumps({'identity_verified':True,'timeshift_files_open':False}))
''')


def stop_gui():
    device.shell("init 4")
    deadline = time.monotonic() + 40
    while time.monotonic() < deadline:
        result = control("import subprocess,json\nprint('NOSTALJI_RESULT='+json.dumps({'stopped':subprocess.run(['pidof','enigma2'],stdout=subprocess.PIPE).returncode!=0}))")
        if result["stopped"]:
            return
        time.sleep(.5)
    raise RuntimeError("GUI did not stop")


def install(built):
    os.umask(0o077)
    collection = json.loads((built / "collection.json").read_text())
    if collection.get("runtime") != "cpp" or collection.get("python_bridge") is not False:
        raise RuntimeError("The user requires a C++ application with no Python bridge; hybrid artifacts cannot be installed")
    core=(built/'enigma2').read_bytes()
    retained_core = collection.get('retained_native_core_sha256')
    if (not collection.get('target_abi_verified') or not collection.get('native_entry_verified')
            or (not collection.get('package_payload_verified') and not retained_core)
            or collection.get('python_startup_enabled') is not False or collection.get('swig_module_built') is not False
            or digest(core)!=collection['sha256']):raise RuntimeError('Collected native core checks failed')
    for row in collection["files"]:
        if row.get('deleted'):
            if (ROOT/'enigma2'/row['path']).exists():raise RuntimeError('Deleted native source returned: '+row['path'])
            continue
        if digest((ROOT / "enigma2" / row["path"]).read_bytes()) != row["sha256"]:
            raise RuntimeError("Source changed after compilation: " + row["path"])
    for row in collection["layer_files"]:
        if digest((ROOT / row["path"]).read_bytes()) != row["sha256"]:
            raise RuntimeError("Layer changed after collection: " + row["path"])
    idle_receiver()
    native_before = device.native_available()
    expected_baseline, previous_transaction = baseline_before_install(native_before)
    if retained_core and (not native_before or retained_core != expected_baseline or retained_core != collection['sha256']):
        raise RuntimeError('Retained native core differs from the verified receiver installation')
    payloads=[('/usr/bin/enigma2',core,0o755)]
    branding=collection.get('branding_payloads',[])
    expected_branding={'/usr/share/enigma2/radio.mvi','/usr/share/enigma2/magicbox-radio.svg',
        '/usr/share/enigma2/skin_default/icons/magicbox-logo.png','/usr/share/enigma2/skin_default/icons/magicbox-logo.svg',
        '/usr/share/enigma2/skin_default/screensaverpicture.png','/usr/share/enigma2/skin_default/picon_default.png',
        '/usr/share/enigma2/skin_default/magicbox-picon.svg',
        '/usr/share/enigma2/skin_default/overscan1280x720.png','/usr/share/enigma2/skin_default/overscan1920x1080.png',
        '/usr/share/enigma2/skin_default/magicbox-overscan.svg',
        '/usr/share/enigma2/po/en/LC_MESSAGES/enigma2.mo','/usr/share/enigma2/po/tr/LC_MESSAGES/enigma2.mo',
        '/etc/magicbox-release','/usr/lib/enigma.info','/etc/issue','/etc/issue.net','/usr/lib/os-release','/etc/os-release'}
    if {row['target'] for row in branding}!=expected_branding or len(branding)!=len(expected_branding):
        raise RuntimeError('The complete packaged Magic Box OS identity is required')
    for row in branding:
        data=(built/row['filename']).read_bytes()
        if digest(data)!=row['sha256']:raise RuntimeError('Packaged identity hash differs')
        payloads.append((row['target'],data,row['mode']))
    payloads.append(("/usr/share/enigma2/menu.xml", (ROOT / "enigma2/data/menu.xml").read_bytes(), 0o644))
    for width in (150, 160, 170, 180, 190, 210, 230, 240):
        name = "tab-selected-" + str(width) + ".svg"
        payloads.append(("/usr/share/enigma2/magicbox/assets/" + name,
                         (ROOT / "meta-magicbox/recipes-openpli/enigma2/files/magicbox/assets" / name).read_bytes(), 0o644))
    payloads.append(("/usr/share/enigma2/magicbox/games.json",
                     (ROOT / "meta-magicbox/recipes-openpli/enigma2/files/magicbox/games.json").read_bytes(), 0o644))
    payloads.append(("/usr/share/enigma2/Scanlines75Dx4_j4.png",
                     (ROOT / "enigma2/data/Scanlines75Dx4_j4.png").read_bytes(), 0o644))
    payloads.append(('/usr/share/magicbox/games/startpoints.tsv',(ROOT/'games/computers/startpoints.tsv').read_bytes(),0o644))
    games=collection.get('game_payloads',[])
    expected_games={'/usr/bin/magicbox-game'}|{
        '/usr/lib/magicbox/games/magicbox-game-'+core for core in ('cps1','cps2','cps3','neogeo','amiga','c64','sega','atari')}|{'/usr/lib/magicbox/games/c64_libretro.so','/usr/share/licenses/magicbox-fba-atari/license.txt','/usr/share/licenses/magicbox-fba-atari/magicbox-fbneo-license.txt'}|{'/lib/modules/3.9.6/extra/magicbox_present.ko','/lib/modules/3.9.6/extra/magicbox_xpad.ko','/etc/modules-load.d/magicbox-gamepads.conf'}
    if {row['target'] for row in games}!=expected_games or len(games)!=len(expected_games):
        raise RuntimeError('All native game engines, runtimes and device drivers are required')
    if collection.get('amiga_engine_linked_into_host') is not True:
        raise RuntimeError('The native Amiga engine must be built into its game host')
    for row in games:
        data=(built/row['filename']).read_bytes()
        if digest(data)!=row['sha256']:raise RuntimeError('Games package hash differs')
        payloads.append((row['target'],data,row.get('mode',0o755)))
    if not native_before:
        handoff = json.loads((ROOT / "handoff/HANDOFF_STATE.json").read_text())
        account = device.get(handoff["nostalji_device_stage"]["stage"])
        if digest(account) != handoff["nostalji_device_stage"]["sha256"]:
            raise RuntimeError("Incoming private account changed")
        payloads.append(("/etc/enigma2/magicbox-nostalji/account.json", account, 0o600))
    idle_receiver()
    if digest(device.get("/usr/bin/enigma2")) != expected_baseline:
        raise RuntimeError("Receiver core differs from the inspected baseline")
    protected_paths = ("/etc/enigma2/magicbox-iptv/account.json", "/etc/enigma2/magicbox-favorites/favorites.json", "/etc/fstab")
    if native_before:
        protected_paths += ('/etc/enigma2/magicbox-nostalji/account.json',)
    protected = {path: optional(path) for path in protected_paths}
    settings = device.get("/etc/enigma2/settings")
    initial_volume = volume_state()
    nas = [line for line in settings.splitlines() if line.startswith(b"config.EMC.movie_homepath=")]
    nonce = uuid.uuid4().hex
    out = ROOT / "private" / ("nostalji-live-" + datetime.now().strftime("%Y%m%d-%H%M%S"))
    out.mkdir(mode=0o700)
    (out / "settings.before").write_bytes(settings)
    if native_before:
        (out / 'native-service.before.json').write_text(json.dumps(device.native_request(), indent=2)+'\n')
    else:
        (out / "current-service.before.xml").write_bytes(
            urllib.request.urlopen("http://" + device.HOST + "/web/getcurrent", timeout=8).read())
    rows = []
    unchanged = []
    record = dict(phase="preparing", host=device.HOST, source_build=str(built / "collection.json"),
                  started_at=datetime.now(timezone.utc).isoformat(), rows=rows,
                  inspected_baseline_core_sha256=expected_baseline, previous_transaction=previous_transaction,
                  full_image_rebuilt=False, unchanged_payloads=unchanged,installed_core_sha256=collection['sha256'],
                  protected_files={p:digest(v) if v is not None else None for p,v in protected.items()})
    def save():
        (out / "manifest.json").write_text(json.dumps(record, indent=2) + "\n")
    save()
    (ROOT / "private/nostalji-active-transaction.json").write_text(json.dumps(dict(directory=str(out)), indent=2) + "\n")
    committed = False
    restart_needed = False
    try:
        control('''from pathlib import Path
import json
for name in ('/usr/lib/magicbox','/usr/lib/magicbox/games','/lib/modules/3.9.6/extra','/etc/modules-load.d','/usr/share/licenses','/usr/share/licenses/magicbox-fba-atari'):
    path=Path(name)
    assert not path.is_symlink()
    path.mkdir(mode=0o755,exist_ok=True)
print('NOSTALJI_RESULT='+json.dumps({'games_directories_ready':True}))
''')
        for index, (target, data, mode) in enumerate(payloads):
            old = optional(target)
            if old is not None and digest(old) == digest(data):
                unchanged.append(dict(target=target,sha256=digest(data)));save();continue
            if retained_core and target == '/usr/bin/enigma2':
                raise RuntimeError('Retained native core changed during deployment')
            backup = str(index) + "-" + Path(target).name + ".before"
            if old is not None:
                (out / backup).write_bytes(old)
            stage = target + ".nostalji-" + nonce
            row = dict(target=target, stage=stage, sha256=digest(data), old_sha256=digest(old) if old is not None else None,
                       backup=backup, mode=mode)
            rows.append(row); save()
            device.put(stage, data)
        if not rows:
            status=device.native_request()
            if status.get('python_initialized') is not False:raise RuntimeError('Native GUI check failed')
            record.update(phase='installed-home-ready',runtime='cpp',python_bridge=False,python_initialized=False,
                          unchanged_deployment=True,gui_ready_at=datetime.now(timezone.utc).isoformat());save()
            print('NATIVE_PAYLOADS_ALREADY_INSTALLED',flush=True);return
        # Public code rollback survives GUI restarts and power loss on the existing disk.
        # Private account backups remain only in this computer's protected directory.
        remote_backup = "/media/hdd/magicbox-nostalji-" + nonce
        result = control('''import hashlib,json,os,pathlib,shutil,stat,gzip
rows=json.loads(%r)
base=pathlib.Path('/media/hdd');backup=pathlib.Path(%r)
mounts=[x.split() for x in pathlib.Path('/proc/mounts').read_text().splitlines() if x.split()[1]==str(base)]
rollback_eligible={
    '/usr/lib/magicbox/games/magicbox-game-cps2',
    '/usr/lib/magicbox/games/magicbox-game-sega',
}
engine_only=(len(rows)==1 and rows[0]['target'] in rollback_eligible and rows[0]['old_sha256'] is not None)
hdd_valid=(len(mounts)==1 and 'rw' in mounts[0][3].split(',') and not base.is_symlink())
assert hdd_valid or engine_only,'HDD rollback storage must have one writable mount'
if not hdd_valid:
    base=pathlib.Path('/usr/lib/magicbox');backup=base/backup.name
assert not base.is_symlink() and not backup.exists()
space=os.statvfs(str(base))
backups={i:gzip.compress(pathlib.Path(row['target']).read_bytes(),compresslevel=6) for i,row in enumerate(rows) if row['old_sha256'] is not None and not row['target'].startswith('/etc/')}
required=sum(map(len,backups.values()))
if space.f_bavail*space.f_frsize<=required+1024*1024 and engine_only:
    # A single engine update can keep the same durable rollback on internal
    # storage while preserving the full disk headroom requirement.
    base=pathlib.Path('/usr/lib/magicbox');backup=base/backup.name
    space=os.statvfs(str(base))
if base==pathlib.Path('/usr/lib/magicbox'):
    assert not base.is_symlink() and base.stat().st_dev==pathlib.Path('/').stat().st_dev,'Rollback storage must be the persistent root filesystem'
assert not backup.exists()
assert space.f_bavail*space.f_frsize>required+1024*1024,'Insufficient disk space for compressed public rollback and 1 MiB headroom'
backup.mkdir(mode=0o700)
for index,row in enumerate(rows):
    target=pathlib.Path(row['target']);stage=pathlib.Path(row['stage'])
    assert not target.is_symlink() and not stage.is_symlink()
    assert (hashlib.sha256(target.read_bytes()).hexdigest() if target.exists() else None)==row['old_sha256']
    assert hashlib.sha256(stage.read_bytes()).hexdigest()==row['sha256']
    row['old_mode']=stat.S_IMODE(target.stat().st_mode) if target.exists() else None
    os.chmod(str(stage),row['mode'])
    if target.exists() and not row['target'].startswith('/etc/'):
        copy=backup/(str(index)+'-'+target.name+'.gz')
        copy.write_bytes(backups[index])
        assert hashlib.sha256(gzip.decompress(copy.read_bytes())).hexdigest()==row['old_sha256']
root=os.statvfs('/');assert root.f_bavail*root.f_frsize>512*1024
assert stat.S_IMODE(pathlib.Path('/etc/enigma2/magicbox-nostalji').stat().st_mode)==0o700
import subprocess
core=next((row['stage'] for row in rows if row['target']=='/usr/bin/enigma2'),'/usr/bin/enigma2')
environment=dict(os.environ,LD_TRACE_LOADED_OBJECTS='1',LD_WARN='1',LD_BIND_NOW='1')
probe=subprocess.run([core],env=environment,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=15)
assert probe.returncode==0 and 'not found' not in probe.stdout and 'undefined symbol' not in probe.stdout,'The staged core has unresolved receiver library dependencies'
staged={row['target']:row['stage'] for row in rows}
frontend=staged.get('/usr/bin/magicbox-game','/usr/bin/magicbox-game')
probe=subprocess.run([frontend],env=environment,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=15)
assert probe.returncode==0 and 'not found' not in probe.stdout and 'undefined symbol' not in probe.stdout,'The game frontend has unresolved receiver library dependencies'
for name in ('cps1','cps2','cps3','neogeo','amiga','c64','sega','atari'):
    target='/usr/lib/magicbox/games/magicbox-game-'+name
    probe=subprocess.run([staged.get(target,target)],env=environment,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=15)
    assert probe.returncode==0 and 'not found' not in probe.stdout and 'undefined symbol' not in probe.stdout,'Native game engine dependencies are unresolved'
assert hashlib.sha256(pathlib.Path('/lib/modules/3.9.6/extra/dvb-bcm7335.ko').read_bytes()).hexdigest()=='157bc164e2a55f5657d15978d0093898606786734315970b02c6fe526fb430d4'
assert not pathlib.Path('/sys/module/magicbox_present').exists(),'Close the owned presenter before installing'
print('NOSTALJI_RESULT='+json.dumps({'rows':rows,'remote_backup':str(backup),'receiver_loader_verified':True}))
''' % (json.dumps(rows), remote_backup), timeout=180)
        rows[:] = result["rows"]
        record.update(phase="staged", remote_public_code_backup=result["remote_backup"], receiver_loader_verified=result['receiver_loader_verified'],remote_backup_compression='gzip'); save()
        idle_receiver()
        print("NOSTALJI_PAYLOADS_HASH_VERIFIED", flush=True)
        restart_needed = True
        stop_gui()
        # Mark before commit so a lost control connection also triggers rollback.
        committed = True
        control('''import pathlib,hashlib,os,subprocess,json
assert subprocess.run(['pidof','enigma2'],stdout=subprocess.PIPE).returncode!=0
rows=json.loads(%r)
for row in rows:
    p=pathlib.Path(row['target']);s=pathlib.Path(row['stage'])
    assert (hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else None)==row['old_sha256']
    assert hashlib.sha256(s.read_bytes()).hexdigest()==row['sha256']
for row in rows:os.replace(row['stage'],row['target'])
subprocess.run(['depmod','-a'],check=True)
os.sync()
print('NOSTALJI_RESULT='+json.dumps({'committed':True}))
''' % json.dumps(rows))
        record["phase"] = "committed"; save()
        device.shell("init 3")
        deadline=time.monotonic()+150
        while time.monotonic()<deadline:
            try:
                status=device.native_request(timeout=3)
                if status.get('paint_count',0)>0 and not status.get('loading'):break
            except Exception:pass
            time.sleep(1)
        else:raise RuntimeError('Native C++ GUI did not become ready without a Python interpreter')
        for row in rows:
            if digest(device.get(row["target"])) != row["sha256"]:
                raise RuntimeError("Installed payload hash differs")
        for row in unchanged:
            if digest(device.get(row['target'])) != row['sha256']:
                raise RuntimeError('An unchanged payload differs after installation')
        for path, old in protected.items():
            if optional(path) != old:
                raise RuntimeError("Protected receiver state changed")
        after = device.get("/etc/enigma2/settings")
        if [line for line in after.splitlines() if line.startswith(b"config.EMC.movie_homepath=")] != nas:
            raise RuntimeError("Media location changed")
        restore_volume(initial_volume)
        record.update(phase="installed-home-ready", protected_settings_unchanged=True,
                      runtime="cpp", python_bridge=False, python_initialized=False,
                      initial_volume_and_mute_restored=True,
                      gui_ready_at=datetime.now(timezone.utc).isoformat()); save()
        print("NOSTALJI_INSTALLED_NATIVE_HOME_READY", flush=True)
    except Exception:
        record["phase"] = "rollback-required" if committed else "staging-failed"; save()
        if committed:
            stop_gui()
            for row in rows:
                if row["old_sha256"] is not None:
                    data = (out / row["backup"]).read_bytes()
                    if digest(data) != row["old_sha256"]:
                        raise RuntimeError("Rollback backup hash differs")
                    device.put(row["stage"], data)
            control('''import hashlib,json,os,pathlib,subprocess
assert subprocess.run(['pidof','enigma2'],stdout=subprocess.PIPE).returncode!=0
rows=json.loads(%r)
for row in rows:
    if row['old_sha256'] is not None:
        p=pathlib.Path(row['stage'])
        assert hashlib.sha256(p.read_bytes()).hexdigest()==row['old_sha256']
        os.chmod(str(p),row['old_mode'])
for row in rows:
    if row['old_sha256'] is not None:os.replace(row['stage'],row['target'])
    else:
        p=pathlib.Path(row['target'])
        if p.exists():p.unlink()
base=pathlib.Path('/tmp/magicbox-native-control')
if base.is_dir() and not base.is_symlink():
    for name in ('runtime.json','request.json','result.json','update.conf'):
        p=base/name
        if p.is_file() and not p.is_symlink():p.unlink()
    try:base.rmdir()
    except OSError:pass
os.sync()
print('NOSTALJI_RESULT='+json.dumps({'rolled_back':True}))
''' % json.dumps(rows))
            record["phase"] = "rolled-back"; save()
        raise
    finally:
        if previous_transaction is not None and record['phase'] in ('staging-failed', 'rolled-back'):
            (ROOT / 'private/nostalji-active-transaction.json').write_text(json.dumps(previous_transaction, indent=2)+'\n')
        if restart_needed:
            device.shell("init 3")
        for row in rows if record["phase"] != "rollback-required" else []:
            try:
                with device.ftp() as client:
                    client.delete(row["stage"])
            except error_perm as error:
                if not str(error).startswith("550"):
                    raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-directory", type=Path)
    args = parser.parse_args()
    built = args.build_directory or Path(json.loads((ROOT / "private/nostalji-active-build.json").read_text())["output"])
    install(built)
