"""Build-host audit of the product identity and approved still pictures.

Upstream source URLs, copyright notices and translator credits are provenance,
not the operating system's display identity. They must remain accurate.
"""
import gettext
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET

FOREIGN = re.compile(r'\b(?:open[ _-]?pli|plilogo|pli(?:-hd|-fullnighthd)?|openatv|openvix|openbh|'
                     r'black[ _-]?hole|openhdf|openvision|openspa|satdreamgr|newnigma2?|'
                     r'dreamelite|egami|pure2|vti)\b', re.I)


def verify(root, manifest):
    root = Path(root)

    def read(relative):
        path = root / relative.lstrip('/')
        if not path.is_file():
            raise ValueError('Missing product identity file: ' + relative)
        return path.read_text()

    def clean(value, location):
        if FOREIGN.search(value):
            raise ValueError('Foreign image identity in ' + location)

    for relative in ('/etc/issue', '/etc/issue.net', '/etc/magicbox-release'):
        value = read(relative)
        if 'Magic Box OS 2.0.0' not in value:
            raise ValueError('Wrong Magic Box OS identity: ' + relative)
        clean(value, relative)
    release = read('/etc/os-release')
    if 'ID=magicbox\n' not in release or 'NAME="Magic Box OS"\n' not in release:
        raise ValueError('Wrong os-release identity')
    clean(release, '/etc/os-release')
    info = read('/usr/lib/enigma.info')
    for line in ("displaydistro='Magic Box OS'", "distro='magicbox'", "developername='magicbox'"):
        if line not in info.splitlines():
            raise ValueError('Wrong enigma.info identity: ' + line)
    clean(info, '/usr/lib/enigma.info')

    for relative, expected in manifest['assets'].items():
        path = root / relative.lstrip('/')
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError('Unapproved branding asset: ' + relative)

    data = root / 'usr/share/enigma2'
    for path in data.rglob('*'):
        if FOREIGN.search(path.name):
            raise ValueError('Foreign skin or logo remains: ' + str(path.relative_to(root)))
        if path.is_file() and path.suffix == '.mvi':
            relative = '/' + str(path.relative_to(root))
            if relative not in manifest['assets']:
                raise ValueError('Unreviewed still picture: ' + relative)
        if path.is_file() and path.suffix == '.xml':
            # Comments can describe the upstream format. Inspect UI text and attributes.
            for element in ET.parse(path).iter():
                clean((element.text or '') + ' '.join(element.attrib.values()), str(path.relative_to(root)))
        if path.is_file() and path.suffix == '.mo':
            with path.open('rb') as stream:
                catalog = gettext.GNUTranslations(stream)._catalog
            for key, value in catalog.items():
                if key:  # The empty msgid holds translator and copyright metadata.
                    clean(str(key) + str(value), str(path.relative_to(root)))

    core = root / 'usr/bin/enigma2'
    payload = core.read_bytes()
    for old in (b'OpenPLi Enigma2 crash log', b'the OpenPLi forum', b';OpenPLi;;;'):
        if old in payload:
            raise ValueError('Foreign runtime identity in Enigma2')
    return {'passed': True, 'approved_assets': len(manifest['assets']), 'display_name': 'Magic Box OS'}


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root')
    parser.add_argument('manifest')
    args = parser.parse_args()
    print(json.dumps(verify(args.root, json.loads(Path(args.manifest).read_text())), indent=2))
