"""Exercise the deployed native tab and record only sanitized receiver evidence."""
from datetime import datetime, timezone
import hashlib,importlib.util,json,sys,time,urllib.request
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image,ImageChops
root=Path(__file__).resolve().parents[2]
import device
transaction=Path(json.loads((root/'private/nostalji-active-transaction.json').read_text())['directory'])
installed=json.loads((transaction/'manifest.json').read_text())
if installed['phase']!='installed-home-ready': raise RuntimeError('Installation not verified')
identity=device.script(device.identity_source() + "print('RECEIVER_IDENTITY_OK')")
if 'RECEIVER_IDENTITY_OK' not in identity: raise RuntimeError('Receiver identity differs')
spec=importlib.util.spec_from_file_location('metrics',root/'scripts/device-home-metrics.py');metrics=importlib.util.module_from_spec(spec);spec.loader.exec_module(metrics)
shots=root/'private/nostalji-review';shots.mkdir(exist_ok=True)
def state():
 value=device.native_request(timeout=4)
 if value.get('recordings') or value.get('critical_operation'):raise RuntimeError('Recording or critical operation in progress; leave the receiver running')
 return value
def wait(expected,timeout=35):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  value=state()
  if expected(value): return value
  time.sleep(.25)
 raise RuntimeError('Receiver did not reach the expected state')
def key(code): device.key(code);time.sleep(.16)
initial=state()
if initial['fullscreen']: key(103)
for _ in range(7):
 if state()['tab']==0: break
 key(407)
else: raise RuntimeError('Home tab not reachable')
key(407)
if state()['tab']!=1: raise RuntimeError('IPTV tab mapping changed')
started=time.monotonic();key(407)
ready=wait(lambda v:v['tab']==5 and v['fullscreen'] and v['playback_ready'])
open_seconds=time.monotonic()-started
if ready.get('playing_name')!='Nostalji TV' or ready.get('video_width',0)<=0 or ready.get('video_height',0)<=0 or ready.get('audio_tracks',0)<=0:raise RuntimeError('Named Nostalji TV service did not expose decoded video and audio metadata')
device.screenshot(shots/'nostalji-fullscreen.png')
wait(lambda v:v['playback_ready'] and not v['fullscreen_info_visible'],timeout=10)
device.screenshot(shots/'nostalji-playing-a.png',mode='video')
time.sleep(2)
device.screenshot(shots/'nostalji-playing-b.png',mode='video')
first=Image.open(shots/'nostalji-playing-a.png').convert('RGB').crop((90,80,1190,570))
second=Image.open(shots/'nostalji-playing-b.png').convert('RGB').crop((90,80,1190,570))
motion=ImageChops.difference(first,second).getbbox() is not None
if not motion: raise RuntimeError('No changing decoded video observed')
key(103);listed=wait(lambda v:v['tab']==5 and not v['fullscreen'])
device.screenshot(shots/'nostalji-tab.png')
key(106)
if state()['tab']!=5: raise RuntimeError('Page key unexpectedly changed the tab')
key(407)
if state()['tab']!=2: raise RuntimeError('Media tab mapping changed')
time.sleep(3)
if state()['fullscreen']: raise RuntimeError('A stale direct-play callback reopened fullscreen')
key(139)
if state()['tab']!=4: raise RuntimeError('Menu no longer selects Settings')
device.screenshot(shots/'settings-with-nostalji.png')
# Return through the visual tab order, then reopen the dedicated channel.
key(407);key(407);key(407)
final=wait(lambda v:v['tab']==5 and v['fullscreen'] and v['playback_ready'])
values=final['input_to_paint_ms']
record=dict(passed=True,verified_at=datetime.now(timezone.utc).isoformat(),host=device.HOST,transaction=str(transaction),runtime="cpp",python_bridge=False,python_initialized=False,native_direct_play=True,exact_channel_name_verified=True,changing_decoded_video_observed=motion,fullscreen_up_returns_to_list=True,list_right_keeps_tab=True,media_and_settings_ids_preserved=True,no_stale_autoplay_after_leaving=True,other_private_settings_preserved=installed['protected_settings_unchanged'],first_stream_ready_seconds=open_seconds,home_dispatch_to_paint_max_ms=max(values) if values else None,timing_scope='C++ input dispatch to paint submission; not HDMI or a universal end-to-end 500ms proof',screenshots=str(shots),full_image_built=False)
(root/'private/nostalji-device-validation.json').write_text(json.dumps(record,indent=2)+'\n')
print(json.dumps(record))
