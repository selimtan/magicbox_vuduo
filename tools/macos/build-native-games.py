"""Build reproducible native MIPS games in the existing Ubuntu 20.04 guest.
Run inside magicbox-vuduo-build20; macOS is only the source/copy host.
"""
from pathlib import Path
import argparse,hashlib,json,shutil,subprocess,tarfile,os

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--source',type=Path,required=True)
 parser.add_argument('--archives',type=Path,default=Path('/home/builder/magicbox-games-work'))
 parser.add_argument('--output',type=Path,required=True)
 parser.add_argument('--sdk',type=Path,default=Path('/home/builder/magicbox-games-toolchain'))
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
  with (sources/'games/cores'/(core+'-optimized.patch')).open('rb') as patch:
   subprocess.run(['patch','-p1','--fuzz=0','--batch'],stdin=patch,cwd=dest,stdout=subprocess.DEVNULL,check=True)
  for name in ['libretro.h','core-video.h','magicbox_direct_display.h','magicbox_async_display.h','magicbox_resample.h','magicbox_schedule.h']:
   shutil.copy2(sources/'games'/name,dest/name)
  for name in ['gameprotocol.h','presentprotocol.h']:
   shutil.copy2(sources/'enigma2/lib/magicbox'/name,dest/name)
  shutil.copy2(sources/'games/cores'/(core+'-frontend.cpp'),dest/'native-frontend.cpp')
  flags=common+([] if core=='cps2' else ['-DBUILD_C68K','-I'+str(dest/'src/cpu/c68k')])
  with (output/(core+'.log')).open('w') as log:
   subprocess.run([str(compiler)+'-g++',*flags,'-O3','-flto','-fno-pic','-mno-shared','-std=gnu++17','-pthread','-c','native-frontend.cpp','-o','native-frontend.o'],cwd=dest,stdout=log,stderr=subprocess.STDOUT,check=True)
   subprocess.run(['make','-j1','-f','makefile.libretro','platform=unix','EMU_C68K=1','fpic=-fno-pic -mno-shared','SHARED=-no-pie','CC='+str(compiler)+'-gcc '+' '.join(flags),'CXX='+str(compiler)+'-g++ '+' '.join(flags)+' -std=gnu++11 -fpermissive','AR='+str(compiler)+'-gcc-ar','LDFLAGS=-O3 -flto=1 -fno-pic -mno-shared -ldl -pthread'],cwd=dest,stdout=log,stderr=subprocess.STDOUT,check=True)
  binary=dest/(upstream['name']+'_libretro.so')
  subprocess.run([str(compiler)+'-strip','--strip-unneeded',str(binary)],check=True)
  final=output/('magicbox-game-'+core);shutil.copy2(binary,final)
  rows.append(dict(core=core,path=str(final),sha256=sha(final),bytes=final.stat().st_size,upstream=upstream['revision']))
  (output/'result.json').write_text(json.dumps(dict(complete=False,engines=rows),indent=2)+'\n')
  print('NATIVE_ENGINE_BUILT',core,sha(final),flush=True)
 (output/'result.json').write_text(json.dumps(dict(complete=True,engines=rows),indent=2)+'\n')
if __name__=='__main__':main()
