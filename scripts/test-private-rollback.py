"""Exercise private recovery packaging with disposable, non-bootable fixtures.

Requires local mtd-utils. Never connects to a receiver or publishes anything.
"""
import copy
import gzip
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile


spec = importlib.util.spec_from_file_location('private_rollback', Path(__file__).with_name('make-private-rollback.py'))
rollback = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rollback)


with tempfile.TemporaryDirectory(prefix='magicbox-rollback-test-') as temporary:
    folder = Path(temporary)
    tree = folder/'fixture'; tree.mkdir()
    (tree/'NOT-AN-OS-DO-NOT-FLASH').write_text('Recovery packaging format fixture only.\n')
    root = folder/'rootfs.ubifs'
    subprocess.run(['mkfs.ubifs', '-m', '2048', '-e', '126976', '-c', '920', '-F',
                    '-r', str(tree), '-o', str(root)], check=True, capture_output=True)
    root_bytes = root.stat().st_size
    kernel = gzip.compress(b'FORMAT TEST ONLY, NOT AN EXECUTABLE KERNEL\n'*1024)
    raw_kernel = folder/'kernel-mtd.bin'
    raw_kernel.write_bytes(kernel+b'\xff'*(0x400000-len(kernel)))
    facts = {'vumodel': 'duo', 'chipset': '7335', 'leb_bytes': 126976,
             'root_lebs': root_bytes//126976, 'root_bytes': root_bytes,
             'geometry': {'mtd0': {'size': 0x7600000, 'erasesize': 131072, 'writesize': 2048},
                          'mtd1': {'size': 0x400000, 'erasesize': 131072, 'writesize': 2048}},
             'kernel_bad_blocks': []}
    backup = rollback.load('rollback_test_backup', 'device-backup.py')
    manifest = {'complete': True, 'receiver_recovery_errors': [], 'receiver': facts,
                'exports': {name: {'file': path.name, 'bytes': path.stat().st_size,
                                   'sha256': rollback.sha256(path), 'complete': True}
                            for name, path in (('rootfs', root), ('kernel', raw_kernel))},
                'kernel_payload': backup.validate_backup_headers(folder, facts)}

    def record(value):
        (folder/'manifest.json').write_text(json.dumps(value))

    def reject():
        try:
            rollback.convert(folder)
        except ValueError:
            return
        raise AssertionError('Unsafe or inconsistent recovery inputs were accepted')

    record(manifest)
    report = rollback.convert(folder)
    archive = folder/'rollback-private-vuduo_usb.zip'
    original_zip = archive.read_bytes()
    assert report['passed'] and report['private_receiver_backup'] and not report['boot_tested']
    assert report['source_rootfs_ubifs_sha256'] == manifest['exports']['rootfs']['sha256']
    verifier = rollback.load('rollback_test_verifier', 'verify-image.py')
    with zipfile.ZipFile(archive) as source:
        packed_root = source.read(verifier.ROOT)
        assert source.read(verifier.KERNEL) == kernel
    assert rollback.root_payload_digest(packed_root, verifier) == rollback.sha256(root)

    # A committed immutable archive survives a missing/interrupted report.
    (folder/'rollback-private-report.json').unlink()
    repaired = rollback.convert(folder)
    assert archive.read_bytes() == original_zip
    assert json.loads((folder/'rollback-private-report.json').read_text()) == repaired

    for mutate in (lambda item: item.update(complete=False),
                   lambda item: item.update(receiver_recovery_errors=['fixture failure']),
                   lambda item: item['receiver'].update(vumodel='duo2'),
                   lambda item: item['receiver']['geometry']['mtd0'].update(size=0x8000000),
                   lambda item: item['exports']['rootfs'].update(sha256='0'*64)):
        damaged = copy.deepcopy(manifest); mutate(damaged); record(damaged); reject()
    record(manifest)
    original_raw = raw_kernel.read_bytes()
    raw_kernel.write_bytes(original_raw[:-1]); reject()
    raw_kernel.write_bytes(original_raw)
    assert archive.read_bytes() == original_zip

    # A different, format-valid kernel must not silently reuse another ZIP.
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as output:
        output.writestr(verifier.ROOT, packed_root)
        output.writestr(verifier.KERNEL, gzip.compress(b'DIFFERENT NON-EXECUTABLE FIXTURE\n'*1024))
    other_zip = archive.read_bytes()
    verifier.verify(archive)
    reject()
    assert archive.read_bytes() == other_zip

print('PASS: real UBI wrapping preserves raw UBIFS/kernel; immutable archive/report recovery; incomplete, wrong-model, changed and truncated backup rejection. Fixtures were not bootable and were removed.')
