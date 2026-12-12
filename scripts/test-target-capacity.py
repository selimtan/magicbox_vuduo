"""Use real mtd-utils to reject a root volume larger than the measured Duo.

These disposable fixtures contain a text file only, never a bootable OS.
No receiver or server is contacted.
"""
import importlib.util
from pathlib import Path
import subprocess
import tempfile


def load(name,filename):
    spec=importlib.util.spec_from_file_location(name,Path(__file__).with_name(filename))
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result)
    return result


backup=load('capacity_backup','device-backup.py')
verifier=load('capacity_format','verify-image.py')
facts={'root_lebs':920,'leb_bytes':126976,'root_bytes':920*126976}
with tempfile.TemporaryDirectory(prefix='magicbox-capacity-test-') as temporary:
    folder=Path(temporary)
    tree=folder/'fixture';tree.mkdir()
    (tree/'NOT-AN-OS-DO-NOT-FLASH').write_text('Root-volume capacity fixture only.\n')
    subprocess.run(['mkfs.ubifs','-m','2048','-e','126976','-c','920','-F','-r',str(tree),
                    '-o',str(folder/'rootfs.ubifs')],check=True,capture_output=True)
    for reserved in (920,921):
        config=folder/'ubinize.cfg'
        config.write_text('[rootfs]\nmode=ubi\nimage=rootfs.ubifs\nvol_id=0\nvol_type=dynamic\n'
                          'vol_name=rootfs\nvol_flags=autoresize\nvol_size='+str(reserved*126976)+'\n')
        image=folder/('fixture-'+str(reserved)+'.ubi')
        subprocess.run(['ubinize','-m','2048','-p','128KiB','-o',str(image),str(config)],
                       cwd=folder,check=True,capture_output=True)
        root=verifier.validate_root(image.read_bytes())
        assert root['reserved_root_eraseblocks']==reserved
        report={'members':{verifier.ROOT:root}}
        if reserved==920:
            assert backup.validate_target_capacity(report,facts)=={'required_root_lebs':920,'available_root_lebs':920}
        else:
            try: backup.validate_target_capacity(report,facts)
            except ValueError: pass
            else: raise AssertionError('A physically small UBI file with an oversized declared volume was accepted')

print('PASS: real UBI container can fit the partition yet reserve too large a root volume; measured920LEB bound accepts920 and rejects921. Non-OS fixtures removed; no receiver contacted.')
