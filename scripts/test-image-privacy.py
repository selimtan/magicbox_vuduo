"""Real mkfs.ubifs/ubinize fixtures for direct ZIP privacy inspection.

These contain test data, never an operating system or a flashable receiver.
Run locally in the audit venv; this test has no receiver/server transport.
"""
import gzip
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('image_privacy', ROOT/'scripts/audit-image-privacy.py')
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)
verifier = audit.load('privacy_fixture_format', 'verify-image.py')

with tempfile.TemporaryDirectory(prefix='magicbox-zip-privacy-') as temporary:
    work = Path(temporary)
    tree = work/'tree'
    tree.mkdir()
    (tree/'TEST-FIXTURE-NOT-AN-OS').write_text('Test data only. Never flash this fixture.\n')
    content = tree/'content'
    content.write_bytes(b'Ordinary compressed test content\n'*1000)
    os.link(content, tree/'hardlink')
    (tree/'symbolic').symlink_to('/ordinary/test/target')
    (tree/'folder').mkdir()
    (tree/'folder'/'empty').write_bytes(b'')
    with (tree/'sparse').open('wb') as sparse:
        sparse.seek(16384)
        sparse.write(b'SPARSE-END')
    os.mkfifo(tree/'fifo')
    os.setxattr(content, 'user.audit', b'public attribute')
    account = work/'reference.json'
    account.write_text(json.dumps({'url':'https://audit-provider.invalid:8080',
                                   'username':'fixture-user-A19','password':'fixture-secret-Q37'}))
    sequence = 0

    def package(compression='lzo', root_bytes=None):
        global sequence
        sequence += 1
        if root_bytes is None:
            ubifs = work/'fixture.ubifs'
            subprocess.run(['mkfs.ubifs','-m','2048','-e','126976','-c','4096','-F',
                            '-x',compression,'-r',str(tree),'-o',str(ubifs)], check=True, capture_output=True)
            config = work/'ubinize.cfg'
            config.write_text('[rootfs]\nmode=ubi\nimage='+str(ubifs)+'\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_flags=autoresize\n')
            ubi = work/'fixture.ubi'
            subprocess.run(['ubinize','-m','2048','-p','128KiB','-o',str(ubi),str(config)], check=True, capture_output=True)
            root_bytes = ubi.read_bytes()
        image = work/('fixture-'+str(sequence)+'.zip')
        with zipfile.ZipFile(image,'w',compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(verifier.ROOT,root_bytes)
            archive.writestr(verifier.KERNEL,gzip.compress(b'NONEXECUTABLE TEST KERNEL DATA\n'*1024))
        return image,root_bytes

    def inspect(image):
        return audit.audit_image(image,hashlib.sha256(image.read_bytes()).hexdigest(),account)

    def reject(image):
        try:
            inspect(image)
        except ValueError:
            return
        raise AssertionError('An unsafe or damaged fixture passed direct image privacy inspection')

    passed = []
    for compression in ('lzo','zlib','none'):
        image,root = package(compression)
        result = inspect(image)
        assert result['passed'] and result['regular_inodes'] == 4 and result['symlink_inodes'] == 1
        assert result['extended_attributes'] == 1 and result['indexed_nodes_crc_checked'] > 10
        passed.append(compression)

    saved_reader_hash = audit.READER_TREE_SHA256
    audit.READER_TREE_SHA256 = '0'*64
    reject(image)
    audit.READER_TREE_SHA256 = saved_reader_hash

    # Data-node corruption is beyond the older format-only verifier's scope.
    # The direct privacy reader must detect it before inspecting partial data.
    damaged = bytearray(root)
    mutated = False
    for offset in range(4096,len(damaged)-24,8):
        if damaged[offset:offset+4] != b'\x31\x18\x10\x06' or damaged[offset+20] != 1:
            continue
        length = struct.unpack_from('<I',damaged,offset+16)[0]
        if 24 < length <= 126976 and offset+length <= len(damaged):
            if (~zlib.crc32(damaged[offset+8:offset+length]) & 0xffffffff) == struct.unpack_from('<I',damaged,offset+4)[0]:
                damaged[offset+length-1] ^= 1
                mutated = True
                break
    assert mutated
    image,_ = package(root_bytes=damaged)
    verifier.verify(image)  # Valid container/header CRCs do not prove file data integrity.
    reject(image)

    cases = []
    for kind in ('dirty master','nonzero commit'):
        changed = bytearray(root)
        edits = 0
        for offset in range(0,len(changed),verifier.PEB):
            volume,number = struct.unpack_from('>II',changed,offset+2048+8)
            if volume != 0 or number not in (1,2):
                continue
            node = offset+4096
            if kind == 'dirty master':
                struct.pack_into('<I',changed,node+40,struct.unpack_from('<I',changed,node+40)[0] | 1)
            else:
                struct.pack_into('<Q',changed,node+32,1)
            length = struct.unpack_from('<I',changed,node+16)[0]
            struct.pack_into('<I',changed,node+4,~zlib.crc32(changed[node+8:node+length]) & 0xffffffff)
            edits += 1
        assert edits == 2
        image,_ = package(root_bytes=changed)
        verifier.verify(image)
        reject(image)
        cases.append(kind)
    (tree/'secret-content').write_bytes(b'A'*65530+b'fixture-secret-Q37'+b'Z'*5000)
    reject(package()[0]); (tree/'secret-content').unlink(); cases.append('file content')
    (tree/'fixture-user-A19').write_text('ordinary')
    reject(package()[0]); (tree/'fixture-user-A19').unlink(); cases.append('filename')
    (tree/'secret-link').symlink_to('/fixture-user-A19/private')
    reject(package()[0]); (tree/'secret-link').unlink(); cases.append('symlink target')
    os.setxattr(content,'user.audit',b'fixture-secret-Q37')
    image,_ = package(); reject(image); cases.append('xattr value')
    os.setxattr(content,'user.audit',b'public attribute')
    private = tree/'etc'/'enigma2'/'magicbox-iptv'
    private.mkdir(parents=True)
    (private/'account.json').write_text('{}')
    reject(package()[0]); cases.append('private account path')
    (private/'account.json').unlink()
    nostalgic = tree/'etc'/'enigma2'/'magicbox-nostalji'
    nostalgic.mkdir(parents=True)
    (nostalgic/'account.json').write_text('{}')
    reject(package()[0]); cases.append('private Nostalji account path')
    (nostalgic/'account.json').unlink()
    media = tree/'etc'/'enigma2'/'magicbox-media'
    media.mkdir(parents=True)
    (media/'resume.json').write_text('{}')
    reject(package()[0]); cases.append('private media resume path')
    (media/'resume.json').unlink()
    game_config = tree/'etc'/'enigma2'/'magicbox-games'
    game_config.mkdir(parents=True)
    (game_config/'paths.json').write_text('{}')
    reject(package()[0]); cases.append('private games roots path')
    (game_config/'paths.json').unlink()
    roms = tree/'media'/'hdd'/'games'/'roms'/'cps1'
    roms.mkdir(parents=True)
    (roms/'sf2.zip').write_bytes(b'ROM fixture')
    reject(package()[0]); cases.append('game ROM content path')
    import shutil
    shutil.rmtree(tree/'media')
    legacy = tree/'usr'/'lib'/'enigma2'/'python'/'Plugins'/'Extensions'/'MagicBox'
    legacy.mkdir(parents=True)
    reject(package()[0]); cases.append('legacy plugin path')

    # A failing rerun must replace an earlier passing report and hide secrets.
    report = work/'report.json'
    report.write_text('{"passed": true}\n')
    response = subprocess.run([sys.executable,str(ROOT/'scripts/audit-image-privacy.py'),str(image),
                               '--sha256',hashlib.sha256(image.read_bytes()).hexdigest(),
                               '--private-account',str(account),'--report',str(report)],capture_output=True,text=True)
    assert response.returncode != 0 and json.loads(report.read_text())['passed'] is False
    assert 'fixture-secret-Q37' not in response.stdout+response.stderr
    print(json.dumps({'passed':True,'scope':'local non-OS mtd-utils fixtures only',
                      'compression_roundtrips':passed,'rejected':cases+['bad data CRC'],
                      'links_sparse_fifo_xattrs':True,'stale_success_report_replaced':True,
                      'different_reader_source_rejected':True,
                      'actual_receiver_image_audited':False}))
