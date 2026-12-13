"""Open and cancel the receiver's native forms without saving user settings."""
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
from pathlib import Path

import device

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    'native_regressions', Path(__file__).with_name('verify-native-regressions.py'))
checks = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checks)


def main():
    evidence = json.loads((ROOT / 'private/native-device-regressions.json').read_text())
    core_sha = hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest()
    if not evidence.get('passed') or evidence.get('core_sha256') != core_sha:
        raise RuntimeError('Current core has no successful native regression report')
    identity = device.script(device.identity_source() + "print('NATIVE_SETTINGS_IDENTITY_OK')")
    if 'NATIVE_SETTINGS_IDENTITY_OK' not in identity:
        raise RuntimeError('Receiver identity differs')
    paths = ['/etc/enigma2/settings', '/etc/fstab',
             '/etc/enigma2/magicbox-iptv/account.json',
             '/etc/enigma2/magicbox-nostalji/account.json',
             '/etc/enigma2/magicbox-favorites/favorites.json']
    before = {path: checks.optional(path) for path in paths}
    shots = ROOT / 'private/nostalji-review'
    opened = []
    try:
        checks.tab(4)
        for index, name in enumerate(('tkgs', 'iptv-account', 'nostalji-account',
                'audio-video', 'device-info', 'parental', 'network', 'recordings',
                'updates', 'images-backup', 'power', 'common-interface')):
            checks.select(index)
            checks.key(352)
            checks.wait(lambda value: value['panel_open'], timeout=8)
            if name in ('audio-video', 'parental', 'network', 'recordings',
                        'images-backup', 'common-interface'):
                device.screenshot(shots / ('native-settings-' + name + '.png'))
            checks.key(174)
            checks.wait(lambda value: not value['panel_open'], timeout=8)
            if checks.state()['tab'] != 4:
                raise RuntimeError('A cancelled settings form left the settings tab')
            opened.append(name)
    finally:
        current = checks.state()
        if current['panel_open']:
            checks.key(174)
            checks.wait(lambda value: not value['panel_open'], timeout=8)
        checks.live_row()
        checks.key(352)
        checks.wait(lambda value: value['fullscreen'] and value['playback_ready'])
    after = {path: checks.optional(path) for path in paths}
    if before != after:
        raise RuntimeError('A settings file changed while forms were only opened and cancelled')
    final = checks.state()
    report = dict(passed=True, verified_at=datetime.now(timezone.utc).isoformat(),
                  core_sha256=core_sha, runtime=final['runtime'],
                  python_initialized=final['python_initialized'],
                  opened_and_cancelled=opened, private_settings_unchanged=True,
                  normal_iptv_restored=final['playback_ready'],
                  scope='Native form opening/cancellation and file preservation; '
                        'does not exercise writes, scanning, restore, updates, power or CI hardware')
    (ROOT / 'private/native-settings-validation.json').write_text(
        json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
