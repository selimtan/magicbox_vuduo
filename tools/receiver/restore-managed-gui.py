"""Finish this movie test's owned debug GUI and return to normal runlevel 3."""
from pathlib import Path
import importlib.util
import json
import time

import device

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'private/media-film-20261116'
spec=importlib.util.spec_from_file_location('reg',Path(__file__).with_name('verify-native-regressions.py'))
reg=importlib.util.module_from_spec(spec);spec.loader.exec_module(reg)


def main():
    lease=json.loads((OUT/'debug-gui-lease.json').read_text())
    if lease['normal_runlevel_restored']:
        print('MANAGED_GUI_ALREADY_RESTORED');return
    plan=json.loads((OUT/'test-plan.json').read_text())
    state=reg.state()
    if state['panel_open']:
        if state.get('panel_kind') not in ('audio-tracks','resume'):
            raise RuntimeError('An unrelated receiver dialog is open')
        reg.key(174);reg.wait(lambda s:not s['panel_open'])
    if reg.state()['media_active']:
        device.native_request('key',code=128,timeout=15)
        reg.wait(lambda s:not s['media_active'] and not s['fullscreen'])
    previous=json.loads((OUT/'resume.before.json').read_text()) if plan['resume_existed'] else {}
    source=r'''from pathlib import Path
import json,os
p=Path('/etc/enigma2/magicbox-media/resume.json')
if p.exists():
 assert not p.is_symlink()
 data=json.loads(p.read_text())
 if %r:data[%r]=%r
 else:data.pop(%r,None)
 if not data and %r:p.unlink()
 else:
  temporary=p.with_suffix('.film-test-restore')
  assert not temporary.exists()
  temporary.write_text(json.dumps(data,separators=(',',':')));temporary.chmod(0o600)
  os.replace(str(temporary),str(p))
print('FILM_CHECKPOINT_RESTORED')
'''%(plan['resume_key'] in previous,plan['resume_key'],previous.get(plan['resume_key']),
     plan['resume_key'],not plan['resume_existed'])
    if 'FILM_CHECKPOINT_RESTORED' not in device.script(source):
        raise RuntimeError('The movie checkpoint was not restored')
    (OUT/('native-debug-final-'+str(lease['pid'])+'.log')).write_bytes(device.get(lease['remote_log']))
    reg.state()
    source=r'''from pathlib import Path
import os,signal,json
pid=%d
assert json.loads(Path('/tmp/magicbox-native-control/runtime.json').read_text())['pid']==pid
assert Path('/proc/'+str(pid)+'/exe').readlink()==Path('/usr/bin/enigma2')
assert %r in Path('/proc/'+str(pid)+'/environ').read_bytes().split(b'\0')
os.kill(pid,signal.SIGTERM)
print('OWNED_DEBUG_GUI_STOP_REQUESTED')
'''%(lease['pid'],('MAGICBOX_MEDIA_DIAGNOSTIC='+lease['nonce']).encode())
    if 'OWNED_DEBUG_GUI_STOP_REQUESTED' not in device.script(source):
        raise RuntimeError('The owned diagnostic GUI was not stopped')
    for _ in range(40):
        result=device.script("from pathlib import Path\nprint('DEBUG_PID_GONE='+str(not Path('/proc/%d').exists()))"%lease['pid'])
        if 'DEBUG_PID_GONE=True' in result:break
        time.sleep(.5)
    else:raise RuntimeError('The debug GUI has not exited; do not start another GUI')
    device.shell('init 3')
    for _ in range(60):
        try:
            runtime=json.loads(device.get('/tmp/magicbox-native-control/runtime.json'))
            state=device.native_request(timeout=3)
            if runtime['pid']!=lease['pid'] and state['paint_count'] and not state['loading']:break
        except Exception:pass
        time.sleep(.5)
    else:raise RuntimeError('The managed native GUI did not return')
    device.native_request('volume',level=plan['initial_state']['volume'],muted=plan['initial_state']['muted'])
    lease.update(normal_runlevel_restored=True,managed_pid=runtime['pid'])
    (OUT/'debug-gui-lease.json').write_text(json.dumps(lease,indent=2)+'\n')
    with device.ftp() as ftp:ftp.delete(lease['remote_log'])
    print('MANAGED_NATIVE_GUI_RESTORED')


if __name__=='__main__':main()
