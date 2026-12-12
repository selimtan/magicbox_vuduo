"""Run one short-lived read-only framebuffer sampler on the native receiver."""
import argparse
from datetime import datetime,timezone
import importlib.util
import json
from pathlib import Path
import sys
import uuid

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/'magicbox-launcher'))
import device

def module(name,filename):
    spec=importlib.util.spec_from_file_location(name,ROOT/'scripts'/filename)
    result=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result

def measure(key,roi,backend='evdev'):
    if backend not in ('evdev','http'):
        raise ValueError('Unsupported input backend')
    identity=module('native_identity','device-restore-private.py').native_identity()
    metrics=module('native_metrics','device-home-metrics.py')
    before=metrics.snapshot()
    temporary='/tmp/magicbox-fb-measure-'+uuid.uuid4().hex+'.py'
    device.put(temporary,device.checked_source((ROOT/'scripts/receiver-framebuffer-transition.py').read_text()).encode())
    try:
        command='python3 '+temporary+' --key '+str(int(key))+' --roi '+' '.join(str(int(value)) for value in roi)+' --backend '+backend
        output=device.shell(command,timeout=15)
        prefix='MAGICBOX_FRAMEBUFFER_TRANSITION='
        rows=[json.loads(line[len(prefix):]) for line in output.splitlines() if line.startswith(prefix)]
        if len(rows)!=1:
            raise RuntimeError('Receiver did not return framebuffer measurement: '+output[-2000:])
        result=rows[0]
        after=metrics.snapshot()
        result.update(observed_at=datetime.now(timezone.utc).isoformat(),receiver=identity,
            native_before=dict(tab=before['tab'],selection=before['selection'],loading=before['loading']),
            native_after=dict(tab=after['tab'],selection=after['selection'],loading=after['loading']))
        path=ROOT/'private'/('framebuffer-transition-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8]+'.json')
        path.write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(dict(saved=str(path),key=key,input_backend=backend,first_visible_change_ms=result['first_visible_change_ms'],
            sampled_stable_roi_ms=result['sampled_stable_roi_ms'],max_sample_ms=result.get('max_sample_ms'),
            native_after=result['native_after'],all_menus_verified=False)))
        return result
    finally:
        with device.ftp() as client:
            client.delete(temporary)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--key',type=int,choices=(103,108,105,106,407,412,139,174,352),required=True)
    parser.add_argument('--roi',type=int,nargs=4,required=True)
    parser.add_argument('--backend',choices=('evdev','http'),default='evdev')
    args=parser.parse_args()
    measure(args.key,tuple(args.roi),args.backend)
