"""Use disposable synthetic account/root files to exercise the actual auditor."""
import base64
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import urllib.parse

spec = importlib.util.spec_from_file_location('privacy', Path(__file__).with_name('audit-rootfs-privacy.py'))
privacy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(privacy)

with tempfile.TemporaryDirectory(prefix='magicbox-root-privacy-') as temporary:
    folder = Path(temporary)
    account = {'url': 'http://fixture.invalid:8099', 'username': 'fixture_user_9284', 'password': 'fixture_password_7621'}
    reference = folder/'local-account.json'; reference.write_text(json.dumps(account))
    patterns = privacy.account_patterns(reference)

    def archive(name, body, filename='./usr/share/test-fixture', linkname=None):
        path = folder/name
        with tarfile.open(path, 'w:gz') as output:
            entry = tarfile.TarInfo(filename)
            if linkname is None:
                entry.size = len(body)
                output.addfile(entry, io.BytesIO(body))
            else:
                entry.type, entry.linkname = tarfile.SYMTYPE, linkname
                output.addfile(entry)
                other = tarfile.TarInfo('./NOT-AN-OS'); other.size = 7
                output.addfile(other, io.BytesIO(b'fixture'))
        return path

    good = archive('clean-fixture.tar.gz', b'Generic public fixture. Not an operating-system image.')
    result = privacy.audit(good, patterns)
    assert result['passed'] and result['regular_files'] == 1
    serialized = json.dumps(result)
    assert all(value not in serialized for value in account.values())

    def reject(path):
        try:
            privacy.audit(path, patterns)
        except ValueError as error:
            assert all(value not in str(error) for value in account.values())
            return
        raise AssertionError('A private/invalid fixture passed the audit')

    for label, value in account.items():
        reject(archive(label+'.tar.gz', b'X'*65530+value.encode()))
    reject(archive('encoded.tar.gz', urllib.parse.quote(account['url'], safe='').encode()))
    reject(archive('basic-auth.tar.gz', base64.b64encode((account['username']+':'+account['password']).encode())))
    reject(archive('private-file.tar.gz', b'{}', filename='./etc/enigma2/magicbox-iptv/account.json'))
    reject(archive('private-nostalji.tar.gz', b'{}', filename='./etc/enigma2/magicbox-nostalji/account.json'))
    reject(archive('favorites.tar.gz', b'{}', filename='./etc/enigma2/magicbox-favorites/favorites.json'))
    reject(archive('radio-history.tar.gz', b'{}', filename='./etc/enigma2/magicbox-radio/recent.json'))
    reject(archive('game-paths.tar.gz', b'{}', filename='./etc/enigma2/magicbox-games/paths.json'))
    reject(archive('game-rom.tar.gz', b'ROM fixture', filename='./media/hdd/games/roms/cps1/sf2.zip'))
    reject(archive('legacy-plugin.tar.gz', b'fixture', filename='./usr/lib/enigma2/python/Plugins/Extensions/MagicBox/plugin.pyc'))
    reject(archive('path-secret.tar.gz', b'fixture', filename='./home/'+account['username']+'/data'))
    reject(archive('link-secret.tar.gz', b'', linkname=account['url']))
    reject(archive('escape.tar.gz', b'fixture', filename='../outside'))
    stale = folder/'report.json'; stale.write_text('{"passed":true}')
    dirty = archive('dirty-cli.tar.gz', account['username'].encode())
    run = subprocess.run([sys.executable, str(Path(__file__).with_name('audit-rootfs-privacy.py')),
                          str(dirty), '--private-account', str(reference), '--report', str(stale)],
                         capture_output=True, text=True)
    assert run.returncode != 0 and json.loads(stale.read_text())['passed'] is False
    assert all(value not in run.stdout+run.stderr for value in account.values())
print('PASS: compressed root archive scanning, chunk boundaries, URL encoding, Basic auth, private paths, legacy plugin and redacted failure messages')
