"""Bundle pinned upstream source plus the exact public Magic Box build inputs.

Run locally. The account reference is used only to reject accidental private
strings before compression; neither the reference nor its values are bundled.
No build VM, SSH state, private snapshot, receiver cache or updater key is bundled.
"""
import argparse
from datetime import datetime, timezone
import gzip
import hashlib
import importlib.util
import io
import json
from pathlib import Path, PurePosixPath
import subprocess
import tarfile
import tempfile

ROOT=Path(__file__).resolve().parents[1]
BUILD_SCRIPTS=('vm-setup-build.sh','sync-layer.py','verify-image.py','check-native-integration.sh','check-native-syntax.sh')


def digest(path):
    result=hashlib.sha256()
    with path.open('rb') as stream:
        while block:=stream.read(1024*1024):
            result.update(block)
    return result.hexdigest()


def package(output,account):
    output=output.resolve()
    if output.exists() or output.with_suffix(output.suffix+'.partial').exists():
        raise ValueError('Refusing to overwrite an existing source artifact')
    spec=importlib.util.spec_from_file_location('privacy_tools',ROOT/'scripts/audit-rootfs-privacy.py')
    privacy=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(privacy)
    patterns=privacy.account_patterns(account)
    manifest=json.loads((ROOT/'source-manifest.json').read_text())
    members=[]

    def scan(payload):
        for label,needle in patterns:
            if needle in payload or (label=='provider_host' and needle.lower() in payload.lower()):
                raise ValueError('Private '+label+' found in a public source input')

    def add_bytes(archive,name,payload,mode=0o644):
        assert not name.startswith('/') and '..' not in PurePosixPath(name).parts
        scan(payload)
        entry=tarfile.TarInfo('magicbox-os-2.0.0/'+name)
        entry.mode=mode
        entry.size=len(payload)
        entry.mtime=0
        archive.addfile(entry,io.BytesIO(payload))
        members.append({'path':name,'bytes':len(payload),'sha256':hashlib.sha256(payload).hexdigest()})

    output.parent.mkdir(parents=True,exist_ok=True)
    partial=output.with_suffix(output.suffix+'.partial')
    try:
        with tempfile.TemporaryDirectory(prefix='magicbox-public-source-') as temporary:
            base=Path(temporary)
            with partial.open('xb') as destination, gzip.GzipFile(fileobj=destination,mode='wb',mtime=0) as compressed, tarfile.open(fileobj=compressed,mode='w|') as archive:
                for directory,key in (('enigma2','enigma2'),('openpli-oe-core','oe_core'),('EnhancedMovieCenter','enhancedmoviecenter'),('servicemp3','servicemp3')):
                    revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT/directory,text=True).strip()
                    if revision!=manifest[key]:
                        raise ValueError('Upstream source revision differs from the public manifest')
                    pristine=base/(directory+'.tar')
                    with pristine.open('xb') as stream:
                        subprocess.run(['git','-c','core.autocrlf=false','archive','--format=tar','HEAD'],cwd=ROOT/directory,stdout=stream,check=True)
                    with tarfile.open(pristine,'r:') as upstream:
                        for entry in upstream:
                            scan((entry.name+'\n'+entry.linkname).encode())
                            if entry.isfile():
                                scan(upstream.extractfile(entry).read())
                    add_bytes(archive,'upstream/'+directory+'-'+revision+'.tar',pristine.read_bytes())
                patch=ROOT/'meta-magicbox/recipes-openpli/enigma2/files/magicbox-native.patch'
                if digest(patch)!=manifest['patch_sha256']:
                    raise ValueError('Native patch differs from the public source manifest')
                for entry in manifest['files']:
                    path=ROOT/entry['path']
                    if not path.is_file() or path.is_symlink() or path.stat().st_size!=entry['bytes'] or digest(path)!=entry['sha256']:
                        raise ValueError('A public layer input differs from its source manifest')
                    add_bytes(archive,entry['path'],path.read_bytes(),0o755 if path.name=='bootlogo' else 0o644)
                for name in BUILD_SCRIPTS:
                    add_bytes(archive,'scripts/'+name,(ROOT/'scripts'/name).read_bytes(),0o755 if name.endswith('.sh') else 0o644)
                add_bytes(archive,'source-manifest.json',(ROOT/'source-manifest.json').read_bytes())
                add_bytes(archive,'README.md',(ROOT/'README.md').read_bytes())
                instructions='''Magic Box OS 2.0.0 source inputs for the original Vu+ Duo

The four upstream TAR files are full pinned Git archives. The public layer
contains the Enigma2 native patch and the image/configuration recipes. Its
manifest records every layer file and every official BSP/submodule revision.
No personal IPTV account, favorites, build disk or server key is included.

This archive is source, not a flashable receiver image. It contains the full
Enigma2, EMC and servicemp3 source and the OpenPLi build metadata; other package sources are
fetched by the pinned upstream recipes, not vendored into this archive.

Build in a dedicated supported Ubuntu 20.04 environment with the packages
listed in scripts/vm-setup-build.sh and sufficient disk/RAM. Put this archive's
contents in $HOME/magicbox-source. For an offline base checkout, unpack the
OpenPLi upstream TAR into $HOME/openpli-oe-core and initialize Git at the
recorded official revision before using the helper; otherwise let the helper
clone the pinned official repository and its BSP submodules normally.
Run: MAGICBOX_DEPS_READY=1 MAGICBOX_BUILD_TARGET=magicbox-image bash $HOME/magicbox-source/scripts/vm-setup-build.sh
The helper selects MACHINE=vuduo and builds magicbox-image. The standard
Enigma2 recipe fetches its pinned official source and applies the native patch.

See the upstream COPYING files and the font's OFL.txt. Preserve their notices
when distributing modifications. Image boot and receiver performance testing
are separate from this source archive's integrity/privacy checks.
'''
                add_bytes(archive,'BUILD.txt',instructions.encode())
                record={'created_at':datetime.now(timezone.utc).isoformat(),'version':'2.0.0','machine':'vuduo',
                        'native_patch_sha256':manifest['patch_sha256'],'private_reference_not_bundled':True,'files':members.copy()}
                add_bytes(archive,'bundle-manifest.json',(json.dumps(record,indent=2)+'\n').encode())
            partial.rename(output)
    finally:
        partial.unlink(missing_ok=True)
    result={'source_archive':str(output),'bytes':output.stat().st_size,'sha256':digest(output),
            'native_patch_sha256':manifest['patch_sha256'],'public_inputs':len(members),'known_private_strings_absent':True,
            'scope':'full Enigma2/EMC/servicemp3 source and pinned OpenPLi metadata/custom layer; other recipe sources fetched separately'}
    output.with_suffix(output.suffix+'.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--private-account',type=Path,required=True)
    args=parser.parse_args()
    package(args.output,args.private_account)
