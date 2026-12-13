"""Exercise the image identity audit against actual product assets and catalogs."""
from pathlib import Path
import json
import runpy
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
verify = runpy.run_path(str(ROOT / 'meta-magicbox/lib/magicbox_branding.py'))['verify']
manifest = json.loads((ROOT / 'meta-magicbox/conf/branding.json').read_text())


def rejected(root):
    try:
        verify(root, manifest)
    except ValueError:
        return
    raise AssertionError('Foreign/unreviewed branding was accepted')


with tempfile.TemporaryDirectory(prefix='magicbox-branding-audit-') as temp:
    root = Path(temp)
    shutil.copytree(ROOT / 'enigma2/data', root / 'usr/share/enigma2')
    (root / 'usr/bin').mkdir(parents=True)
    (root / 'usr/bin/enigma2').write_bytes(b'Magic Box OS crash log')
    (root / 'etc').mkdir()
    for name in ('issue', 'issue.net', 'magicbox-release'):
        (root / 'etc' / name).write_text('Magic Box OS 2.0.0\n')
    (root / 'etc/os-release').write_text('ID=magicbox\nNAME="Magic Box OS"\n')
    (root / 'usr/lib').mkdir()
    (root / 'usr/lib/enigma.info').write_text("displaydistro='Magic Box OS'\ndistro='magicbox'\ndevelopername='magicbox'\n")
    boot = root / 'usr/share/bootlogo.mvi'
    shutil.copy2(ROOT / 'meta-magicbox/recipes-magicbox/bootlogo/files/bootlogo.mvi', boot)
    msgfmt = shutil.which('msgfmt') or '/opt/homebrew/opt/gettext/bin/msgfmt'
    for language in ('en', 'tr'):
        output = root / 'usr/share/enigma2/po' / language / 'LC_MESSAGES/enigma2.mo'
        output.parent.mkdir(parents=True)
        subprocess.run([msgfmt, '-o', str(output), str(ROOT / 'enigma2/po' / (language + '.po'))], check=True)
    print(verify(root, manifest))
    radio = root / 'usr/share/enigma2/radio.mvi'
    approved = radio.read_bytes()
    radio.write_bytes(b'stock radio picture')
    rejected(root)
    radio.write_bytes(approved)
    old_logo = root / 'usr/share/enigma2/skin_default/icons/plilogo-fs8.png'
    old_logo.write_bytes(b'stock logo')
    rejected(root)
    old_logo.unlink()
    issue = root / 'etc/issue'
    issue.write_text('Magic Box OS / OpenATV\n')
    rejected(root)
    issue.write_text('Magic Box OS 2.0.0\n')
    xml = root / 'usr/share/enigma2/branding-regression.xml'
    xml.write_text('<skin><!-- OpenPLi source format --><screen title="Magic Box OS"/></skin>')
    verify(root, manifest)
    xml.write_text('<skin><screen title="OpenViX"/></skin>')
    rejected(root)
    xml.unlink()
    (root / 'usr/bin/enigma2').write_bytes(b'OpenPLi Enigma2 crash log')
    rejected(root)
    print('PASS: real assets/catalogs; reject stock pictures, logos, identity, UI text and crash branding')
