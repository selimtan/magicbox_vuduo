"""Temporarily test a native core in Games, then restore its verified original."""
import argparse
from datetime import datetime,timezone
import hashlib
import importlib.util
import json
from pathlib import Path
import time
import uuid
import device
ROOT=Path(__file__).resolve().parents[2]
def module(name,file):
    spec=importlib.util.spec_from_file_location(name,Path(__file__).with_name(file));value=importlib.util.module_from_spec(spec);spec.loader.exec_module(value);return value
ui=module('games_ui_trial','verify-games.py')
measure=module('games_measure_trial','measure-game-fps.py')

def main(core,binary,seconds,review=False,renderer='hardware',affinity='default'):
    state=ui.state()
    if state.get('game_active'):raise RuntimeError('Close the current game before replacing its core')
    target='/usr/lib/magicbox/games/'+core+'_libretro.so'
    original=device.get(target);candidate=binary.read_bytes();oldsha=hashlib.sha256(original).hexdigest();newsha=hashlib.sha256(candidate).hexdigest()
    collection=json.loads(Path(json.loads((ROOT/'private/nostalji-active-build.json').read_text())['collection']).read_text())
    expected=next(r['sha256'] for r in collection['game_payloads'] if r['target']==target)
    if oldsha!=expected:raise RuntimeError('The core differs from the last collected installation; inspect the existing trial')
    out=ROOT/'private'/('game-core-trial-'+datetime.now().strftime('%Y%m%d-%H%M%S'));out.mkdir(mode=0o700)
    (out/'original.so').write_bytes(original)
    lease=dict(phase='prepared',host=device.HOST,target=target,original_sha256=oldsha,candidate_sha256=newsha,binary=str(binary.resolve()),runtime='cpp')
    def save(): (out/'lease.json').write_text(json.dumps(lease,indent=2)+'\n')
    save();stage=target+'.trial-'+uuid.uuid4().hex
    device.put(stage,candidate)
    committed=False;affinity_lease=None
    scheduling=module('games_affinity_trial','game-affinity.py') if affinity!='default' else None
    try:
        source=device.identity_source()+"""import hashlib,os
p=Path(%r);s=Path(%r);assert not p.is_symlink() and not s.is_symlink()
assert hashlib.sha256(p.read_bytes()).hexdigest()==%r and hashlib.sha256(s.read_bytes()).hexdigest()==%r
import ctypes
ctypes.CDLL(str(s),mode=os.RTLD_LOCAL|os.RTLD_NOW)
s.chmod(0o755);os.replace(str(s),str(p));os.sync();print('GAME_CORE_TRIAL_INSTALLED')
"""%(target,stage,oldsha,newsha)
        committed=True;output=device.script(source)
        if 'GAME_CORE_TRIAL_INSTALLED' not in output:raise RuntimeError(output[-1000:])
        lease['phase']='trial-active';save();ui.launch(core)
        if renderer not in ('hardware','compare'):device.native_request('game_renderer',mode=renderer)
        # Wait for the arcade power-on tests before inserting a credit.
        ui.wait(lambda v:v['game_frames']>=1500,timeout=90)
        for buttons,delay in [(4,.8),(8,4),(2,12)]:
            device.native_request('game_input',buttons=buttons,duration_ms=1500 if buttons!=4 else 500);time.sleep(delay)
        # SF2's credit/title transition can ignore the first start pulse.
        if core=='cps1':
            device.native_request('game_input',buttons=8,duration_ms=1500);time.sleep(4)
            device.native_request('game_input',buttons=2,duration_ms=1500);time.sleep(13)
        elif core=='cps2':
            device.native_request('game_input',buttons=2,duration_ms=1500);time.sleep(13)
        ui.key(119);time.sleep(.5);ui.shot(core+'-trial-gameplay')
        confirmed=False
        if review:
            print('REVIEW_PAUSED_GAMEPLAY '+str(out),flush=True)
            deadline=time.monotonic()+360
            while time.monotonic()<deadline:
                if (out/'review.json').exists():
                    confirmed=json.loads((out/'review.json').read_text()).get('gameplay_verified') is True
                    break
                time.sleep(.5)
            else:raise RuntimeError('The paused gameplay review timed out')
        if scheduling:affinity_lease=scheduling.apply(affinity,out/'affinity.json')
        if ui.state()['game_paused']:ui.key(119)
        modes=('hardware','software','palette32') if renderer=='compare' else (renderer,)
        for mode in modes:
            if renderer=='compare':device.native_request('game_renderer',mode=mode)
            if ui.state()['game_paused']:ui.key(119)
            time.sleep(3)
            measure.main({'cps1':'sf2','cps2':'sfa','neogeo':'mslug'}[core],seconds,exercise=True)
            ui.key(119);time.sleep(.5);ui.shot(core+'-trial-after-gameplay')
            shot=(ui.OUT/(core+'-trial-after-gameplay.png')).read_bytes()
            (out/'after-gameplay.png').write_bytes(shot)
            (out/('after-'+mode+'.png')).write_bytes(shot)
            report=ui.OUT/({'cps1':'sf2','cps2':'sfa','neogeo':'mslug'}[core]+'-fps-report.json')
            result=json.loads(report.read_text());result['gameplay_verified']=confirmed
            result['cpu_affinity_experiment']=affinity
            result['performance_checks_passed']=result['passed'];result['passed']=result['passed'] and confirmed
            report.write_text(json.dumps(result,indent=2)+'\n')
            (out/'fps-report.json').write_bytes(report.read_bytes())
            (out/('fps-'+mode+'.json')).write_bytes(report.read_bytes())
        (out/'gameplay.png').write_bytes((ui.OUT/(core+'-trial-gameplay.png')).read_bytes())
        lease['phase']='trial-measured';save()
    finally:
        affinity_error=None
        if affinity_lease:
            try:scheduling.restore(affinity_lease,out/'affinity.json')
            except BaseException as error:
                affinity_error=error;lease['affinity_restore_error']=str(error);save()
        if committed:
            s=device.native_request()
            if s.get('game_active'):
                ui.key(174);ui.wait(lambda v:not v['game_active'],timeout=10)
                # The native controller preserves the exited worker's diagnostics.
                # Keep cache/profile evidence beside this trial's measurements.
                try:
                    (out/'worker.log').write_bytes(device.get('/tmp/magicbox-native-control/game-last.log'))
                except Exception as error:
                    lease['diagnostic_error']=str(error)
            actual=hashlib.sha256(device.get(target)).hexdigest()
            if actual==newsha:
                device.put(stage,original)
                source="""from pathlib import Path
import hashlib,os
p=Path(%r);s=Path(%r)
assert hashlib.sha256(p.read_bytes()).hexdigest()==%r and hashlib.sha256(s.read_bytes()).hexdigest()==%r
s.chmod(0o755);os.replace(str(s),str(p));os.sync();print('ORIGINAL_GAME_CORE_RESTORED')
"""%(target,stage,newsha,oldsha)
                result=device.script(source)
                if 'ORIGINAL_GAME_CORE_RESTORED' not in result:raise RuntimeError(result[-1000:])
            elif actual!=oldsha:raise RuntimeError('Core changed during the trial; preserve the external change')
            lease['phase']='original-restored';save()
        try:
            with device.ftp() as ftp:ftp.delete(stage)
        except Exception:pass
        if affinity_error:raise affinity_error
    print('GAME_CORE_TRIAL_COMPLETE '+str(out),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('core',choices=('cps1','cps2','neogeo'));p.add_argument('binary',type=Path);p.add_argument('--seconds',type=int,default=10);p.add_argument('--review',action='store_true');p.add_argument('--renderer',choices=('hardware','software','palette32','compare'),default='hardware');p.add_argument('--affinity',choices=('default','split','reverse'),default='default');a=p.parse_args();main(a.core,a.binary,a.seconds,a.review,a.renderer,a.affinity)
