"""Lease a compatible native frontend for one reversible, guarded game trial."""
import argparse
from datetime import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import uuid
import device
ROOT=Path(__file__).resolve().parents[2]

def main(core,binary,frontend,seconds,review,embedded,renderer='hardware',affinity='default'):
    state=device.native_request()
    if any(state.get(k) for k in ('game_active','recordings','recording_due_soon','timeshift_enabled','critical_operation')):
        raise RuntimeError('The receiver must be idle before swapping a frontend')
    target='/usr/bin/magicbox-game';old=device.get(target);new=frontend.read_bytes()
    if new[:7]!=bytes([127,69,76,70,1,1,1]):raise RuntimeError('Expected a native ELF32 little endian frontend')
    previous=hashlib.sha256(old).hexdigest();candidate=hashlib.sha256(new).hexdigest()
    collection=json.loads(Path(json.loads((ROOT/'private/nostalji-active-build.json').read_text())['collection']).read_text())
    expected=next(r['sha256'] for r in collection['game_payloads'] if r['target']==target)
    if previous!=expected:raise RuntimeError('Inspect the existing frontend trial before proceeding')
    out=ROOT/'private'/('game-frontend-trial-'+datetime.now().strftime('%Y%m%d-%H%M%S'));out.mkdir(mode=0o700)
    (out/'original').write_bytes(old)
    lease=dict(phase='prepared',target=target,original_sha256=previous,candidate_sha256=candidate)
    def save():(out/'lease.json').write_text(json.dumps(lease,indent=2)+'\n')
    save();stage=target+'.trial-'+uuid.uuid4().hex;committed=False
    def replace(before,after):
        source=device.identity_source()+"""import hashlib,os,subprocess
p=Path(%r);s=Path(%r)
assert not p.is_symlink() and not s.is_symlink()
assert hashlib.sha256(p.read_bytes()).hexdigest()==%r and hashlib.sha256(s.read_bytes()).hexdigest()==%r
s.chmod(0o755)
env=dict(os.environ,LD_TRACE_LOADED_OBJECTS='1',LD_BIND_NOW='1')
r=subprocess.run([str(s)],env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=10)
assert r.returncode==0 and 'not found' not in r.stdout and 'undefined symbol' not in r.stdout
os.replace(str(s),str(p));os.sync();print('FRONTEND_REPLACED')
"""%(target,stage,before,after)
        result=device.script(source)
        if 'FRONTEND_REPLACED' not in result:raise RuntimeError(result[-1000:])
    try:
        device.put(stage,new);committed=True;replace(previous,candidate);lease['phase']='trial-active';save()
        args=[sys.executable,str(Path(__file__).with_name('trial-game-core.py')),core,str(binary),'--seconds',str(seconds)]
        if review:args.append('--review')
        args+=['--renderer',renderer]
        args+=['--affinity',affinity]
        environment=dict(os.environ)
        if embedded:environment['MAGICBOX_GAME_STATIC_CORE']=core
        subprocess.run(args,check=True,env=environment)
    finally:
        if committed:
            if device.native_request().get('game_active'):raise RuntimeError('Preserve the leased frontend until its game is closed')
            actual=hashlib.sha256(device.get(target)).hexdigest()
            if actual==candidate:device.put(stage,old);replace(candidate,previous)
            elif actual!=previous:raise RuntimeError('The frontend changed outside this trial')
            lease['phase']='original-restored';save()
        try:
            with device.ftp() as ftp:ftp.delete(stage)
        except Exception:pass
    print('FRONTEND_TRIAL_COMPLETE '+str(out),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('core',choices=('cps1','cps2','neogeo'));p.add_argument('binary',type=Path);p.add_argument('frontend',type=Path);p.add_argument('--seconds',type=int,default=10);p.add_argument('--review',action='store_true');p.add_argument('--embedded-engine',action='store_true');p.add_argument('--renderer',choices=('hardware','software','palette32','compare'),default='hardware');p.add_argument('--affinity',choices=('default','split','reverse'),default='default');a=p.parse_args();main(a.core,a.binary,a.frontend,a.seconds,a.review,a.embedded_engine,a.renderer,a.affinity)
