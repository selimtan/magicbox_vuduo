"""Exercise the actual package hook without a receiver or BitBake mutation."""
from pathlib import Path
import tempfile
import textwrap

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT/'meta-magicbox/classes/magicbox-plugin-languages.bbclass').read_text()
body = source.split('python magicbox_limit_plugin_languages() {\n', 1)[1].split('\n}\n', 1)[0]
scope = {}
exec('def run(d, bb):\n'+textwrap.indent(textwrap.dedent(body), '    '), scope)


class Data:
    def __init__(self, root):
        self.root = str(root)

    def getVar(self, key):
        if key != 'PKGD':
            raise ValueError(key)
        return self.root


class Log:
    @staticmethod
    def fatal(message):
        raise ValueError(message)

    @staticmethod
    def note(message):
        pass


with tempfile.TemporaryDirectory(prefix='magicbox-plugin-languages-') as temporary:
    root = Path(temporary)/'package'
    for language in ('en', 'en_GB', 'tr', 'tr_TR.UTF-8', 'de', 'ar', 'ru'):
        folder = root/'usr/lib/enigma2/python/Plugins/Extensions/Example/locale'/language/'LC_MESSAGES'
        folder.mkdir(parents=True)
        (folder/'example.mo').write_bytes(b'catalog-'+language.encode())
    unrelated = root/'usr/share/example/settings.json'
    unrelated.parent.mkdir(parents=True)
    unrelated.write_text('{"de":"unrelated data"}')
    external = Path(temporary)/'external'
    external.mkdir()
    (external/'keep.txt').write_text('preserve external data')
    # rmtree must never follow a link within a catalog directory.
    link = root/'usr/lib/enigma2/python/Plugins/Extensions/Example/locale/de/LC_MESSAGES/external'
    link.symlink_to(external, target_is_directory=True)
    scope['run'](Data(root), Log)
    catalogs = sorted(path.parent.parent.name for path in root.rglob('example.mo'))
    if catalogs != ['en', 'en_GB', 'tr', 'tr_TR.UTF-8']:
        raise AssertionError(catalogs)
    if not (external/'keep.txt').is_file() or not unrelated.is_file():
        raise AssertionError('Unrelated or external data was modified')
    scope['run'](Data(root), Log)
    for invalid in ('', '/', 'relative/package', str(Path(temporary)/'absent')):
        try:
            scope['run'](Data(invalid), Log)
        except ValueError:
            pass
        else:
            raise AssertionError('Invalid staging path accepted')
print('PASS: actual package hook retains en/tr variants, removes foreign catalogs, preserves unrelated/external data, is idempotent, and rejects invalid roots')
