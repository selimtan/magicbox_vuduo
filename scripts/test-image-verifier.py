"""Check the offline format verifier against real mtd-utils output and damage.

The generated kernel is test data. This test creates no installable OS image.
"""
import gzip
import hashlib
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('image_verifier', ROOT/'scripts/verify-image.py')
verifier = importlib.util.module_from_spec(spec)
spec.loader.exec_module(verifier)

with tempfile.TemporaryDirectory(prefix='magicbox-image-format-') as temporary:
    work = Path(temporary)
    tree = work/'root'; tree.mkdir()
    (tree/'TEST-FIXTURE-NOT-AN-OS').write_text('Only mtd-utils format validation. Never flash this fixture.\n')
    ubifs = work/'fixture.ubifs'
    subprocess.run(['mkfs.ubifs', '-m', '2048', '-e', '126976', '-c', '4096', '-F', '-r', str(tree), '-o', str(ubifs)], check=True, capture_output=True)
    config = work/'ubinize.cfg'
    config.write_text('[rootfs]\nmode=ubi\nimage=%s\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_flags=autoresize\n' % ubifs)
    ubi = work/'fixture.ubi'
    subprocess.run(['ubinize', '-m', '2048', '-p', '128KiB', '-o', str(ubi), str(config)], check=True, capture_output=True)
    root = ubi.read_bytes()
    kernel = gzip.compress(b'TEST KERNEL DATA - NOT EXECUTABLE\n'*1024)

    def archive(name, root_data=root, kernel_data=kernel, root_name=verifier.ROOT, extra=None):
        path = work/name
        with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as output:
            output.writestr(root_name, root_data)
            output.writestr(verifier.KERNEL, kernel_data)
            if extra:
                output.writestr(*extra)
        return path

    good = archive('format-fixture.zip')
    result = verifier.verify(good, hashlib.sha256(good.read_bytes()).hexdigest())
    assert result['members'][verifier.ROOT]['ubifs_format'] == 4

    def reject(path, digest=None):
        try:
            verifier.verify(path, digest)
        except (ValueError, zipfile.BadZipFile, zlib.error):
            return
        raise AssertionError('Damaged/wrong-machine archive passed: '+str(path))

    import zlib
    reject(good, '0'*64)
    reject(archive('wrong-machine.zip', root_name='vuplus/duo2/root_cfe_auto.jffs2'))
    reject(archive('bootloader.zip', extra=('vuplus/duo/boot_cfe.bin', b'not part of this update')))
    reject(archive('truncated-root.zip', root_data=root[:-1]))
    reject(archive('truncated-kernel.zip', kernel_data=kernel[:-3]))
    reject(archive('oversized-kernel.zip', kernel_data=b'X'*(verifier.KERNEL_BYTES+1)))
    for label, offset in [('ec', 8), ('vid', 2048+8), ('volume-table', 4096+16)]:
        corrupted = bytearray(root); corrupted[offset] ^= 1
        reject(archive('bad-%s.zip' % label, root_data=corrupted))
    root_offset = next(offset for offset in range(0,len(root),verifier.PEB)
                       if verifier.be32(root,offset+2048+8) == 0 and verifier.be32(root,offset+2048+12) == 0)
    corrupted = bytearray(root); corrupted[root_offset+4096+36] ^= 1
    reject(archive('bad-superblock.zip', root_data=corrupted))
print('PASS archive format verifier: real mtd-utils UBI/UBIFS, wrong-machine/path/bootloader rejection, header/table/superblock CRCs, gzip, size, SHA256 and truncation checks')
