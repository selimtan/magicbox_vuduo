"""Build reproducible native MIPS games in the existing Ubuntu 20.04 guest.
Run inside magicbox-vuduo-build20; macOS is only the source/copy host.
"""
from pathlib import Path
import argparse,hashlib,json,shutil,subprocess,tarfile,os

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()

def build_sprite_codec(spec, sources, repository, destination, compiler, flags, log):
    checkout = destination / 'lz4'
    checkout.mkdir()
    git = ['git', '-C', str(checkout)]
    subprocess.run([*git, 'init', '-q'], stdout=log, stderr=subprocess.STDOUT, check=True)
    subprocess.run([*git, 'fetch', '-q', '--depth=1', repository or spec['url'], spec['revision']],
                   stdout=log, stderr=subprocess.STDOUT, check=True)
    subprocess.run([*git, 'checkout', '-q', '--detach', 'FETCH_HEAD'], stdout=log, stderr=subprocess.STDOUT, check=True)
    assert subprocess.check_output([*git, 'rev-parse', 'HEAD'], text=True).strip() == spec['revision']
    patch_file = sources / 'meta-magicbox/recipes-games/fba/files/lz4-CVE-2021-3520.patch'
    subprocess.run(['patch', '-p1', '--fuzz=0', '--batch'], input=patch_file.read_bytes(), cwd=checkout,
                   stdout=log, stderr=subprocess.STDOUT, check=True)
    library = checkout / 'lib'
    for name, digest in spec['patched_files'].items():
        assert sha(library / name) == digest, name
    subprocess.run([str(compiler) + '-gcc', *flags, '-O3', '-flto', '-fno-pic', '-mno-shared',
                    '-c', str(library / 'lz4.c'), '-o', 'neo-lz4.o'], cwd=destination,
                   stdout=log, stderr=subprocess.STDOUT, check=True)
    for name in ('neo-compressed-sprites.h', *spec.get('hot_page_headers', ['neo-hot-pages.h'])):
        shutil.copy2(sources / 'games/cores' / name, destination / name)
    return ['-I' + str(library), '-DMB_NEO_COMPRESSED_BLOCK=4096', '-DMB_NEO_COMPRESSED_PREFILL=1']

def main():
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--source',type=Path,required=True)
 parser.add_argument('--archives',type=Path,default=Path('/home/builder/magicbox-games-work'))
 parser.add_argument('--output',type=Path,required=True)
 parser.add_argument('--sdk',type=Path,default=Path('/home/builder/magicbox-games-toolchain'))
 parser.add_argument('--lz4-repository',help='Reuse a local Git repository containing the pinned LZ4 revision')
 a=parser.parse_args()
 assert os.uname().sysname=='Linux'
 sources=a.source;output=a.output;output.mkdir(exist_ok=True,parents=True)
 compiler=a.sdk/'recipe-sysroot-native/usr/bin/mipsel-oe-linux/mipsel-oe-linux'
 common=['--sysroot='+str(a.sdk/'recipe-sysroot'),'-march=mips32','-mabi=32','-mhard-float','-EL']
 rows=[]
 for upstream in json.loads((sources/'games/upstream.json').read_text()):
  core=upstream['name'].removeprefix('fbalpha2012_') if hasattr(str,'removeprefix') else upstream['name'][len('fbalpha2012_'):]
  archive=a.archives/(upstream['name']+'.tar.gz')
  assert sha(archive)==upstream['archive_sha256']
  dest=output/core;assert not dest.exists(),str(dest)
  temporary=output/(core+'-extract');temporary.mkdir()
  with tarfile.open(archive) as tar:
   for m in tar.getmembers():
    assert not Path(m.name).is_absolute() and '..' not in Path(m.name).parts and (m.isfile() or m.isdir()),m.name
   tar.extractall(temporary)
  root=list(temporary.iterdir());assert len(root)==1
  root[0].rename(dest);temporary.rmdir()
  if upstream.get('source_subdir'):dest=dest/upstream['source_subdir']
  with (sources/'games/cores'/(core+'-optimized.patch')).open('rb') as patch:
   subprocess.run(['patch','-p1','--fuzz=0','--batch'],stdin=patch,cwd=dest,stdout=subprocess.DEVNULL,check=True)
  for name in ['magicbox_audioclock.h','libretro.h','core-video.h','magicbox_direct_display.h','magicbox_async_display.h','magicbox_resample.h','magicbox_schedule.h']:
   shutil.copy2(sources/'games'/name,dest/name)
  if core in ('cps1','cps2'):
   patches=('cps1-rom-revisions.patch','cps1-direct-rgb.patch','cps1-empty-priority.patch','cps1-sprite-bounds.patch', 'cps1-knights-indexed-pairs.patch', 'cps1-cworld-frame-pipeline.patch', 'cps1-render-canvas.patch') if core=='cps1' else (
    'cps2-vsync-queue.patch', 'cps2-rom-revisions.patch', 'cps2-mshvsf-performance.patch',
    'cps2-paint-worker-predecoded.patch', 'cps2-vblank-render-scope.patch',
    'cps2-palette-word-reuse.patch', 'cps2-xmen-one-frame-pipeline.patch', 'cps2-scanlines-pipeline-scope.patch',
   )
   for name in patches:
    with (sources/'games/cores'/name).open('rb') as patch:
     subprocess.run(['patch','-p1','--fuzz=0','--batch'],stdin=patch,cwd=dest,stdout=subprocess.DEVNULL,check=True)
   shutil.copy2(sources/'games/cores/cps2-async-display.h',dest/'magicbox_async_display.h')
  if core=='neogeo':
   patches=('neogeo-rom-revisions.patch','neogeo-rom-memory.patch','neogeo-c68k-stop.patch','neogeo-deferred-render.patch', 'neogeo-svc-paced.patch', 'neogeo-power-raster.patch')
   if 'sprite_codec' in upstream:
    patches+=('neogeo-compressed-sprites.patch',)
   patches+=tuple(name for name in ('neogeo-raster-timeline.patch','neogeo-raster-compact.patch',
                                   'neogeo-raster-visibility-cache.patch', 'neogeo-catalog-memory.patch', 'neogeo-test240p.patch')
                  if (sources/'games/cores'/name).is_file())
   for name in patches:
    with (sources/'games/cores'/name).open('rb') as patch:
     subprocess.run(['patch','-p1','--fuzz=0','--batch'],stdin=patch,cwd=dest,stdout=subprocess.DEVNULL,check=True)
  button_patch = ('fba2012' if core in ('sega','atari','cps3') else core) + '-action-buttons.patch'
  with (sources/'games/cores'/button_patch).open('rb') as patch:
   subprocess.run(['patch','-p1','--fuzz=0','--batch'],stdin=patch,cwd=dest,stdout=subprocess.DEVNULL,check=True)
  shutil.copy2(sources/'games/cores/arcade-buttons.h',dest/'arcade-buttons.h')
  for name in ['gameprotocol.h','presentprotocol.h','gamepad.h','gamepaddetect.h']:
   shutil.copy2(sources/'enigma2/lib/magicbox'/name,dest/name)
  frontend = 'atari' if core == 'cps3' else core
  shutil.copy2(sources/'games/cores'/(frontend+'-frontend.cpp'),dest/'native-frontend.cpp')
  if core in ('cps1','cps2','sega'):
   assert subprocess.check_output([str(compiler)+'-gcc','-dumpfullversion'],text=True).strip()=='10.3.0','Retrain the CPU profile for this compiler'
   for cpu in (('c68k','cz80') if core=='sega' else ('c68k',)):
    shutil.copy2(sources/'games/cores'/(core+'-'+cpu+'.gcda'),dest/('src/cpu/'+cpu+'/'+cpu+'.gcda'))
  flags=common+([] if core=='cps2' else ['-DBUILD_C68K','-I'+str(dest/'src/cpu/c68k')])
  with (output/(core+'.log')).open('w') as log:
   if core in ('sega','atari','cps3'):
    shutil.copy2(sources/('games/'+core+'/Makefile'),dest/'Makefile.magicbox')
    subprocess.run(['make','-j1','-f','Makefile.magicbox','CC='+str(compiler)+'-gcc '+' '.join(common),'CXX='+str(compiler)+'-g++ '+' '.join(common)],cwd=dest,stdout=log,stderr=subprocess.STDOUT,check=True)
   else:
    extra_link=''
    if core=='neogeo' and 'sprite_codec' in upstream:
     flags+=build_sprite_codec(upstream['sprite_codec'],sources,a.lz4_repository,dest,compiler,common,log)
     extra_link=' neo-lz4.o'
    subprocess.run([str(compiler)+'-g++',*flags,'-O3','-flto','-fno-pic','-mno-shared','-std=gnu++17','-pthread','-c','native-frontend.cpp','-o','native-frontend.o'],cwd=dest,stdout=log,stderr=subprocess.STDOUT,check=True)
    subprocess.run(['make','-j1','-f','makefile.libretro','platform=unix','EMU_C68K=1','fpic=-fno-pic -mno-shared','SHARED=-no-pie','CC='+str(compiler)+'-gcc '+' '.join(flags),'CXX='+str(compiler)+'-g++ '+' '.join(flags)+' -std=gnu++11 -fpermissive','AR='+str(compiler)+'-gcc-ar','LDFLAGS=-O3 -flto=1 -fno-pic -mno-shared -ldl -pthread'+extra_link],cwd=dest,stdout=log,stderr=subprocess.STDOUT,check=True)
  binary=dest/('magicbox-game-'+core if core in ('sega','atari','cps3') else upstream['name']+'_libretro.so')
  subprocess.run([str(compiler)+'-strip','--strip-unneeded',str(binary)],check=True)
  final=output/('magicbox-game-'+core);shutil.copy2(binary,final)
  rows.append(dict(core=core,path=str(final),sha256=sha(final),bytes=final.stat().st_size,upstream=upstream['revision']))
  (output/'result.json').write_text(json.dumps(dict(complete=False,engines=rows),indent=2)+'\n')
  print('NATIVE_ENGINE_BUILT',core,sha(final),flush=True)
 (output/'result.json').write_text(json.dumps(dict(complete=True,engines=rows),indent=2)+'\n')
if __name__=='__main__':main()
