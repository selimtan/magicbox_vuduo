"""Pack a consistent receiver backup into a PRIVATE original-Duo CFE archive.

Run locally under Linux/WSL with mtd-utils. This never contacts or writes a
receiver or server. The result contains the user's old settings and must stay
in private backup storage. Format/payload verification is not a test boot.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import struct
import tempfile
import subprocess
import zipfile

ROOT=Path(__file__).resolve().parents[1]


def load(name,filename):
    spec=importlib.util.spec_from_file_location(name,ROOT/'scripts'/filename)
    result=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def sha256(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        while block:=stream.read(1024*1024):
            digest.update(block)
    return digest.hexdigest()


def root_payload_digest(data,verifier):
    # validate_root has already checked every EC/VID CRC, the volume table,
    # sequential LEB numbering and the UBIFS superblock/master geometry.
    blocks={}
    for offset in range(0,len(data),verifier.PEB):
        block=memoryview(data)[offset:offset+verifier.PEB]
        vid_offset,data_offset=struct.unpack_from('>II',block,16)
        volume,number=struct.unpack_from('>II',block,vid_offset+8)
        if volume==0:
            blocks[number]=block[data_offset:]
    digest=hashlib.sha256()
    for number in sorted(blocks):
        digest.update(blocks[number])
    return digest.hexdigest()


def inputs(folder):
    folder=Path(folder).resolve()
    manifest_path=folder/'manifest.json'
    if manifest_path.is_symlink():
        raise ValueError('A regular backup manifest is required')
    manifest=json.loads(manifest_path.read_text())
    if not manifest.get('complete') or manifest.get('receiver_recovery_errors')!=[]:
        raise ValueError('Only a completed, consistent backup with restored receiver state can be packed')
    facts=manifest['receiver']
    if facts.get('vumodel')!='duo' or facts.get('chipset')!='7335' or facts.get('leb_bytes')!=126976:
        raise ValueError('The backup is not from an original BCM7335 Vu+ Duo')
    if not 3<=facts['root_lebs']<=920 or facts['root_bytes']!=facts['root_lebs']*126976:
        raise ValueError('Unexpected root-volume dimensions')
    for name,size in (('mtd0',0x7600000),('mtd1',0x400000)):
        if facts['geometry'][name]!={'size':size,'erasesize':131072,'writesize':2048}:
            raise ValueError('Backup flash geometry differs from the original Duo')
    bad=facts['kernel_bad_blocks']
    if bad!=sorted(set(bad)) or any(not isinstance(value,int) or value<0 or value>=0x400000 or value%131072 for value in bad):
        raise ValueError('Unexpected kernel bad-block map')
    expected=(('rootfs','rootfs.ubifs',facts['root_bytes']),('kernel','kernel-mtd.bin',0x400000-len(bad)*131072))
    for label,filename,size in expected:
        entry=manifest['exports'][label]
        path=folder/filename
        if not entry.get('complete') or entry.get('file')!=filename or entry.get('bytes')!=size:
            raise ValueError('Backup export is incomplete or has unexpected dimensions')
        if path.is_symlink() or path.stat().st_size!=size or sha256(path)!=entry['sha256']:
            raise ValueError('A private backup export is truncated or its SHA256 differs')
    return folder,manifest,sha256(manifest_path)


def save_report(folder,manifest,manifest_sha,image):
    report={'passed':True,'private_receiver_backup':True,'boot_tested':False,
            'scope':'original-Duo CFE format, unchanged root-volume payload and corrected kernel; not a test boot',
            'verified_at':datetime.now(timezone.utc).isoformat(),'backup_manifest_sha256':manifest_sha,
            'source_rootfs_ubifs_sha256':manifest['exports']['rootfs']['sha256'],
            'source_kernel_raw_sha256':manifest['exports']['kernel']['sha256'],
            'root_payload_matches_raw_volume':True,'archive_sha256':image['sha256'],'image':image}
    fd,name=tempfile.mkstemp(prefix='.rollback-report-',suffix='.partial',dir=folder)
    temporary=Path(name)
    try:
        with os.fdopen(fd,'w',encoding='utf-8') as stream:
            stream.write(json.dumps(report,indent=2)+'\n')
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary,folder/'rollback-private-report.json')
    finally:
        temporary.unlink(missing_ok=True)
    return report


def convert(folder):
    folder,manifest,manifest_sha=inputs(folder)
    verifier=load('rollback_image_format','verify-image.py')
    backup=load('rollback_backup_format','device-backup.py')
    payload=backup.validate_backup_headers(folder,manifest['receiver'])
    if payload!=manifest['kernel_payload']:
        raise ValueError('The extracted kernel differs from the completed backup record')
    output=folder/'rollback-private-vuduo_usb.zip'
    if output.exists():
        if output.is_symlink():
            raise ValueError('Refusing a linked recovery artifact')
        image=verifier.verify(output)
        with zipfile.ZipFile(output) as archive:
            packed=archive.read(verifier.ROOT)
        if root_payload_digest(packed,verifier)!=manifest['exports']['rootfs']['sha256'] or image['members'][verifier.KERNEL]['sha256']!=payload['sha256']:
            raise ValueError('An existing recovery archive does not match this backup')
        # Also recovers the small report after a crash between ZIP commit and
        # report commit. The existing immutable ZIP itself is never replaced.
        return save_report(folder,manifest,manifest_sha,image)
    if not shutil.which('ubinize'):
        raise RuntimeError('Run this locally under Linux/WSL with mtd-utils installed')
    partial=None
    try:
        with tempfile.TemporaryDirectory(prefix='magicbox-private-rollback-') as temporary:
            work=Path(temporary)
            # A fixed relative INI filename avoids inserting an arbitrary path
            # into ubinize configuration. The original raw export is read only.
            (work/'rootfs.ubifs').symlink_to(folder/'rootfs.ubifs')
            config=work/'ubinize.cfg'
            config.write_text('[rootfs]\nmode=ubi\nimage=rootfs.ubifs\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_flags=autoresize\n')
            ubi=work/'root_cfe_auto.jffs2'
            subprocess.run(['ubinize','-m','2048','-p','128KiB','-o',str(ubi),str(config)],cwd=work,
                           check=True,capture_output=True,timeout=180)
            data=ubi.read_bytes()
            root_info=verifier.validate_root(data)
            if root_info['root_logical_eraseblocks']!=manifest['receiver']['root_lebs'] or root_payload_digest(data,verifier)!=manifest['exports']['rootfs']['sha256']:
                raise ValueError('The packed UBI root does not reproduce the raw receiver volume exactly')
            ubi_sha=hashlib.sha256(data).hexdigest()
            del data
            fd,name=tempfile.mkstemp(prefix='.rollback-',suffix='.partial',dir=folder)
            partial=Path(name)
            with os.fdopen(fd,'w+b') as stream:
                with zipfile.ZipFile(stream,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=1) as archive:
                    archive.write(ubi,verifier.ROOT)
                    archive.write(folder/'kernel_cfe_auto.bin',verifier.KERNEL)
                stream.flush()
                os.fsync(stream.fileno())
            image=verifier.verify(partial)
            if image['members'][verifier.ROOT]['sha256']!=ubi_sha or image['members'][verifier.KERNEL]['sha256']!=payload['sha256']:
                raise ValueError('The archive contents differ from the verified backup payloads')
            # Link without replacing any existing private recovery artifact.
            os.link(partial,output)
            partial.unlink();partial=None
        image['archive']=output.name
        return save_report(folder,manifest,manifest_sha,image)
    finally:
        if partial is not None:
            partial.unlink(missing_ok=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--backup',type=Path,required=True)
    args=parser.parse_args()
    folder=args.backup.resolve()
    if (ROOT/'private').resolve() not in folder.parents or not re.fullmatch(r'receiver-full-\d{8}-\d{6}-[0-9a-f]{6}',folder.name):
        parser.error('A task-owned receiver-full backup directory under private/ is required')
    report=convert(folder)
    print(json.dumps({'private_rollback':str(folder/'rollback-private-vuduo_usb.zip'),
                      'format_and_payload_verified':report['passed'],'boot_tested':False,'published':False}))
