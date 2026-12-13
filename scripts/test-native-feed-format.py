"""Exercise IPK reading against the exact upstream opkg-utils 0.4.3 builder.

Disposable format-test packages contain text only. Nothing is installed,
published, sent to a receiver or represented as an Enigma2 binary.
"""
import argparse
import importlib.util
from pathlib import Path
import subprocess
import tempfile

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--opkg-source',type=Path,required=True)
args=parser.parse_args()
revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=args.opkg_source,text=True).strip()
assert revision=='4527cd8e9b2fa63548c83d0e44a6f216904c729d'
tool=subprocess.check_output(['git','show','HEAD:opkg-build'],cwd=args.opkg_source)
spec=importlib.util.spec_from_file_location('feed_format',Path(__file__).with_name('prepare-native-feed.py'))
feed=importlib.util.module_from_spec(spec)
spec.loader.exec_module(feed)
with tempfile.TemporaryDirectory(prefix='magicbox-opkg-format-') as temporary:
    base=Path(temporary)
    script=base/'opkg-build'
    script.write_bytes(tool)
    tree=base/'payload'
    controls=tree/'CONTROL'
    controls.mkdir(parents=True)
    (controls/'control').write_text('Package: magicbox-feed-format-fixture\nVersion: 0.0-test\nArchitecture: all\nMaintainer: Format Test\nDescription: Disposable format test\n This continuation is retained.\nSection: test\nPriority: optional\n')
    (tree/'TEST-FIXTURE-NOT-AN-ENIGMA2-BINARY').write_text('Format test only. Never publish or install.\n')
    for language in ('en','en_GB','tr'):
        catalog=tree/'usr/share/locale'/language/'LC_MESSAGES/fixture.mo'
        catalog.parent.mkdir(parents=True)
        catalog.write_bytes(b'NOT A TRANSLATION; NON-OS FORMAT FIXTURE')
    baseline=tree/'usr/lib/locale/fake/LC_MESSAGES/SYS_LC_MESSAGES'
    baseline.parent.mkdir(parents=True)
    baseline.write_bytes(b'NON-OS SYSTEM BASELINE FORMAT FIXTURE')
    out=base/'output'
    out.mkdir()
    subprocess.run(['bash',str(script),'-Z','xz','-o','0','-g','0',str(tree),str(out)],check=True,capture_output=True,text=True)
    package=next(out.glob('*.ipk'))
    fields,text=feed.control(package)
    assert fields['Package']=='magicbox-feed-format-fixture' and fields['Version']=='0.0-test'
    assert fields['Description']=='Disposable format test\n This continuation is retained.'
    assert feed.catalog_languages(package)==['en','en_GB','tr']
    payload=package.read_bytes()
    assert b'data.tar.xz' in payload and b'control.tar.gz' in payload
    for name,data in (('truncated.ipk',payload[:-128]),('wrong-marker.ipk',payload.replace(b'2.0\n',b'9.9\n',1))):
        damaged=base/name
        damaged.write_bytes(data)
        try:
            feed.control(damaged)
        except ValueError:
            pass
        else:
            raise AssertionError('Damaged IPK accepted: '+name)
    foreign=tree/'usr/lib/enigma2/python/Plugins/Extensions/Fixture/locale/de/LC_MESSAGES/fixture.mo'
    foreign.parent.mkdir(parents=True)
    foreign.write_bytes(b'NON-OS FOREIGN CATALOG FORMAT FIXTURE')
    rejected=base/'foreign-output'
    rejected.mkdir()
    subprocess.run(['bash',str(script),'-Z','xz','-o','0','-g','0',str(tree),str(rejected)],check=True,capture_output=True,text=True)
    try:
        feed.catalog_languages(next(rejected.glob('*.ipk')))
    except ValueError:
        pass
    else:
        raise AssertionError('An update that would restore a foreign plugin catalog was accepted')
print('PASS: official opkg-utils 0.4.3 ar/gzip-control/xz-data format, multiline metadata, truncated/invalid-marker rejection; fixtures removed; no install or publication')
