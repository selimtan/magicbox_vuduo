"""Produce a reviewable source patch and copy only enumerated public assets."""
import hashlib
import json
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT/'enigma2'
LAYER = ROOT/'meta-magicbox'
launcher = ROOT.parent/'magicbox-launcher'
files = LAYER/'recipes-openpli/enigma2/files'
subprocess.run(['git', 'add', '-N', 'lib/python/Screens/MagicBoxMedia.py'], cwd=SOURCE, check=True)
subprocess.run(['git', 'add', '-N', 'lib/gui/emagicboxdrawing.h'], cwd=SOURCE, check=True)
subprocess.run(['git', 'add', '-N', 'lib/gui/emagicbox.cpp', 'lib/gui/emagicbox.h', 'lib/gui/emagicboxkeys.h', 'lib/gui/emagicboxframe.cpp', 'lib/gui/emagicboxframe.h', 'lib/gui/emagicboximages.cpp', 'lib/gui/emagicboximages.h', 'lib/magicbox', 'lib/dvb/magicboxtkgs.cpp', 'lib/dvb/magicboxtkgs.h', 'lib/python/Components/MagicBoxHome.py', 'lib/python/Screens/MagicBoxHome.py', 'lib/python/Screens/MagicBoxAccount.py', 'lib/python/Screens/MagicBoxTKGS.py', 'lib/python/Tools/MagicBoxPages.py'], cwd=SOURCE, check=True)
patch = (b'Subject: [PATCH] Integrate Magic Box as the native Enigma2 home\n'
         b'Upstream-Status: Inappropriate [product-specific user interface]\n\n'
         + subprocess.check_output(['git', 'diff', '--binary', '--no-ext-diff', 'HEAD'], cwd=SOURCE))
(files/'magicbox-native.patch').write_bytes(patch)
assets = ['background.jpg', 'background-1920x1080.jpg', 'RobotoCondensed.ttf', 'OFL.txt']
target = files/'magicbox/assets'
target.mkdir(parents=True, exist_ok=True)
for name in assets:
    shutil.copyfile(launcher/'MagicBox/assets'/name, target/name)
(target/'picons').mkdir(exist_ok=True)
catalog = json.loads((launcher/'MagicBox/channels.json').read_text(encoding='utf-8'))
for name in sorted({row.get('picon') for row in catalog['channels'] if row.get('picon')}):
    assert pathlib.Path(name).name == name and name.endswith('.png')
    shutil.copyfile(launcher/'MagicBox/assets/picons'/name, target/'picons'/name)
shutil.copyfile(launcher/'MagicBox/channels.json', files/'magicbox/channels.json')
shutil.copyfile(ROOT.parent/'magicbox-bootlogo/bootlogo.mvi', LAYER/'recipes-magicbox/bootlogo/files/bootlogo.mvi')
shutil.copyfile(launcher/'update-server/magicbox-updates.crt', LAYER/'recipes-magicbox/config/files/magicbox-updates.crt')
shutil.copyfile(launcher/'lamedb.magicbox', LAYER/'recipes-magicbox/config/files/lamedb')
shutil.copyfile(launcher/'userbouquet.magicbox.tv', LAYER/'recipes-magicbox/config/files/userbouquet.magicbox.tv')
manifest = {'enigma2': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=SOURCE, text=True).strip(),
            'oe_core': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT/'openpli-oe-core', text=True).strip(),
            'enhancedmoviecenter': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT/'EnhancedMovieCenter', text=True).strip(),
            'servicemp3': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT/'servicemp3', text=True).strip(),
            'patch_sha256': hashlib.sha256(patch).hexdigest(), 'files': []}
manifest['layers'] = {}
for line in subprocess.check_output(['git', 'ls-tree', 'HEAD'], cwd=ROOT/'openpli-oe-core', text=True).splitlines():
    entry = line.split()
    if entry[0] == '160000' and entry[3] != 'meta-python2':
        assert entry[1] == 'commit'
        manifest['layers'][entry[3]] = entry[2]
for path in sorted(LAYER.rglob('*')):
    if path.is_file():
        manifest['files'].append({'path': path.relative_to(ROOT).as_posix(), 'bytes': path.stat().st_size, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()})
(ROOT/'source-manifest.json').write_text(json.dumps(manifest, indent=2)+'\n')
print(json.dumps({'patch_sha256': manifest['patch_sha256'], 'public_files': len(manifest['files'])}))
