"""Exercise the real restore store in disposable directories; no device access."""
import errno
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import stat
import tempfile
from unittest import mock

spec = importlib.util.spec_from_file_location('private_store', Path(__file__).with_name('receiver-migrate-private.py'))
store = importlib.util.module_from_spec(spec)
spec.loader.exec_module(store)
sources = {'account': json.dumps({'url': 'http://fixture.invalid', 'username': 'fixture-user',
                                  'password': 'fixture-password', 'output': 'ts'}).encode(),
           'favorites': json.dumps({'entries': [{'key': 'tv:fixture', 'group': 'tv'}]}).encode()}

with tempfile.TemporaryDirectory(prefix='magicbox-migrate-store-') as temporary:
    folder = Path(temporary)
    root = folder/'config'; root.mkdir()
    settings = root/'settings'; settings.write_text('KEEP NATIVE GLOBAL SETTINGS\n')
    assert store.plan(root, sources) == {'account': 'restore', 'favorites': 'restore'}
    assert store.restore(root, sources) == {'account': 'restored', 'favorites': 'restored'}
    for label, payload in sources.items():
        target = root/store.TARGETS[label]
        assert target.read_bytes() == payload
        assert stat.S_IMODE(target.stat().st_mode) == 0o600
        assert stat.S_IMODE(target.parent.stat().st_mode) == 0o700
    assert store.restore(root, sources) == {'account': 'unchanged', 'favorites': 'unchanged'}
    account = root/store.TARGETS['account']; account.write_bytes(b'{"newer":"preserve me"}')
    try:
        store.restore(root, sources)
        raise AssertionError('A conflicting newer account was overwritten')
    except ValueError:
        pass
    assert account.read_bytes() == b'{"newer":"preserve me"}'
    assert (root/store.TARGETS['favorites']).read_bytes() == sources['favorites']
    assert settings.read_text() == 'KEEP NATIVE GLOBAL SETTINGS\n'

    attacked = folder/'symlink-config'; attacked.mkdir()
    outside = folder/'outside'; outside.mkdir(); sentinel = outside/'account.json'; sentinel.write_bytes(b'untouched')
    (attacked/'magicbox-iptv').symlink_to(outside, target_is_directory=True)
    try:
        store.restore(attacked, sources)
        raise AssertionError('A symlink parent was followed')
    except ValueError:
        pass
    assert sentinel.read_bytes() == b'untouched'

    failed = folder/'failed-config'; failed.mkdir()
    original_link = os.link
    calls = 0
    def fail_second(source, target):
        global calls
        calls += 1
        if calls == 2:
            raise OSError(errno.ENOSPC, 'injected second-file commit failure')
        return original_link(source, target)
    with mock.patch.object(store.os, 'link', side_effect=fail_second):
        try:
            store.restore(failed, sources)
            raise AssertionError('Injected partial commit was accepted')
        except OSError as error:
            assert error.errno == errno.ENOSPC
    assert all(not (failed/path).exists() for path in store.TARGETS.values())
    assert not list(failed.rglob('.magicbox-restore-*'))

    incoming = folder/'incoming'; incoming.mkdir()
    manifest = {}
    for label, payload in sources.items():
        (incoming/(label+'.json')).write_bytes(payload)
        manifest[label] = {'file': label+'.json', 'sha256': hashlib.sha256(payload).hexdigest()}
    assert store.load_sources(incoming, manifest) == sources
    (incoming/'account.json').write_bytes(b'tampered')
    try:
        store.load_sources(incoming, manifest)
        raise AssertionError('A changed private transfer passed its hash check')
    except ValueError:
        pass

    prefs = folder/'preferences-config'; prefs.mkdir()
    native = (b'config.av.videomode.DVI=720p\nconfig.audio.volume=25\n'
              b'config.misc.firstrun=false\nconfig.skin.primary_skin=magicbox/skin.xml\n'
              b'config.plugins.updater.url=https://fixture.invalid/native\n')
    old = (b'config.av.videomode.DVI=1080i\nconfig.audio.volume=40\n'
           b'config.Nims.0.configMode=simple\nconfig.timezone.val=Europe/Istanbul\n'
           b'config.misc.firstrun=true\nconfig.skin.primary_skin=old-plugin/skin.xml\n'
           b'config.plugins.updater.url=https://fixture.invalid/legacy\n')
    selected = store.selected_preferences(old)
    assert selected.count(b'\n') == 4
    assert b'firstrun' not in selected and b'updater' not in selected and b'skin' not in selected
    destination = prefs/'settings'; destination.write_bytes(native)
    assert store.restore_preferences(prefs, selected, inspect=True) == 'restore'
    assert destination.read_bytes() == native
    assert store.restore_preferences(prefs, selected) == 'restored'
    restored = destination.read_bytes()
    assert b'config.av.videomode.DVI=1080i\n' in restored
    assert b'config.audio.volume=40\n' in restored
    assert b'config.Nims.0.configMode=simple\n' in restored
    for line in native.splitlines(keepends=True)[2:]:
        assert line in restored
    assert b'old-plugin' not in restored and b'/legacy' not in restored
    assert stat.S_IMODE(destination.stat().st_mode) == 0o600
    assert store.restore_preferences(prefs, selected) == 'unchanged'
    for bad in (old, b'config.av.mode=a\nconfig.av.mode=b\n', b'config.av.mode=\x00\n'):
        try:
            store.restore_preferences(prefs, bad)
            raise AssertionError('An unfiltered/duplicate/invalid preference payload was accepted')
        except ValueError:
            pass
        assert destination.read_bytes() == restored

    destination.write_bytes(native)
    with mock.patch.object(store.os, 'replace', side_effect=OSError(errno.ENOSPC, 'injected preference commit failure')):
        try:
            store.restore_preferences(prefs, selected)
            raise AssertionError('A preference commit failure was accepted')
        except OSError as error:
            assert error.errno == errno.ENOSPC
    assert destination.read_bytes() == native
    assert not list(prefs.glob('.magicbox-preferences-*'))
    real_fsync = os.fsync
    def change_current(descriptor):
        destination.write_bytes(b'config.av.videomode.DVI=newer\n')
        return real_fsync(descriptor)
    with mock.patch.object(store.os, 'fsync', side_effect=change_current):
        try:
            store.restore_preferences(prefs, selected)
            raise AssertionError('Concurrently changed settings were overwritten')
        except ValueError:
            pass
    assert destination.read_bytes() == b'config.av.videomode.DVI=newer\n'
    assert not list(prefs.glob('.magicbox-preferences-*'))
    destination.unlink(); destination.symlink_to(sentinel)
    try:
        store.restore_preferences(prefs, selected)
        raise AssertionError('A settings symlink was followed')
    except ValueError:
        pass
    assert sentinel.read_bytes() == b'untouched'

print('PASS private migration: exact account/favorites, permissions, conflict/symlink guards, partial commit rollback, transfer hashes, selected AV/audio/tuner/timezone preferences, native-setting preservation and failed/concurrent preference writes')
