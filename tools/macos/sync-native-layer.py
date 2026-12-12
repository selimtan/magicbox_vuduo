"""Regenerate the native patch from the readable snapshot and pinned pristine TAR."""
from pathlib import Path
import hashlib,json,os,shutil,subprocess,tarfile,tempfile
root=Path(__file__).resolve().parents[2]
manifest=json.loads((root/'source-manifest.json').read_text(encoding='utf-8'))
upstream=root/'handoff/upstream'
index=json.loads((upstream/'index.json').read_text(encoding='utf-8'))
record=index['enigma2']
if record['revision']!=manifest['enigma2']: raise SystemExit('Upstream revision differs')
archive=upstream/record['file']
if hashlib.sha256(archive.read_bytes()).hexdigest()!=record['sha256']: raise SystemExit('Upstream TAR hash differs')
def git(directory,*args):
    return subprocess.check_output(['git','-c','core.autocrlf=false','-c','core.filemode=true','-c','core.quotePath=true',*args],cwd=directory)
with tempfile.TemporaryDirectory(prefix='magicbox-native-patch-') as temporary:
    work=Path(temporary)
    with tarfile.open(archive,'r:') as source: source.extractall(work,filter='data')
    git(work,'init','-q')
    git(work,'add','-A')
    git(work,'-c','user.name=Magic Box snapshot','-c','user.email=snapshot@localhost','commit','-q','-m','Pinned pristine source')
    tracked=git(work,'ls-files','-z').split(b'\0')
    current=root/'enigma2'
    for raw in tracked:
        if not raw: continue
        relative=os.fsdecode(raw)
        if not os.path.lexists(current/relative): (work/relative).unlink()
    for source in current.rglob('*'):
        relative=source.relative_to(current)
        if '.git' in relative.parts or '__pycache__' in relative.parts or source.name == '.DS_Store' or source.suffix in ('.pyc','.pyo'): continue
        target=work/relative
        if source.is_dir() and not source.is_symlink(): target.mkdir(parents=True,exist_ok=True);continue
        if target.is_symlink() or (target.exists() and source.is_symlink()): target.unlink()
        target.parent.mkdir(parents=True,exist_ok=True)
        if source.is_symlink(): target.symlink_to(os.readlink(source))
        else: shutil.copy2(source,target)
    git(work,'add','-A')
    patch=(b'Subject: [PATCH] Integrate Magic Box as the native Enigma2 home\n'
           b'Upstream-Status: Inappropriate [product-specific user interface]\n\n'
           +git(work,'diff','--cached','--binary','--no-ext-diff','HEAD'))
target=root/'meta-magicbox/recipes-openpli/enigma2/files/magicbox-native.patch'
target.write_bytes(patch)
manifest['patch_sha256']=hashlib.sha256(patch).hexdigest()
game_files=root/'meta-magicbox/recipes-games/magicbox-games/files'
game_files.mkdir(parents=True,exist_ok=True)
for name in ('frontend.cpp','libretro.h','indexed.h','core-video.h','Makefile'):
    shutil.copy2(root/'games'/name,game_files/name)
shutil.copy2(root/'enigma2/lib/magicbox/gameprotocol.h',game_files/'gameprotocol.h')
shutil.copy2(root/'enigma2/lib/magicbox/gamecatalog.h',game_files/'gamecatalog.h')
# Reproducible native engines and presenter must track the readable sources.
fba_files=root/'meta-magicbox/recipes-games/fba/files'
arcade_files=root/'meta-magicbox/recipes-games/arcade/files'
arcade_files.mkdir(parents=True,exist_ok=True)
shutil.copy2(root/'games/arcade/mame2003-plus-classic.patch',arcade_files/'mame2003-plus-classic.patch')
for core in ('cps1','cps2','neogeo','sega','atari'):
    for suffix in ('frontend.cpp','optimized.patch'):
        shutil.copy2(root/'games/cores'/(core+'-'+suffix),fba_files/(core+'-'+suffix))
for name in (
    'cps1-rom-revisions.patch', 'cps1-direct-rgb.patch', 'cps1-empty-priority.patch', 'cps1-sprite-bounds.patch', 'cps1-knights-indexed-pairs.patch', 'cps1-cworld-frame-pipeline.patch', 'cps1-render-canvas.patch',
    'cps2-async-display.h', 'cps2-vsync-queue.patch', 'cps2-rom-revisions.patch', 'cps2-mshvsf-performance.patch',
    'cps2-paint-worker-predecoded.patch',
    'cps2-vblank-render-scope.patch',
    'cps2-palette-word-reuse.patch',
    'cps2-xmen-one-frame-pipeline.patch',
    'cps2-scanlines-pipeline-scope.patch',
    'neogeo-rom-revisions.patch', 'neogeo-rom-memory.patch', 'neogeo-c68k-stop.patch',
    'neogeo-deferred-render.patch', 'neogeo-svc-paced.patch', 'neogeo-power-raster.patch',
    'arcade-buttons.h', 'cps1-action-buttons.patch', 'cps2-action-buttons.patch',
    'neogeo-action-buttons.patch', 'neogeo-test240p.patch', 'fba2012-action-buttons.patch',
):
    shutil.copy2(root/'games/cores'/name,fba_files/name)
for core in ('sega','atari'):
    shutil.copy2(root/('games/'+core+'/Makefile'),fba_files/('Makefile.'+core))
shutil.copy2(root/'games/cps3/Makefile', fba_files/'Makefile.cps3')
shutil.copy2(root/'games/cores/cps3-optimized.patch', fba_files/'cps3-optimized.patch')
shutil.copy2(root/'games/cores/cps1-c68k.gcda',fba_files/'cps1-c68k.gcda')
shutil.copy2(root/'games/cores/cps2-c68k.gcda',fba_files/'cps2-c68k.gcda')
for cpu in ('c68k','cz80'):
    shutil.copy2(root/'games/cores'/('sega-'+cpu+'.gcda'),fba_files/('sega-'+cpu+'.gcda'))
for name in ('magicbox_audioclock.h','libretro.h','core-video.h','magicbox_async_display.h','magicbox_direct_display.h','magicbox_resample.h','magicbox_schedule.h'):
    shutil.copy2(root/'games'/name,fba_files/name)
for name in ('gameprotocol.h','presentprotocol.h'):
    shutil.copy2(root/'enigma2/lib/magicbox'/name,fba_files/name)
for name in ('gamepad.h','gamepaddetect.h'):
    shutil.copy2(root/'enigma2/lib/magicbox'/name,fba_files/name)
presenter=root/'meta-magicbox/recipes-games/magicbox-present/files'
for name in ('magicbox_present.c','present_protocol.h','present_sequence.h','present-ack-history.h','scanlines.h','scart-240p.h','scart-240p-profile.h','Makefile'):
    shutil.copy2(root/'games/presenter'/name,presenter/name)
computers=root/'meta-magicbox/recipes-games/computers/files'
computers.mkdir(parents=True,exist_ok=True)
shutil.copy2(root/'games/computers/frontend.cpp',computers/'frontend.cpp')
for name in (
    'amiga-prepared-runtime.patch', 'amiga-prepared-banks.patch', 'amiga-batman-famec.gcda',
    'amiga-batman-audio.gcda', 'amiga-batman-blitter.gcda', 'amiga-batman-custom.gcda', 'amiga-batman-drawing.gcda',
    'megadrive-frontend.patch', 'megadrive-indexed.patch', 'megadrive-launch.cpp',
    'megadrive-frame-core.patch', 'megadrive-frame-frontend.patch', 'megadrive-frame-lease.h',
    'megadrive-pete-pgo.tar.gz', 'megadrive-skidmarks-pgo.tar.gz',
    'c64-pal-frame-start.patch',
):
    shutil.copy2(root/'games/computers'/name,computers/name)
shutil.copy2(root/'games/computers/openbor_launch.h',computers/'openbor_launch.h')
shutil.copy2(root/'games/computers/quickstart.h',computers/'quickstart.h')
shutil.copy2(root/'games/computers/audioclock.h',computers/'audioclock.h')
shutil.copy2(root/'games/computers/startpoints.tsv',computers/'startpoints.tsv')
shutil.copy2(root/'games/computers/amiga-famec.gcda',computers/'amiga-famec.gcda')
shutil.copy2(game_files/'COPYING',computers/'COPYING')
for name in ('magicbox_audioclock.h','libretro.h','core-video.h','magicbox_async_display.h','magicbox_direct_display.h','magicbox_resample.h','magicbox_schedule.h'):
    shutil.copy2(root/'games'/name,computers/name)
for name in ('gameprotocol.h','presentprotocol.h','gamepad.h','gamepaddetect.h'):
    shutil.copy2(root/'enigma2/lib/magicbox'/name,computers/name)
for core in ('amiga','c64'):
    shutil.copy2(root/'games/computers'/(core+'-native.patch'),computers/(core+'-native.patch'))
manifest['files']=[]
for p in sorted((root/'meta-magicbox').rglob('*')):
    if p.is_file() and p.name != '.DS_Store' and '__pycache__' not in p.parts and p.suffix not in ('.pyc','.pyo'):
        data=p.read_bytes()
        manifest['files'].append({'path':p.relative_to(root).as_posix(),'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest()})
(root/'source-manifest.json').write_bytes((json.dumps(manifest,indent=2)+'\n').encode())
print(json.dumps({'native_patch_sha256':manifest['patch_sha256'],'layer_files':len(manifest['files']),'build_started':False}))
