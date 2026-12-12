"""Validate private backup checks using disposable mtd-utils test data only."""
import gzip
import hashlib
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import zlib

spec = importlib.util.spec_from_file_location('device_backup', Path(__file__).with_name('device-backup.py'))
backup = importlib.util.module_from_spec(spec)
spec.loader.exec_module(backup)

with tempfile.TemporaryDirectory(prefix='magicbox-backup-format-') as temporary:
    folder = Path(temporary)
    tree = folder/'fixture'; tree.mkdir()
    (tree/'NOT-AN-OS-DO-NOT-FLASH').write_text('Backup format check only.\n')
    root = folder/'rootfs.ubifs'
    subprocess.run(['mkfs.ubifs', '-m', '2048', '-e', '126976', '-c', '920', '-F', '-r', str(tree), '-o', str(root)],
                   check=True, capture_output=True)
    original = root.read_bytes()
    facts = {'root_bytes': len(original), 'root_lebs': len(original)//126976, 'leb_bytes': 126976}
    kernel = gzip.compress(b'TEST DATA NOT AN EXECUTABLE KERNEL\n'*1024)
    padded = kernel + b'\xff'*(0x400000-len(kernel))
    raw_kernel = folder/'kernel-mtd.bin'; raw_kernel.write_bytes(padded)
    result = backup.validate_backup_headers(folder, facts)
    assert result['sha256'] == hashlib.sha256(kernel).hexdigest()
    assert (folder/'kernel_cfe_auto.bin').read_bytes() == kernel

    def reject():
        try:
            backup.validate_backup_headers(folder, facts)
        except (ValueError, zlib.error):
            return
        raise AssertionError('A damaged backup was accepted')

    root.write_bytes(original[:-1]); reject()
    damaged = bytearray(original); damaged[36] ^= 1
    root.write_bytes(damaged); reject()
    root.write_bytes(original)
    raw_kernel.write_bytes(padded[:-1]+b'X'); reject()
    raw_kernel.write_bytes(kernel[:-4]); reject()
print('PASS: real UBIFS backup geometry/CRC, kernel padding extraction, SHA256 and corruption/truncation checks')
