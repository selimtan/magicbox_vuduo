"""Restore verified private data and selected receiver preferences.

Temporary deployment helper. It has no network or GUI-control code. Account
conflicts are preserved; only AV, audio, tuner and timezone settings migrate.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile

TARGETS = {'account': 'magicbox-iptv/account.json', 'favorites': 'magicbox-favorites/favorites.json'}
PREFERENCE_PREFIXES = ('config.av.', 'config.audio.', 'config.Nims.', 'config.timezone.')


def selected_preferences(payload):
    if len(payload) > 2*1024*1024 or b'\0' in payload:
        raise ValueError('Invalid settings size or encoding')
    result = {}
    for line in payload.decode('utf-8').splitlines():
        key, separator, value = line.partition('=')
        if not separator or not key.startswith(PREFERENCE_PREFIXES):
            continue
        if not re.fullmatch(r'config\.[A-Za-z0-9_.]+', key) or key in result:
            raise ValueError('Invalid or duplicate selected preference')
        result[key] = value
    return ''.join(key+'='+result[key]+'\n' for key in sorted(result)).encode('utf-8')


def merge_preferences(current, selected):
    canonical = selected_preferences(selected)
    if canonical != selected:
        raise ValueError('Only canonical selected preferences can be restored')
    if len(current) > 2*1024*1024 or b'\0' in current:
        raise ValueError('Invalid current settings')
    updates = dict(line.split('=', 1) for line in selected.decode('utf-8').splitlines())
    seen, output = set(), []
    for line in current.decode('utf-8').splitlines(keepends=True):
        key = line.partition('=')[0]
        if key in updates:
            if key in seen:
                raise ValueError('Duplicate selected preference in current settings')
            seen.add(key)
            output.append(key+'='+updates[key]+'\n')
        else:
            output.append(line)
    missing = sorted(set(updates)-seen)
    if missing and output and not output[-1].endswith(('\r', '\n')):
        output.append('\n')
    output.extend(key+'='+updates[key]+'\n' for key in missing)
    return ''.join(output).encode('utf-8')


def restore_preferences(root, selected, inspect=False):
    root = Path(root)
    target = root/'settings'
    if not root.is_dir() or root.is_symlink() or target.is_symlink() or not target.is_file():
        raise ValueError('A regular native settings file is required')
    original = target.read_bytes()
    merged = merge_preferences(original, selected)
    if merged == original:
        return 'unchanged'
    if inspect:
        return 'restore'
    if shutil.disk_usage(root).free < 2*len(merged)+len(original)+16384:
        raise OSError('Insufficient space for selected preferences')
    identity = target.stat()
    temporary = None
    try:
        descriptor, name = tempfile.mkstemp(prefix='.magicbox-preferences-', dir=root)
        temporary = Path(name)
        with os.fdopen(descriptor, 'wb') as output:
            os.fchmod(output.fileno(), 0o600)
            output.write(merged); output.flush(); os.fsync(output.fileno())
        now = target.lstat()
        if (not stat.S_ISREG(now.st_mode) or now.st_ino != identity.st_ino or
                now.st_dev != identity.st_dev or target.read_bytes() != original):
            raise ValueError('Settings changed during preference preparation; they were preserved')
        os.replace(temporary, target)
        temporary = None
        descriptor = os.open(root, os.O_RDONLY|os.O_DIRECTORY)
        try:
            os.fsync(descriptor)
        finally:
            os.close(descriptor)
        return 'restored'
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def validate(label, payload):
    if not 0 < len(payload) <= 2*1024*1024:
        raise ValueError('Invalid private file size')
    value = json.loads(payload)
    if not isinstance(value, dict):
        raise ValueError('Invalid private file format')
    if label == 'account':
        if not all(isinstance(value.get(key), str) and value[key] for key in ('url', 'username', 'password')):
            raise ValueError('Invalid account fields')
    elif not isinstance(value.get('entries'), list) or not all(isinstance(row, dict) for row in value['entries']):
        raise ValueError('Invalid favorites entries')


def plan(root, sources):
    root = Path(root)
    if not root.is_dir() or root.is_symlink():
        raise ValueError('A regular Enigma2 configuration directory is required')
    result = {}
    for label, payload in sources.items():
        if label not in TARGETS:
            raise ValueError('Unknown private file')
        validate(label, payload)
        target = root/TARGETS[label]
        if target.parent.is_symlink() or (target.parent.exists() and not target.parent.is_dir()):
            raise ValueError('A private parent is not a regular directory')
        if target.is_symlink():
            raise ValueError('A private destination is a symlink')
        if target.exists():
            if not target.is_file() or target.stat().st_size != len(payload) or target.read_bytes() != payload:
                raise ValueError('A different private destination already exists; it was preserved')
            result[label] = 'unchanged'
        else:
            result[label] = 'restore'
    return result


def restore(root, sources):
    root = Path(root)
    result = plan(root, sources)  # Check all conflicts before any write.
    needed = [label for label, status in result.items() if status == 'restore']
    if not needed:
        return result
    if shutil.disk_usage(root).free < sum(len(sources[label])*2 for label in needed)+16384:
        raise OSError('Insufficient space for the private restore')
    prepared, installed = [], []
    try:
        for label in needed:
            target = root/TARGETS[label]
            target.parent.mkdir(mode=0o700, exist_ok=True)
            os.chmod(target.parent, 0o700)
            descriptor, name = tempfile.mkstemp(prefix='.magicbox-restore-', dir=target.parent)
            temporary = Path(name)
            prepared.append((label, temporary, target))
            with os.fdopen(descriptor, 'wb') as output:
                os.fchmod(output.fileno(), 0o600)
                output.write(sources[label]); output.flush(); os.fsync(output.fileno())
        for label, temporary, target in prepared:
            # An atomic no-replace link also protects a destination created
            # between the conflict check and commit. Both files are on UBIFS.
            os.link(temporary, target)
            installed.append((label, target, target.stat().st_ino))
            temporary.unlink()
            descriptor = os.open(target.parent, os.O_RDONLY|os.O_DIRECTORY)
            try:
                os.fsync(descriptor)
            finally:
                os.close(descriptor)
            result[label] = 'restored'
        return result
    except Exception:
        for label, target, inode in reversed(installed):
            try:
                info = target.lstat()
                if stat.S_ISREG(info.st_mode) and info.st_ino == inode and target.read_bytes() == sources[label]:
                    target.unlink()
            except FileNotFoundError:
                pass
        raise
    finally:
        for label, temporary, target in prepared:
            temporary.unlink(missing_ok=True)


def load_sources(folder, manifest):
    sources = {}
    for label, entry in manifest.items():
        if label not in TARGETS or entry.get('file') != label+'.json':
            raise ValueError('Unknown private input')
        source = Path(folder)/entry['file']
        if source.is_symlink() or not source.is_file() or source.stat().st_size > 2*1024*1024:
            raise ValueError('Invalid private input file')
        payload = source.read_bytes()
        if hashlib.sha256(payload).hexdigest() != entry.get('sha256'):
            raise ValueError('Private transfer hash differs from its snapshot')
        sources[label] = payload
    if 'account' not in sources:
        raise ValueError('The account reference is absent')
    return sources


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--preferences', type=Path)
    parser.add_argument('--preferences-sha256')
    parser.add_argument('--inspect', action='store_true')
    args = parser.parse_args()
    if (Path('/proc/stb/info/vumodel').read_text().strip() != 'duo' or
            Path('/proc/stb/info/chipset').read_text().strip() != '7335' or
            not Path('/etc/magicbox-release').read_text().startswith('Magic Box OS 2.')):
        raise RuntimeError('The original Duo native image is required')
    sources = load_sources(args.config.parent, json.loads(args.config.read_text()))
    preferences = None
    if args.preferences is not None or args.preferences_sha256 is not None:
        if (args.preferences != args.config.parent/'preferences.settings' or
                not re.fullmatch(r'[0-9a-f]{64}', args.preferences_sha256 or '') or
                args.preferences.is_symlink() or not args.preferences.is_file() or
                args.preferences.stat().st_size > 2*1024*1024):
            raise ValueError('Invalid selected preference transfer')
        preferences = args.preferences.read_bytes()
        if hashlib.sha256(preferences).hexdigest() != args.preferences_sha256:
            raise ValueError('The selected preference transfer digest differs')
        restore_preferences('/etc/enigma2', preferences, inspect=True)
    if not args.inspect:
        for entry in Path('/proc').glob('[0-9]*/comm'):
            try:
                if entry.read_text().strip() == 'enigma2':
                    raise RuntimeError('Enigma2 must be stopped before private restore')
            except FileNotFoundError:
                pass
    result = plan('/etc/enigma2', sources) if args.inspect else restore('/etc/enigma2', sources)
    if preferences is not None:
        result['preferences'] = restore_preferences('/etc/enigma2', preferences, inspect=args.inspect)
    print('MAGICBOX_PRIVATE_RESTORE='+json.dumps(result, sort_keys=True))
