"""Prepare and verify an offline build-root checkpoint; never delete originals.

This operates only on the task's detached build disk, not a receiver image.
The administrator must first prove the stopped service and disconnected NBD3.
The fast NBD2 connection, both SSH tunnels and power helper must stay alive.
Successful preparation is NOT activation: a separate, explicit local step must
validate the saved proofs again before removing the old C write overlay.
"""
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time
import uuid

CACHE = Path(os.environ['LOCALAPPDATA'])/'CodexBuildCache/magicbox-vuduo-01a1a15f'
WORK = Path(r'H:\vuduo\magicbox-os\build-vm')
SOURCE = CACHE/'root-write-overlay.qcow2'
BASE = WORK/'system.qcow2'
CLOUD = WORK.parent/'downloads/ubuntu-20.04-minimal-cloudimg-amd64.img'
STATE = CACHE/'root-cold-checkpoint-state.json'
POINTER = CACHE/'root-checkpoint-active.json'
QEMU = Path(r'H:\vuduo\tools\qemu-native\qemu-img.exe')
VIRTUAL = 150323855360


def require(value, message):
    if not value:
        raise ValueError(message)


def save(state, **fields):
    state.update(fields, updated_at=datetime.now(timezone.utc).isoformat())
    temporary = STATE.with_suffix('.json.new')
    with temporary.open('w', encoding='utf-8') as out:
        json.dump(state, out, indent=2)
        out.write('\n')
        out.flush()
        os.fsync(out.fileno())
    os.replace(temporary, STATE)
    print(json.dumps({'stage':state['stage'],'updated_at':state['updated_at']}), flush=True)


def digest(path, label):
    result = hashlib.sha256()
    count, progress = 0, time.monotonic()+25
    with path.open('rb') as stream:
        while block := stream.read(4*1024*1024):
            result.update(block)
            count += len(block)
            if time.monotonic() > progress:
                print(json.dumps({'hashing':label,'bytes':count,'total':path.stat().st_size}), flush=True)
                progress = time.monotonic()+25
    return result.hexdigest()


def run(state, label, args):
    log = Path(state['directory'])/(label+'.log')
    with log.open('xb') as output:
        process = subprocess.Popen([str(QEMU),*args],stdout=output,stderr=subprocess.STDOUT)
        save(state, stage=label, child_pid=process.pid, child_log=str(log))
        while process.poll() is None:
            try:
                process.wait(timeout=25)
            except subprocess.TimeoutExpired:
                print(json.dumps({'stage':label,'child_pid':process.pid,'running':True}),flush=True)
        require(process.returncode == 0, 'Offline QEMU operation failed: '+label)
    save(state, child_pid=None, **{label+'_passed':True})


def main():
    state = json.loads(STATE.read_text(encoding='utf-8-sig'))
    require(state['stage'] == 'offline-originals-preserved' and
            state['main_unit_inactive'] is True and state['main_pid'] == 0 and
            state['root_nbd_size'] == 0 and state['both_task_filesystems_unmounted'] is True and
            state['old_root_qemu_stopped'] is True and state['original_overlay_removed'] is False,
            'The administrator has not completed the detached-root preflight')
    base, cloud, prior_pointer = BASE, CLOUD, None
    if POINTER.exists():
        prior_pointer = POINTER.read_bytes()
        selected = json.loads(prior_pointer.decode('utf-8-sig'))
        base, cloud = Path(selected['new_base']), None
        require(selected.get('schema') == 1 and selected.get('virtual_bytes') == VIRTUAL and
                all(selected.get(key) is True for key in
                    ('logical_compare_passed','archive_verified','original_overlay_removed')) and
                re.fullmatch(r'root-checkpoint-\d{8}T\d{6}Z-[0-9a-f]{8}', base.parent.name) and
                base.name == 'base.qcow2' and base.parent.parent.resolve() == WORK.resolve() and
                not POINTER.is_symlink() and not base.parent.is_symlink() and
                re.fullmatch('[0-9a-f]{64}', selected.get('new_base_sha256','')),
                'Unexpected selected standalone checkpoint')
    require(Path(state['original_overlay']) == SOURCE and Path(state['original_base']) == base,
            'Unexpected original build disk paths')
    require(not SOURCE.is_symlink() and not base.is_symlink(), 'Unexpected disk symlink')
    # Query actual local ownership again; a stale checkpoint record is insufficient.
    command = '''$ErrorActionPreference='Stop'
$owned=@(Get-CimInstance Win32_Process -Filter "Name='qemu-nbd.exe' OR Name='qemu-system-x86_64.exe'" | Where-Object { $_.CommandLine -and ($_.CommandLine.Contains('root-write-overlay.qcow2') -or $_.CommandLine.Contains('system.qcow2') -or $_.CommandLine.Contains('ubuntu-20.04-minimal-cloudimg-amd64.img')) })
if($owned.Count){throw 'A QEMU process still owns an original build-root file'}
Get-Process -Id 73124,47988,67892,67964 -ErrorAction Stop | Out-Null
'''
    subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',command],check=True,capture_output=True)
    require(shutil.disk_usage(WORK).free > 40*1024**3, 'Insufficient checkpoint space on the task drive')
    info = json.loads(subprocess.check_output([str(QEMU),'info','--output=json',str(SOURCE)]))
    base_info = json.loads(subprocess.check_output([str(QEMU),'info','--output=json',str(base)]))
    require(info['format'] == base_info['format'] == 'qcow2' and
            info['virtual-size'] == base_info['virtual-size'] == VIRTUAL and
            Path(info['full-backing-filename']).resolve() == base.resolve(),
            'Unexpected original backing chain')
    if cloud is not None:
        cloud_info = json.loads(subprocess.check_output([str(QEMU),'info','--output=json',str(cloud)]))
        require(Path(base_info['full-backing-filename']).resolve() == cloud.resolve() and
                not cloud.is_symlink() and cloud_info['format'] == 'qcow2' and
                cloud_info['virtual-size'] == 2361393152 and 'backing-filename' not in cloud_info,
                'Unexpected original cloud backing')
    else:
        require('backing-filename' not in base_info,
                'The selected checkpoint must be standalone')
    directory = WORK/('root-checkpoint-'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')+'-'+uuid.uuid4().hex[:8])
    require(directory.parent.resolve() == WORK.resolve(), 'Checkpoint outside the task workspace')
    directory.mkdir()
    archive, checkpoint = directory/'archived-overlay.qcow2', directory/'base.qcow2'
    save(state, stage='hash-originals',directory=str(directory),archived_overlay=str(archive),
         new_base=str(checkpoint),virtual_bytes=VIRTUAL,source_bytes=SOURCE.stat().st_size)
    if prior_pointer is not None:
        with (directory/'prior-selected-pointer.json').open('xb') as out:
            out.write(prior_pointer)
            out.flush()
            os.fsync(out.fileno())
    source_sha = digest(SOURCE,'original overlay')
    base_sha = digest(base,'original backing')
    cloud_sha = digest(cloud,'original cloud backing') if cloud is not None else None
    if prior_pointer is not None:
        require(base_sha == selected['new_base_sha256'] and POINTER.read_bytes() == prior_pointer,
                'The selected checkpoint changed')
    save(state, stage='copy-overlay-archive',original_overlay_sha256=source_sha,
         original_base_sha256=base_sha,original_cloud_backing=str(cloud) if cloud is not None else None,
         original_cloud_sha256=cloud_sha,
         original_pointer_sha256=hashlib.sha256(prior_pointer).hexdigest() if prior_pointer else None)
    with SOURCE.open('rb') as source, archive.open('xb') as target:
        copied, progress = 0, time.monotonic()+25
        while block := source.read(4*1024*1024):
            target.write(block)
            copied += len(block)
            if time.monotonic() > progress:
                print(json.dumps({'copy_bytes':copied,'total':state['source_bytes']}),flush=True)
                progress = time.monotonic()+25
        target.flush()
        os.fsync(target.fileno())
    require(archive.stat().st_size == state['source_bytes'] and digest(archive,'archived overlay') == source_sha,
            'Archived overlay differs from the offline original')
    save(state, stage='archive-verified',archived_overlay_sha256=source_sha,archive_verified=True)
    run(state,'check-original',['check','-q','-f','qcow2',str(SOURCE)])
    run(state,'check-archive',['check','-q','-f','qcow2',str(archive)])
    run(state,'check-original-base',['check','-q','-f','qcow2',str(base)])
    if cloud is not None:
        run(state,'check-original-cloud',['check','-q','-f','qcow2',str(cloud)])
    else:
        save(state, **{'check-original-cloud_not_applicable':True})
    run(state,'flatten',['convert','-c','-f','qcow2','-O','qcow2',str(SOURCE),str(checkpoint)])
    run(state,'check-new-base',['check','-q','-f','qcow2',str(checkpoint)])
    flattened = json.loads(subprocess.check_output([str(QEMU),'info','--output=json',str(checkpoint)]))
    require(flattened['format'] == 'qcow2' and flattened['virtual-size'] == VIRTUAL and
            'backing-filename' not in flattened, 'The new checkpoint is not standalone')
    run(state,'compare-original-to-new-base',['compare','-f','qcow2','-F','qcow2',str(SOURCE),str(checkpoint)])
    require(digest(SOURCE,'final original overlay') == source_sha and
            digest(archive,'final archived overlay') == source_sha and
            digest(base,'unchanged original backing') == base_sha and
            (cloud is None or digest(cloud,'unchanged original cloud backing') == cloud_sha) and
            (prior_pointer is None or POINTER.read_bytes() == prior_pointer),
            'An original or archive changed during the offline checkpoint')
    checkpoint_sha = digest(checkpoint,'standalone new backing')
    save(state, stage='verified-originals-retained',new_base_sha256=checkpoint_sha,
         logical_compare_passed=True,original_base_unchanged=True,
         repeated_source_archive_hashes_equal=True,original_overlay_removed=False)
    print(json.dumps({'prepared':True,'activated':False,'originals_preserved':True,
                      'directory':str(directory),'new_base_sha256':checkpoint_sha}),flush=True)


if __name__ == '__main__':
    main()
