"""Measure visible framebuffer submissions and ALSA delivery together during gameplay."""
from datetime import datetime,timezone
import argparse
import hashlib
import json
import os
from pathlib import Path
import time
import threading
import device
ROOT=Path(__file__).resolve().parents[2]

def main(label,seconds,exercise=False):
    if label not in ('sf2','sfa','mslug') or not 5<=seconds<=45:raise ValueError('Unsupported game or duration')
    before=device.native_request()
    if not before.get('game_active') or not before.get('game_ready') or before.get('game_paused') or before.get('game_name')!=label+'.zip':
        raise RuntimeError('Start the expected game and resume gameplay first')
    if any(before.get(k) for k in ('recordings','recording_due_soon','critical_operation','timeshift_enabled')):
        raise RuntimeError('Do not benchmark during a recording or critical operation')
    initial=(before['volume'],before['muted'])
    device.native_request('volume',level=15,muted=False)
    report=dict(started_at=datetime.now(timezone.utc).isoformat(),game=label,
        enigma2_sha256=hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest(),
        emulator_core_sha256=hashlib.sha256(device.get('/usr/lib/magicbox/games/'+before['game_core']+'_libretro.so')).hexdigest(),
        frontend_sha256=hashlib.sha256(device.get('/usr/bin/magicbox-game')).hexdigest(),
        python_initialized=before['python_initialized'],target_fps=50,
        scope='Independent read-only OSD framebuffer marker observation, native render counters and ALSA PCM delivery; physical HDMI audio is not recorded')
    if os.environ.get('MAGICBOX_GAME_STATIC_CORE')==before['game_core']:
        report['unused_core_library_sha256']=report['emulator_core_sha256']
        report['emulator_core_sha256']=report['frontend_sha256']
        report['engine_linkage']='embedded'
    stop_input=threading.Event();input_thread=None;input_errors=[];input_events=[]
    def exercise_inputs():
        # Only this thread writes native requests while the read-only observer runs.
        patterns=[130,3,66,2] if label=='mslug' else [130,18,66,3]
        index=0
        while not stop_input.is_set():
            buttons=patterns[index%len(patterns)];index+=1
            try:
                device.native_request('game_input',buttons=buttons,duration_ms=800)
                input_events.append(dict(seconds=time.monotonic()-started,buttons=buttons))
            except Exception as error:
                input_errors.append(str(error));return
            if stop_input.wait(1):return
    try:
        device.native_request('game_benchmark',enabled=True);time.sleep(.25)
        before=device.native_request();started=time.monotonic()
        source="""import subprocess,json,struct,os,time
from pathlib import Path
pid=json.loads(Path('/tmp/magicbox-native-control/runtime.json').read_text())['pid']
paths=[]
for p in Path('/proc').glob('[0-9]*/cmdline'):
 try:
  if not any(line=='PPid:'+chr(9)+str(pid) for line in (p.parent/'status').read_text().splitlines()):continue
  args=p.read_bytes().split(bytes([0]))
  if b'--shared' in args:paths.append((args[args.index(b'--shared')+1].decode(),int(p.parent.name)))
 except OSError:pass
assert len(paths)==1,'Expected one owned native game worker'
path,worker=paths[0]
with Path(path).open('rb') as f:version=struct.unpack('<II',f.read(8))[1]
observer='/tmp/magicbox-native-game-fps-v4' if version==4 else '/tmp/magicbox-native-game-fps'
arguments=[observer,str(%r),str(%r),path]
marker=%r
if marker[0]>=0 and marker[1]>=0:arguments+=list(map(str,marker))
def cpu(process):
 a=Path('/proc/'+str(process)+'/stat').read_text().rsplit(')',1)[1].split()
 return (int(a[11])+int(a[12]))/os.sysconf('SC_CLK_TCK')
cpu_before={p:cpu(p) for p in [pid,worker]};started=time.monotonic()
r=subprocess.run(arguments,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=%r)
assert r.returncode==0,'Framebuffer observer failed'
result=json.loads(r.stdout)
result['process_cpu_seconds']={'gui':cpu(pid)-cpu_before[pid],'emulator':cpu(worker)-cpu_before[worker]}
result['process_cpu_interval_seconds']=time.monotonic()-started
print('GAME_FB_OBSERVED='+json.dumps(result))
"""%(seconds,before['game_frames'],[before.get('game_marker_x',-1),before.get('game_marker_y',-1)],seconds+4)
        if exercise:
            input_thread=threading.Thread(target=exercise_inputs,name='game-test-input')
            input_thread.start()
        try:
            output=device.script(source,timeout=seconds+10)
        finally:
            stop_input.set()
            if input_thread is not None:input_thread.join(timeout=8)
            if input_thread is not None and input_thread.is_alive():raise RuntimeError('Input exercise did not stop')
        after=device.native_request();elapsed=time.monotonic()-started
        rows=[r.split('=',1)[1] for r in output.splitlines() if r.startswith('GAME_FB_OBSERVED=')]
        if len(rows)!=1:raise RuntimeError(output[-1200:])
        observed=json.loads(rows[0]);native=(after['game_duration_ms']-before['game_duration_ms'])/1000
        pcm=after['game_pcm_frames']-before['game_pcm_frames']
        report.update(framebuffer_observer=observed,host_interval_seconds=elapsed,native_interval_seconds=native,
            emulated_fps=(after['game_frames']-before['game_frames'])/native,
            rendered_fps=(after['game_video_frames']-before['game_video_frames'])/native,
            submitted_fps=(after['game_presented_frames']-before['game_presented_frames'])/native,
            pcm_frames=pcm,pcm_frames_per_second=pcm/native,
            audio_underruns=after['game_audio_underruns']-before['game_audio_underruns'],
            audio_error=after['game_audio_error'],pcm_state=after['game_pcm_state'],
            audio_peak=after['game_audio_peak'],volume_during=after['volume'],muted_during=after['muted'],
            osd=[after['game_osd_width'],after['game_osd_height']],accelerated=after['game_surface_accelerated'],surface_bpp=after.get('game_surface_bpp'),
            input_exercise=exercise,input_events=input_events,input_errors=input_errors,renderer=after.get('game_renderer'))
        report['passed']=(observed['observed_fps']>=50 and observed['minimum_1s_fps']>=50
            and observed['audio_error']==0 and observed['audio_underruns']==0 and observed['pcm_state']==3
            and 45600<=observed['pcm_frames_per_second']<=50400 and observed['audio_peak']>0
            and not report['muted_during'] and report['volume_during']>0
            and report['osd'] in ([1280,720],[720,576]) and observed['framebuffer']==report['osd']
            and after['game_active'] and after['game_name']==label+'.zip' and not input_errors)
        out=ROOT/'private/games-device-test';out.mkdir(mode=0o700,exist_ok=True)
        (out/(label+'-fps-report.json')).write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,ensure_ascii=False),flush=True)
    finally:
        stop_input.set()
        if input_thread is not None:input_thread.join(timeout=8)
        try:device.native_request('game_benchmark',enabled=False)
        finally:device.native_request('volume',level=initial[0],muted=initial[1])

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('label',choices=('sf2','sfa','mslug'));p.add_argument('--seconds',type=int,default=30);p.add_argument('--exercise',action='store_true');a=p.parse_args();main(a.label,a.seconds,a.exercise)
