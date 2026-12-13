"""Reject unsafe/ambiguous network-flash plans without contacting a receiver."""
import importlib.util
from pathlib import Path

spec=importlib.util.spec_from_file_location('stage_tools',Path(__file__).with_name('device-stage-image.py'))
stage=importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)
directory='/media/hdd/magicbox-install-'+('a'*16)+'-'+('b'*12)
valid='''ofgwrite Utility v4.8.2
Found UBIFS rootfs
Found kernel file: {directory}/kernel_cfe_auto.bin
Found rootfs file: {directory}/root_cfe_auto.jffs2
Using kernel mtd device: /dev/mtd1
Using rootfs mtd device: /dev/mtd0
Flashing rootfs: ubiformat /dev/mtd0 -f {directory}/root_cfe_auto.jffs2
Flashing kernel: nandwrite -pm /dev/mtd1 {directory}/kernel_cfe_auto.bin
'''.format(directory=directory)
assert stage.validate_nowrite(valid,directory)=={'root':'/dev/mtd0','kernel':'/dev/mtd1','flash_written':False}
nfs_directory=directory.replace('/media/hdd/','/var/volatile/tmp/')
assert stage.validate_nowrite(valid.replace(directory,nfs_directory),nfs_directory)=={'root':'/dev/mtd0','kernel':'/dev/mtd1','flash_written':False}
for damaged in (
    valid.replace('/dev/mtd1','/dev/mtd2'),
    valid.replace('/dev/mtd0','/dev/mtd3'),
    valid+'Using rootfs mtd device: /dev/mtd0\n',
    valid.replace('root_cfe_auto.jffs2','unexpected.bin'),
    valid.replace('Found UBIFS rootfs','Found JFFS2 rootfs'),
    valid+'Error: Could not identify the image\n',
    valid.replace('nandwrite -pm','nandwrite -p'),
    valid.replace('ubiformat /dev/mtd0','ubiformat /dev/mtd0.extra'),
):
    try:
        stage.validate_nowrite(damaged,directory)
    except ValueError:
        pass
    else:
        raise AssertionError('Unsafe or ambiguous flash plan was accepted')
for path in ('/media/hdd','/media/hdd/../tmp/magicbox-install-'+('a'*16)+'-'+('b'*12),'/media/Kurtarma/'+directory.rsplit('/',1)[-1],directory+';reboot'):
    try:
        stage.stage_path(path)
    except ValueError:
        pass
    else:
        raise AssertionError('An unrelated directory was accepted')
captured=[]
stage.receiver_script=lambda source,timeout=180:captured.append(source)
stage.storage_prepare(directory,12345678)
stage.inspect_staged(directory,{'kernel_cfe_auto.bin':{'bytes':4096,'sha256':'a'*64},'root_cfe_auto.jffs2':{'bytes':8192,'sha256':'b'*64}})
for source in captured:
    compile(source,'generated-receiver-inspection','exec')
print('PASS: exact Duo mapping; wrong/duplicate devices, errors, wrong formats/paths rejected; generated inspections compile; no receiver contacted')
