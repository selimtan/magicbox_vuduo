"""Collect a successful local VM build, checking frozen C++ source, native entry and MIPS ABI."""
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import shlex
import struct
import subprocess
import tarfile
import uuid

ROOT = Path(__file__).resolve().parents[2]
SSH = ["ssh", "-F", str(ROOT / "build-vm/macos/ssh_config"), "magicbox-build-mac"]


def collect():
    inputs = json.loads((ROOT / "private/macos-nostalji/native-cpp-inputs.json").read_text())
    container = inputs.get('container') if inputs.get('build_backend') == 'docker20' else None
    if container:
        if container != 'magicbox-vuduo-build20':
            raise RuntimeError('Unexpected local build container')
        recorded = json.loads(subprocess.check_output(
            ['docker', 'exec', container, 'cat', '/home/builder/native-cpp-status.json'], text=True))
        if recorded['archive_sha256'] != inputs['archive_sha256']:
            raise RuntimeError('The completed build used different frozen inputs')
        status = {key: recorded[key] for key in ('ActiveState', 'SubState', 'Result', 'ExecMainStatus')}
    else:
        status = dict(line.split("=", 1) for line in subprocess.check_output(
            SSH + ["systemctl show magicbox-native-cpp -p ActiveState -p SubState -p Result -p ExecMainStatus"],
            text=True).splitlines())
    if status != dict(ActiveState="active", SubState="exited", Result="success", ExecMainStatus="0"):
        raise RuntimeError("Native build has not completed successfully: " + str(status))
    if inputs.get("runtime") != "cpp" or inputs.get("python_bridge") is not False:
        raise RuntimeError("The collected build must use the native C++ profile")
    archive = ROOT / "private/macos-nostalji/native-cpp-inputs.tar.gz"
    if hashlib.sha256(archive.read_bytes()).hexdigest() != inputs["archive_sha256"]:
        raise RuntimeError("The native input archive changed")
    with tarfile.open(archive) as source:
        frozen = json.load(source.extractfile("source-manifest.json"))
    for row in frozen["files"]:
        data = (ROOT / row["path"]).read_bytes()
        if len(data) != row["bytes"] or hashlib.sha256(data).hexdigest() != row["sha256"]:
            raise RuntimeError("Layer changed after build preparation: " + row["path"])
    patch = ROOT / "meta-magicbox/recipes-openpli/enigma2/files/magicbox-native.patch"
    if hashlib.sha256(patch.read_bytes()).hexdigest() != inputs["patch_sha256"]:
        raise RuntimeError("The local patch changed after native build preparation")
    files = []
    for line in patch.read_text().splitlines():
        if line.startswith("diff --git "):
            relative = shlex.split(line)[3].removeprefix("b/")
            source = ROOT / "enigma2" / relative
            if source.is_file():
                files.append(dict(path=relative, sha256=hashlib.sha256(source.read_bytes()).hexdigest(), deleted=False))
            elif not source.exists():
                files.append(dict(path=relative, deleted=True))
    remote = "/home/builder/magicbox-native-output-" + uuid.uuid4().hex
    program = r'''
import hashlib,json,pathlib,shutil,subprocess,sys
request=json.load(sys.stdin)
roots=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob('*/enigma2/*'+request['enigma2_revision'][:10]+'*magicbox31'))
if len(roots)!=1:raise RuntimeError('Expected one current magicbox31 Enigma2 work directory')
work=roots[0]
base_revision=subprocess.check_output(['git','-C',str(work/'git'),'rev-parse','HEAD^'],text=True).strip()
assert base_revision==request['enigma2_revision'],'Enigma2 upstream revision differs from the manifest'
for row in request['files']:
    source=work/'git'/row['path']
    if row.get('deleted'):
        assert not source.exists(),'Deleted source remains: '+row['path']
        continue
    if hashlib.sha256(source.read_bytes()).hexdigest()!=row['sha256']:
        raise RuntimeError('Compiled source differs: '+row['path'])
out=pathlib.Path(request['output']);out.mkdir(mode=0o700)
tool=work/'recipe-sysroot-native/usr/bin/mipsel-oe-linux/mipsel-oe-linux'
package=work/'packages-split/enigma2/usr/bin/enigma2'
assert package.is_file(),'Packaged core is missing'
mask=work/'packages-split/enigma2/usr/share/enigma2/Scanlines75Dx4_j4.png'
assert mask.read_bytes()==(work/'git/data/Scanlines75Dx4_j4.png').read_bytes(),'Packaged Scanlines mask differs'
shutil.copy2(package,out/'enigma2')
abi=subprocess.check_output([str(tool)+'-readelf','-h','-A','-d',str(out/'enigma2')],text=True)
(out/'abi.txt').write_text(abi)
symbols=subprocess.check_output([str(tool)+'-nm','-D','-C',str(out/'enigma2')],text=True)
(out/'symbols.txt').write_text(symbols)
assert 'eMagicBoxApplication::start()' in symbols and 'eMagicBoxApplication::getInstance()' in symbols
assert 'Py_Initialize' not in symbols and 'PyInit__enigma' not in symbols
assert not (work/'build/lib/python/enigma_python.cpp').exists()
branding_payloads=[]
branding_specs=[
 ('enigma2','*magicbox31','/usr/share/enigma2/radio.mvi'),
 ('enigma2','*magicbox31','/usr/share/enigma2/magicbox-radio.svg'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/icons/magicbox-logo.png'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/icons/magicbox-logo.svg'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/screensaverpicture.png'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/picon_default.png'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/magicbox-picon.svg'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/overscan1280x720.png'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/overscan1920x1080.png'),
 ('enigma2','*magicbox31','/usr/share/enigma2/skin_default/magicbox-overscan.svg'),
 ('magicbox-config','*magicbox4','/etc/magicbox-release'),
 ('enigma-info','*magicbox2','/usr/lib/enigma.info'),
 ('base-files','*magicbox1','/etc/issue'),
 ('base-files','*magicbox1','/etc/issue.net'),
 ('os-release','*magicbox1','/usr/lib/os-release'),
]
for index,(name,revision,target) in enumerate(branding_specs):
 candidates=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob('*/'+name+'/'+revision+'/packages-split/'+name+target))
 assert len(candidates)==1,'Expected one packaged identity payload: '+target
 source=candidates[0];data=source.read_bytes();filename='branding-'+str(index)+'-'+source.name
 shutil.copy2(source,out/filename)
 branding_payloads.append(dict(target=target,filename=filename,sha256=hashlib.sha256(data).hexdigest(),mode=0o644))
 if target=='/usr/lib/os-release':
  # The live updater installs the package's identical data at both lookup paths.
  branding_payloads.append(dict(target='/etc/os-release',filename=filename,sha256=hashlib.sha256(data).hexdigest(),mode=0o644))
assert not (work/'packages-split/enigma2/usr/share/enigma2/skin_default/icons/plilogo-fs8.png').exists()
for language in ('en','tr'):
 target='/usr/share/enigma2/po/'+language+'/LC_MESSAGES/enigma2.mo'
 candidates=list((work/'packages-split').glob('*'+target))
 assert len(candidates)==1,'Expected one packaged translation: '+language
 source=candidates[0];data=source.read_bytes();filename='branding-'+language+'.mo'
 shutil.copy2(source,out/filename)
 branding_payloads.append(dict(target=target,filename=filename,sha256=hashlib.sha256(data).hexdigest(),mode=0o644))
game_payloads=[]
for name,target in [('magicbox-games','/usr/bin/magicbox-game')]+[
        ('magicbox-fba-'+core,'/usr/lib/magicbox/games/magicbox-game-'+core)
        for core in ('cps1','cps2','cps3','neogeo','sega','atari')]:
    candidates=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob(
        '*/'+name+'/'+request['game_work_versions'][name]+'/packages-split/'+name+target))
    assert len(candidates)==1,'Expected one packaged games payload: '+name
    source=candidates[0];filename=pathlib.Path(target).name
    package_work=next(parent for parent in source.parents if (parent/'temp').is_dir())
    if name=='magicbox-games':
        for row in request['game_files']:
            assert hashlib.sha256((package_work/row['filename']).read_bytes()).hexdigest()==row['sha256'],'Frontend source differs'
    else:
        core=name[len('magicbox-fba-'):]
        source_root=package_work/request['fba_source_roots'][core]
        if core not in ('sega','atari','cps3'):
            revision=subprocess.check_output(['git','-C',str(source_root),'rev-parse','HEAD'],text=True).strip()
            assert revision==request['fba_sources'][core],'FBA revision differs'
        for relative,h in request['fba_patched_files'][core].items():
            actual=source_root/relative
            assert actual.is_file() and hashlib.sha256(actual.read_bytes()).hexdigest()==h,'Compiled FBA source differs from pinned archive and patch: '+core+'/'+relative
        for relative,h in request['fba_runtime_files'][core].items():
            assert hashlib.sha256((source_root/relative).read_bytes()).hexdigest()==h,'Compiled native runtime source differs: '+core+'/'+relative
        if core=='neogeo' and request['neogeo_sprite_codec']:
            codec=request['neogeo_sprite_codec']
            checkout=package_work/'lz4'
            revision=subprocess.check_output(['git','-C',str(checkout),'rev-parse','HEAD'],text=True).strip()
            assert revision==codec['revision'],'LZ4 revision differs'
            for relative,h in codec['patched_files'].items():
                assert hashlib.sha256((checkout/'lib'/relative).read_bytes()).hexdigest()==h,'LZ4 source differs: '+relative
        if core in ('cps1','cps2','sega'):
            compile_log=(package_work/'temp/log.do_compile').read_text()
            assert '-fprofile-use' in compile_log and '-Werror=coverage-mismatch' in compile_log,'CPU profile was not enabled: '+core
    shutil.copy2(source,out/filename)
    abi=subprocess.check_output([str(tool)+'-readelf','-h','-A','-d',str(source)],text=True)
    if filename=='magicbox-game-neogeo' and request['neogeo_sprite_codec']:
        assert 'liblz4.so' not in abi,'Neo Geo codec must be statically linked'
    (out/(filename+'.abi.txt')).write_text(abi)
    game_payloads.append(dict(filename=filename,target=target,
        sha256=hashlib.sha256(source.read_bytes()).hexdigest(),bytes=source.stat().st_size))
# Preserve both original licenses with the live engine, as the image recipe does.
atari_licenses=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob(
    '*/magicbox-fba-atari/'+request['game_work_versions']['magicbox-fba-atari']+'/packages-split/magicbox-fba-atari/usr/share/licenses/magicbox-fba-atari'))
assert len(atari_licenses)==1
for name in ('license.txt','magicbox-fbneo-license.txt'):
    source=atari_licenses[0]/name;filename='atari-'+name
    shutil.copy2(source,out/filename)
    game_payloads.append(dict(filename=filename,target='/usr/share/licenses/magicbox-fba-atari/'+name,
        sha256=hashlib.sha256(source.read_bytes()).hexdigest(),bytes=source.stat().st_size,mode=420,text=True))
computer_build_roots={}
for name,targets in [('magicbox-computers',["/usr/lib/magicbox/games/magicbox-game-amiga","/usr/lib/magicbox/games/magicbox-game-c64"]),('magicbox-amiga',[]),('magicbox-c64',["/usr/lib/magicbox/games/c64_libretro.so"])]:
 roots=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob('*/'+name+'/'+request['game_work_versions'][name]))
 assert len(roots)==1,'Computer package work differs: '+name
 package_work=roots[0]
 computer_build_roots[name]=package_work
 if name=='magicbox-computers':
  assert hashlib.sha256((package_work/'packages-split/magicbox-computers/usr/share/magicbox/games/startpoints.tsv').read_bytes()).hexdigest()==request['computer_profiles_sha256']
  for relative,h in request['computer_runtime_files'].items():
   assert hashlib.sha256((package_work/relative).read_bytes()).hexdigest()==h,'Computer runtime differs: '+relative
 else:
  core=name[len('magicbox-'):]
  sources=list(package_work.glob(request['computer_source_roots'][core]+'-*'));assert len(sources)==1
  for relative,h in request['computer_sources'][core].items():
   assert hashlib.sha256((sources[0]/relative).read_bytes()).hexdigest()==h,'Compiled computer core differs: '+relative
  if core=='amiga':
   assert hashlib.sha256((sources[0]/'src/m68k/fame/famec.gcda').read_bytes()).hexdigest()==request['amiga_pgo_sha256'],'Compiled CPU training profile differs'
   assert '-fprofile-use' in (package_work/'temp/log.do_compile').read_text(),'CPU profile was not enabled during compilation'
 for target in targets:
  source=package_work/('packages-split/'+name+target);assert source.is_file()
  filename=pathlib.Path(target).name;shutil.copy2(source,out/filename)
  abi=subprocess.check_output([str(tool)+'-readelf','-h','-A','-d',str(source)],text=True)
  (out/(filename+'.abi.txt')).write_text(abi)
  game_payloads.append(dict(filename=filename,target=target,sha256=hashlib.sha256(source.read_bytes()).hexdigest(),bytes=source.stat().st_size))
amiga_sources=list(computer_build_roots['magicbox-amiga'].glob(request['computer_source_roots']['amiga']+'-*'))
assert len(amiga_sources)==1
amiga_archive=amiga_sources[0]/'libmagicbox-amiga.a'
linked_archive=computer_build_roots['magicbox-computers']/'recipe-sysroot/usr/lib/libmagicbox-amiga.a'
assert amiga_archive.is_file() and amiga_archive.read_bytes().startswith(b'!<arch>\n')
amiga_archive_sha256=hashlib.sha256(amiga_archive.read_bytes()).hexdigest()
assert hashlib.sha256(linked_archive.read_bytes()).hexdigest()==amiga_archive_sha256,'Linked Amiga archive differs from the validated core'
amiga_symbols=subprocess.check_output([str(tool)+'-nm','-C',str(computer_build_roots['magicbox-computers']/'magicbox-computer-amiga')],text=True)
assert any(line.endswith(' T retro_run') for line in amiga_symbols.splitlines()),'Amiga engine is not built into its host'
module_work=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob('*/magicbox-present/'+request['presenter_work_version']))
assert len(module_work)==1,'Expected one current presenter work directory'
module_candidates=list(module_work[0].glob('packages-split/*/lib/modules/3.9.6/extra/magicbox_present.ko'))
assert len(module_candidates)==1,'Expected one packaged presenter module'
source=module_candidates[0];filename='magicbox_present.ko'
for name,h in request['presenter_files'].items():
 assert hashlib.sha256((module_work[0]/name).read_bytes()).hexdigest()==h,'Presenter source differs: '+name
shutil.copy2(source,out/filename)
abi=subprocess.check_output([str(tool)+'-readelf','-h','-A',str(source)],text=True)
(out/(filename+'.abi.txt')).write_text(abi)
game_payloads.append(dict(filename=filename,target='/lib/modules/3.9.6/extra/'+filename,
 sha256=hashlib.sha256(source.read_bytes()).hexdigest(),bytes=source.stat().st_size,mode=420))
pad_work=list(pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work').glob('*/magicbox-gamepads/*magicbox1'))
assert len(pad_work)==1,'Expected one gamepad driver work directory'
pad_work=pad_work[0]
original=pathlib.Path('/home/builder/openpli-oe-core/build/tmp/work-shared/vuduo/kernel-source/drivers/input/joystick/xpad.c').read_text()
expected=original.replace('BTN_X','MB_OLD_BTN_X').replace('BTN_Y','BTN_X').replace('MB_OLD_BTN_X','BTN_Y')
assert (pad_work/'xpad.c').read_text()==expected,'Gamepad kernel source differs'
for name,h in request['gamepad_driver_files'].items():
 assert hashlib.sha256((pad_work/name).read_bytes()).hexdigest()==h,'Gamepad driver input differs: '+name
for filename,target in [('magicbox_xpad.ko','/lib/modules/3.9.6/extra/magicbox_xpad.ko'),('magicbox-gamepads.conf','/etc/modules-load.d/magicbox-gamepads.conf')]:
 candidates=list(pad_work.glob('packages-split/*'+target));assert len(candidates)==1,target
 source=candidates[0];shutil.copy2(source,out/filename)
 text=filename.endswith('.conf')
 if text:assert source.read_text()=='magicbox_xpad\n'
 else:
  abi=subprocess.check_output([str(tool)+'-readelf','-h','-A',str(source)],text=True)
  (out/(filename+'.abi.txt')).write_text(abi)
 game_payloads.append(dict(filename=filename,target=target,sha256=hashlib.sha256(source.read_bytes()).hexdigest(),bytes=source.stat().st_size,mode=420,text=text))
print(json.dumps({'work':str(work),'output':str(out),'game_payloads':game_payloads,'branding_payloads':branding_payloads,'static_amiga_archive_sha256':amiga_archive_sha256,'amiga_engine_linked_into_host':True}))
'''
    command = ['docker', 'exec', '-i', '-u', 'builder', container, 'python3', '-c', program] if container else SSH + ["python3 -c " + shlex.quote(program)]
    game_files=[dict(filename=name,sha256=hashlib.sha256((ROOT/
        'meta-magicbox/recipes-games/magicbox-games/files'/name).read_bytes()).hexdigest())
        for name in ('frontend.cpp','gamecatalog.h','libretro.h','gameprotocol.h','Makefile','COPYING')]
    upstream_games=json.loads((ROOT/'games/upstream.json').read_text())
    fba_sources={row['name'].removeprefix('fbalpha2012_'):row['revision'] for row in upstream_games}
    neogeo_sprite_codec=next(row for row in upstream_games if row['name']=='fbalpha2012_neogeo').get('sprite_codec')
    fba_modified_files={}
    fba_patched_files={}
    fba_source_roots={}
    import tempfile
    fba_runtime_files={}
    fba_patch_inputs={}
    recipe_root=ROOT/'meta-magicbox/recipes-games'
    game_work_versions={}
    computer_packages = ('magicbox-computers', 'magicbox-amiga', 'magicbox-c64')
    for name in ('magicbox-games', 'magicbox-present', *computer_packages, *('magicbox-fba-'+core for core in fba_sources)):
        folder=recipe_root/('computers' if name in computer_packages else 'fba' if name.startswith('magicbox-fba-') else name)
        recipe,=folder.glob(name+'_*.bb')
        revision,=re.findall(r'^PR\s*=\s*"([^"\n]+)"',recipe.read_text(),re.MULTILINE)
        game_work_versions[name]=recipe.stem.removeprefix(name+'_')+'-'+revision
    runtime_names=('magicbox_audioclock.h','libretro.h','core-video.h','magicbox_async_display.h','magicbox_direct_display.h','magicbox_resample.h','magicbox_schedule.h')
    for core in fba_sources:
        patches=[ROOT/'games/cores'/(core+'-optimized.patch')]
        if core=='cps1':
            patches.extend(ROOT/'games/cores'/name for name in ('cps1-rom-revisions.patch','cps1-direct-rgb.patch','cps1-empty-priority.patch','cps1-sprite-bounds.patch', 'cps1-knights-indexed-pairs.patch', 'cps1-cworld-frame-pipeline.patch', 'cps1-render-canvas.patch'))
        if core=='cps2':
            patches.extend(ROOT/'games/cores'/name for name in (
                'cps2-vsync-queue.patch', 'cps2-rom-revisions.patch', 'cps2-mshvsf-performance.patch',
                'cps2-paint-worker-predecoded.patch', 'cps2-vblank-render-scope.patch',
                'cps2-palette-word-reuse.patch', 'cps2-xmen-one-frame-pipeline.patch', 'cps2-scanlines-pipeline-scope.patch',
            ))
        if core=='neogeo':
            patches.extend(ROOT/'games/cores'/name for name in ('neogeo-rom-revisions.patch','neogeo-rom-memory.patch','neogeo-c68k-stop.patch','neogeo-deferred-render.patch', 'neogeo-svc-paced.patch', 'neogeo-power-raster.patch'))
            if neogeo_sprite_codec:
                patches.append(ROOT/'games/cores/neogeo-compressed-sprites.patch')
            for name in ('neogeo-raster-timeline.patch', 'neogeo-raster-compact.patch',
                         'neogeo-raster-visibility-cache.patch'):
                raster_patch = ROOT/'games/cores'/name
                if raster_patch.is_file():
                    patches.append(raster_patch)
        fba_patch_inputs[core]=[path.read_bytes() for path in patches]
        fba_modified_files[core]=list(dict.fromkeys(
            line[len(b'+++ b/'):].decode('ascii')
            for patch in fba_patch_inputs[core]
            for line in patch.split(b'\n')
            if line.startswith(b'+++ b/')))
        fba_runtime_files[core]={name:hashlib.sha256((ROOT/'games'/name).read_bytes()).hexdigest() for name in runtime_names}
        if core in ('cps1','cps2'):
            fba_runtime_files[core]['magicbox_async_display.h']=hashlib.sha256((ROOT/'games/cores/cps2-async-display.h').read_bytes()).hexdigest()
        frontend = 'atari' if core == 'cps3' else core
        fba_runtime_files[core]['native-frontend.cpp']=hashlib.sha256((ROOT/'games/cores'/(frontend+'-frontend.cpp')).read_bytes()).hexdigest()
        if core=='neogeo' and neogeo_sprite_codec:
            for name in ('neo-compressed-sprites.h',*neogeo_sprite_codec.get('hot_page_headers',['neo-hot-pages.h'])):
                fba_runtime_files[core][name]=hashlib.sha256((ROOT/'games/cores'/name).read_bytes()).hexdigest()
        if core in ('cps1','cps2'):fba_runtime_files[core]['src/cpu/c68k/c68k.gcda']=hashlib.sha256((ROOT/'games/cores'/(core+'-c68k.gcda')).read_bytes()).hexdigest()
        if core=='sega':
            for cpu in ('c68k','cz80'):fba_runtime_files[core]['src/cpu/'+cpu+'/'+cpu+'.gcda']=hashlib.sha256((ROOT/'games/cores'/('sega-'+cpu+'.gcda')).read_bytes()).hexdigest()
            fba_runtime_files[core]['src/burn/snd/magicbox_ymclock.h']=hashlib.sha256((ROOT/'games/sega/magicbox_ymclock.h').read_bytes()).hexdigest()
        for name in ('gameprotocol.h','presentprotocol.h','gamepad.h','gamepaddetect.h'):
            fba_runtime_files[core][name]=hashlib.sha256((ROOT/'enigma2/lib/magicbox'/name).read_bytes()).hexdigest()
    for row in upstream_games:
        core=row['name'].removeprefix('fbalpha2012_')
        source_archive=ROOT/'.local/games-sources'/(row['name']+'.tar.gz')
        assert hashlib.sha256(source_archive.read_bytes()).hexdigest()==row['archive_sha256']
        with tempfile.TemporaryDirectory(prefix='magicbox-fba-proof-') as temporary:
            with tarfile.open(source_archive) as archive:archive.extractall(temporary,filter='data')
            source=next(Path(temporary).iterdir())
            subdir=row.get('source_subdir','')
            if subdir:source=source/subdir
            for patch in fba_patch_inputs[core]:
                subprocess.run(['patch','-p1','--batch'],cwd=source,input=patch,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,check=True)
            fba_patched_files[core]={relative:hashlib.sha256((source/relative).read_bytes()).hexdigest() for relative in fba_modified_files[core]}
        fba_source_roots[core]=('fbalpha2012-'+row['revision']+'/'+subdir) if subdir else 'git'
        if core in ('sega','atari','cps3'):fba_runtime_files[core]['Makefile.magicbox']=hashlib.sha256((ROOT/('games/'+core+'/Makefile')).read_bytes()).hexdigest()
    computer_runtime_files={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in (ROOT/'meta-magicbox/recipes-games/computers/files').iterdir() if p.is_file() and p.suffix in ('.cpp','.h')}
    computer_sources={}
    import tempfile
    for core in ('amiga','c64'):
        row=next(r for r in json.loads((ROOT/'games/computers/upstream.json').read_text()) if r['core']==core)
        source_archive=ROOT/'.local/retro-sources'/(core+'-'+row['revision']+'.tar.gz')
        assert hashlib.sha256(source_archive.read_bytes()).hexdigest()==row['archive_sha256']
        with tempfile.TemporaryDirectory(prefix='magicbox-computer-proof-') as temporary:
            with tarfile.open(source_archive) as archive:archive.extractall(temporary,filter='data')
            source=next(Path(temporary).iterdir())
            patches = [core+'-native.patch']
            if core == 'c64':
                patches.append('c64-pal-frame-start.patch')
            for patch in patches:
                subprocess.run(['patch','-p1','--batch'],cwd=source,input=(ROOT/'games/computers'/patch).read_bytes(),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,check=True)
            computer_sources[core]={p.relative_to(source).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in source.rglob('*') if p.is_file()}
    result = subprocess.run(command,
                            input=json.dumps(dict(files=files, output=remote,enigma2_revision=frozen["enigma2"],computer_sources=computer_sources,computer_source_roots={'amiga':'sf2000-uae-amiga-emulator','c64':'frodo-libretro'},computer_runtime_files=computer_runtime_files,amiga_pgo_sha256=hashlib.sha256((ROOT/'games/computers/amiga-famec.gcda').read_bytes()).hexdigest(),computer_profiles_sha256=hashlib.sha256((ROOT/'games/computers/startpoints.tsv').read_bytes()).hexdigest(),game_files=game_files,fba_sources=fba_sources,fba_modified_files=fba_modified_files,fba_patched_files=fba_patched_files,fba_source_roots=fba_source_roots,fba_runtime_files=fba_runtime_files,
                                game_work_versions=game_work_versions,presenter_work_version=game_work_versions.pop('magicbox-present'),neogeo_sprite_codec=neogeo_sprite_codec,gamepad_driver_files={name:hashlib.sha256((ROOT/'meta-magicbox/recipes-games/magicbox-gamepads/files'/name).read_bytes()).hexdigest() for name in ('Makefile','magicbox-gamepads.conf')},presenter_files={name:hashlib.sha256((ROOT/'games/presenter'/name).read_bytes()).hexdigest() for name in ('magicbox_present.c','present_protocol.h','present_sequence.h','present-ack-history.h','scanlines.h','Makefile')})),
                            capture_output=True, text=True, check=True)
    metadata = json.loads(result.stdout)
    out = ROOT / "private" / ("nostalji-native-" + datetime.now().strftime("%Y%m%d-%H%M%S"))
    out.mkdir(mode=0o700)
    names=["enigma2", "symbols.txt", "abi.txt"]
    names += sorted({row['filename'] for row in metadata['branding_payloads']})
    for row in metadata['game_payloads']:
        names += [row['filename']] + ([] if row.get('text') else [row['filename']+'.abi.txt'])
    for name in names:
        command = ['docker', 'cp', container + ':' + remote + '/' + name, str(out / name)] if container else [
            "scp", "-F", str(ROOT / "build-vm/macos/ssh_config"),
            "magicbox-build-mac:" + remote + "/" + name, str(out / name)]
        subprocess.run(command, check=True)
    core = (out / "enigma2").read_bytes()
    abi = (out / "abi.txt").read_text()
    symbols = (out / "symbols.txt").read_text()
    if (core[:7] != b"\x7fELF\x01\x01\x01" or struct.unpack_from("<HH", core, 16) != (2, 8)
            or not all(value in abi for value in ("MIPS32", "Hard float", "o32")) or "libasan" in abi):
        raise RuntimeError("Unexpected target ABI")
    if ('eMagicBoxApplication::start()' not in symbols or 'Py_Initialize' in symbols or 'PyInit__enigma' in symbols):
        raise RuntimeError('Native application entry or disabled Python startup check failed')
    for row in metadata['branding_payloads']:
        if hashlib.sha256((out/row['filename']).read_bytes()).hexdigest()!=row['sha256']:
            raise RuntimeError('Packaged identity payload differs: '+row['target'])
    for row in metadata['game_payloads']:
        data=(out/row['filename']).read_bytes()
        if row.get('text'):
            if hashlib.sha256(data).hexdigest()!=row['sha256']:raise RuntimeError('Text payload hash differs')
            if row['target']=='/etc/modules-load.d/magicbox-gamepads.conf':
                if data!=b'magicbox_xpad\n':raise RuntimeError('Gamepad autoload configuration differs')
            elif row['target'] not in ('/usr/share/licenses/magicbox-fba-atari/license.txt','/usr/share/licenses/magicbox-fba-atari/magicbox-fbneo-license.txt') or not data:
                raise RuntimeError('Unexpected text payload')
            continue
        abi=(out/(row['filename']+'.abi.txt')).read_text()
        if (hashlib.sha256(data).hexdigest()!=row['sha256'] or data[:7]!=b'\x7fELF\x01\x01\x01'
                or struct.unpack_from('<H',data,18)[0]!=8
                or struct.unpack_from('<I',data,36)[0]&0xf0000000!=0x50000000
                or not all(value in abi for value in (('MIPS32','o32') if row['filename'].endswith('.ko') else ('MIPS32','Hard float','o32')))):
            raise RuntimeError('Unexpected games payload or MIPS32r1 ABI: '+row['filename'])
    provider = json.loads((ROOT / 'private/macos-nostalji/cpp-live-provider-contract.json').read_text())
    handoff = json.loads((ROOT / 'handoff/HANDOFF_STATE.json').read_text())
    if (provider.get('passed') is not True
            or provider.get('model_sha256') != hashlib.sha256((ROOT / 'enigma2/lib/magicbox/model.cpp').read_bytes()).hexdigest()
            or provider.get('source_account_sha256') != handoff['nostalji_device_stage']['sha256']):
        raise RuntimeError('The current native model must match the authenticated provider playlist')
    record = dict(collected_at=datetime.now(timezone.utc).isoformat(),
                  sha256=hashlib.sha256(core).hexdigest(), bytes=len(core),
                  runtime="cpp", python_bridge=False, python_startup_enabled=False, swig_module_built=False,
                  files=files, layer_files=frozen["files"], local_build_status=status, source_inputs=inputs,
                  host_checks_passed=True, receiver_playback_verified=False, target_abi_verified=True, native_entry_verified=True,
                  local_pc_build=True, package_payload_verified=True, live_provider_contract_verified=True,
                  full_image_rebuilt=False, **metadata)
    (out / "collection.json").write_text(json.dumps(record, indent=2) + "\n")
    (ROOT / "private/nostalji-active-build.json").write_text(
        json.dumps(dict(output=str(out), collection=str(out / "collection.json")), indent=2) + "\n")
    print(json.dumps(dict(collected=True, directory=str(out), sha256=record["sha256"],
                          target_abi_verified=True, native_entry_verified=True)))


if __name__ == "__main__":
    collect()
