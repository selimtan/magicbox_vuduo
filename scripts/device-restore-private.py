"""Migrate private data and selected preferences after native image install.

Requires the frozen pre-flash configuration and the running native home.
The update/build server is never used. Conflicting account/favorite files are
preserved; selected receiver preferences are merged into native settings.
"""
import argparse
from datetime import datetime, timezone
from ftplib import error_perm
import hashlib
import importlib.util
import json
from pathlib import Path
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
import device


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT/'scripts'/filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def checked_json(output, prefix):
    rows = [line[len(prefix):] for line in output.splitlines() if line.startswith(prefix)]
    if len(rows) != 1:
        raise RuntimeError('The receiver did not return the expected private-migration result')
    return json.loads(rows[0])


def native_identity():
    source = """
import json,pathlib
def read(path):
    try:return pathlib.Path(path).read_text().strip()
    except OSError:return ''
print('MAGICBOX_NATIVE_ID='+json.dumps({'model':read('/proc/stb/info/vumodel'),
    'chipset':read('/proc/stb/info/chipset'),'release':read('/etc/magicbox-release')}))
"""
    result = checked_json(device.script(source), 'MAGICBOX_NATIVE_ID=')
    if result['model'] != 'duo' or result['chipset'] != '7335' or not result['release'].startswith('Magic Box OS 2.'):
        raise RuntimeError('Private migration requires the original Duo with the native Magic Box image')
    return result


def snapshot_sources(snapshot, store):
    snapshot = Path(snapshot).resolve()
    if not snapshot.is_relative_to((ROOT/'private').resolve()):
        raise ValueError('Use a task-private receiver snapshot')
    manifest = json.loads((snapshot/'manifest.json').read_text(encoding='utf-8'))
    entries = {entry['path']: entry for entry in manifest['files']}
    sources, transfer = {}, {}
    for label, relative in store.TARGETS.items():
        remote = '/etc/enigma2/'+relative
        if remote not in entries:
            continue
        path = snapshot/'files'/remote.lstrip('/')
        if path.is_symlink() or not path.resolve().is_relative_to(snapshot/'files') or path.stat().st_size > 2*1024*1024:
            raise ValueError('Invalid private snapshot member')
        payload = path.read_bytes()
        digest = hashlib.sha256(payload).hexdigest()
        if digest != entries[remote]['sha256'] or len(payload) != entries[remote]['bytes']:
            raise ValueError('The private snapshot differs from its saved manifest')
        store.validate(label, payload)
        sources[label] = payload
        transfer[label] = {'file': label+'.json', 'sha256': digest}
    if 'account' not in sources:
        raise ValueError('The snapshot has no verified IPTV account')
    return sources, transfer


def snapshot_preferences(snapshot, store):
    snapshot = Path(snapshot).resolve()
    if not snapshot.is_relative_to((ROOT/'private').resolve()):
        raise ValueError('Use a task-private receiver snapshot')
    manifest = json.loads((snapshot/'manifest.json').read_text(encoding='utf-8'))
    matches = [entry for entry in manifest['files'] if entry['path'] == '/etc/enigma2/settings']
    if len(matches) != 1:
        raise ValueError('The verified settings snapshot is absent or ambiguous')
    entry = matches[0]
    path = snapshot/'files/etc/enigma2/settings'
    if (path.is_symlink() or not path.resolve().is_relative_to(snapshot/'files') or
            not path.is_file() or path.stat().st_size > 2*1024*1024):
        raise ValueError('Invalid settings snapshot member')
    payload = path.read_bytes()
    if len(payload) != entry['bytes'] or hashlib.sha256(payload).hexdigest() != entry['sha256']:
        raise ValueError('Settings differ from the saved snapshot manifest')
    return store.selected_preferences(payload)


def wait_stopped():
    source = """
import pathlib
running=False
for path in pathlib.Path('/proc').glob('[0-9]*/comm'):
    try:running = running or path.read_text().strip()=='enigma2'
    except FileNotFoundError:pass
print('MAGICBOX_GUI_STOPPED='+('false' if running else 'true'))
"""
    deadline = time.monotonic()+20
    while time.monotonic() < deadline:
        if checked_json(device.script(source), 'MAGICBOX_GUI_STOPPED='):
            return
        time.sleep(0.5)
    raise RuntimeError('Enigma2 did not stop before private migration')


def restore(snapshot):
    store = module('receiver_private_store', 'receiver-migrate-private.py')
    backup = module('receiver_backup', 'device-backup.py')
    metrics = module('receiver_home_metrics', 'device-home-metrics.py')
    sources, transfer = snapshot_sources(snapshot, store)
    preferences = snapshot_preferences(snapshot, store)
    manifest = json.loads((Path(snapshot)/'manifest.json').read_text(encoding='utf-8'))
    if manifest.get('frozen_consistent_snapshot') is not True:
        raise ValueError('Private migration requires the frozen configuration from the full pre-flash backup')
    identity = native_identity()
    metrics.snapshot()  # A matching native nonce proves the new home is running.
    remote = '/tmp/magicbox-private-'+uuid.uuid4().hex
    backup.command('mkdir -m 700 '+remote)
    restart_required = False
    result = None
    try:
        for label, payload in sources.items():
            device.put(remote+'/'+label+'.json', payload)
        device.put(remote+'/restore.py', (ROOT/'scripts/receiver-migrate-private.py').read_bytes())
        device.put(remote+'/manifest.json', json.dumps(transfer).encode())
        device.put(remote+'/preferences.settings', preferences)
        command = ('python3 '+remote+'/restore.py --config '+remote+'/manifest.json'+
                   ' --preferences '+remote+'/preferences.settings --preferences-sha256 '+
                   hashlib.sha256(preferences).hexdigest())
        current = checked_json(device.shell(command+' --inspect'), 'MAGICBOX_PRIVATE_RESTORE=')
        if all(value == 'unchanged' for value in current.values()):
            result = current
        else:
            backup.no_recordings_due()
            restart_required = True
            backup.command('init 4')
            wait_stopped()
            result = checked_json(device.shell(command), 'MAGICBOX_PRIVATE_RESTORE=')
    finally:
        recovery_error = None
        if restart_required:
            try:
                backup.command('init 3')
                deadline = time.monotonic()+90
                while time.monotonic() < deadline:
                    try:
                        metrics.snapshot()
                        break
                    except (OSError, TimeoutError):
                        time.sleep(1)
                else:
                    raise RuntimeError('The native home did not return after private migration')
            except Exception as error:
                recovery_error = error
        # Only the known temporary task files are removed, without recursion.
        try:
            with device.ftp() as client:
                for name in ('account.json', 'favorites.json', 'restore.py', 'manifest.json', 'preferences.settings'):
                    try:
                        client.delete(remote+'/'+name)
                    except error_perm as error:
                        if not str(error).startswith('550'):
                            raise
                client.rmd(remote)
        finally:
            if recovery_error:
                raise RuntimeError('Private files were handled, but native GUI recovery needs attention') from recovery_error
    report = {'completed_at': datetime.now(timezone.utc).isoformat(), 'receiver': device.HOST,
              'release': identity['release'], 'files': result, 'gui_restarted': restart_required}
    output = Path(snapshot)/('native-private-migration-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'.json')
    output.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--snapshot', type=Path, required=True)
    args = parser.parse_args()
    restore(args.snapshot)
