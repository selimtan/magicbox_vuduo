"""Exercise C++ IPTV/favorites and a disposable H.264 file through native keys.

The receiver is never flashed. Personal media, accounts and NAS settings are
preserved. The diagnostic clip is staged only on the receiver's existing HDD.
"""
import argparse,hashlib,importlib.util,json,time,uuid
from datetime import datetime,timezone
from ftplib import error_perm
from pathlib import Path
from PIL import Image,ImageChops
import device
ROOT=Path(__file__).resolve().parents[2]
ORDER=[0,1,5,2,6,3,4]

def optional(path):
    try:return device.get(path)
    except error_perm as error:
        if str(error).startswith('550'):return None
        raise

def raw():return device.native_request(timeout=5)
def state():
    value=raw()
    if any(value.get(key) for key in ('recordings','recording_due_soon','critical_operation','timeshift_enabled')):
        raise RuntimeError('Recording, timeshift or critical operation in progress; leave the receiver running')
    return value

def key(code):
    state();device.native_request('key',code=code);time.sleep(.12)

def wait(predicate,timeout=30):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        value=state()
        if predicate(value):return value
        time.sleep(.12)
    raise RuntimeError('Native regression check did not reach the expected state')

def tab(target):
    current=state()
    if current['panel_open']:raise RuntimeError('A receiver dialog is open; do not navigate it automatically')
    if current['fullscreen']:
        key(128 if current['media_active'] else 103)
    for _ in range(8):
        current=state()
        if current['tab']==target:return wait(lambda value:not value['loading'])
        position=ORDER.index(current['tab']);destination=ORDER.index(target)
        forward=(destination-position)%len(ORDER);backward=(position-destination)%len(ORDER)
        key(407 if forward<=backward else 412)
        if state()['fullscreen'] and state()['tab']!=target:key(103)
    raise RuntimeError('Native visual tab order changed')

def select(index):
    initial=state()
    if not 0<=index<initial['rows']:raise RuntimeError('Expected row is absent; refresh the changed directory first')
    for _ in range(initial['rows']+2):
        current=state()
        if current['selection']==index:return current
        key(108 if current['selection']<index else 103)
    raise RuntimeError('List selection could not be reached')

def live_row():
    current=tab(1)
    if current['selected_kind']=='stream' and current['selected_group']=='live':return current
    for index in range(min(current['rows'],20)):
        row=select(index)
        if row['selected_kind']=='stream' and row['selected_group']=='live':return row
        if row['selected_kind']=='category' and row['selected_group']=='live':
            key(352);child=wait(lambda value:not value['loading'])
            if child['rows'] and child['selected_kind']=='stream' and child['selected_group']=='live':return child
            key(174);wait(lambda value:not value['loading'])
    raise RuntimeError('No live IPTV channel was available for the device check')

def directory_index(path,wanted):
    # This host/admin helper reads directory metadata; playback still uses only
    # the C++ application's real list and key handling.
    source=r'''from pathlib import Path
import json
path=Path(%r);wanted=%r
extensions={'.ac3','.dts','.flac','.m4a','.mp2','.mp3','.ogg','.wav','.wma','.aac','.ts','.trp','.avi','.divx','.f4v','.flv','.img','.ifo','.iso','.m2ts','.m4v','.mkv','.mov','.mp4','.mpeg','.mpg','.mts','.vob','.wmv','.bdmv','.asf','.stream','.webm','.m3u','.e2pls'}
folders=[];files=[]
for entry in path.iterdir():
    if entry.name.startswith('.'):continue
    try:
        folder=entry.is_dir()
        if not folder and not entry.is_file():continue
        if not folder and entry.suffix.lower() not in extensions:continue
        if folder:folders.append((entry.name.encode('utf-8','surrogateescape'),entry.name))
        else:
            title=entry.name
            if entry.suffix.lower() in ('.ts','.trp'):
                try:
                    lines=Path(str(entry)+'.meta').read_text(errors='replace').splitlines()
                    if len(lines)>1 and lines[1]:title=lines[1]
                except OSError:pass
            files.append((-entry.stat().st_mtime_ns,title.encode('utf-8','surrogateescape'),entry.name))
    except OSError:continue
rows=[name for _,name in sorted(folders)]+[name for _,_,name in sorted(files)]
index=rows.index(wanted)+(0 if path==Path('/') else 1)
print('REGRESSION_INDEX='+json.dumps({'index':index}))
'''%(path,wanted)
    output=device.script(source)
    rows=[line.split('=',1)[1] for line in output.splitlines() if line.startswith('REGRESSION_INDEX=')]
    if len(rows)!=1:raise RuntimeError('Media directory index could not be read')
    return json.loads(rows[0])['index']

def main(fixture,allow_unavailable_nostalji=False):
    previous=json.loads((ROOT/'private/nostalji-device-validation.json').read_text())
    nostalji_verified=previous.get('passed') is True and previous.get('runtime')=='cpp'
    transaction=Path(json.loads((ROOT/'private/nostalji-active-transaction.json').read_text())['directory'])
    installed=json.loads((transaction/'manifest.json').read_text())
    expected=next(row['sha256'] for row in installed['rows'] if row['target']=='/usr/bin/enigma2')
    if hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest()!=expected:raise RuntimeError('Installed core changed after validation')
    if not nostalji_verified:
        required=('source_transport_timeout','exact_channel_name_verified','fullscreen_up_returns_to_list','no_stale_autoplay_after_leaving','menu_selects_settings')
        if (not allow_unavailable_nostalji or previous.get('runtime')!='cpp'
                or previous.get('python_initialized') is not False or previous.get('core_sha256')!=expected
                or not all(previous.get(key) is True for key in required)):
            raise RuntimeError('The Nostalji playback or explicit unavailable-source UI evidence must be recorded first')
    data=fixture.read_bytes()
    if not 1024<len(data)<32*1024*1024:raise RuntimeError('Expected a small, locally generated diagnostic clip')
    settings=device.get('/etc/enigma2/settings')
    original_home=next((line.split('=',1)[1] for line in settings.decode().splitlines() if line.startswith('config.EMC.movie_homepath=')),'/media/hdd/movie')
    original_favorites=optional('/etc/enigma2/magicbox-favorites/favorites.json')
    remote='/media/hdd/000-MagicBoxCPP-Test-'+uuid.uuid4().hex+'.mp4'
    public_name=Path(remote).name
    resume_key=hashlib.sha256(remote.encode()).hexdigest()
    initial_resume=optional('/etc/enigma2/magicbox-media/resume.json')
    out=ROOT/'private/nostalji-review';out.mkdir(exist_ok=True)
    checks={};staged=False;media_depth=0;cleanup_error=None
    try:
        current=live_row()
        # Eight-row paging preserves row position and does not wrap.
        if current['rows']>8:
            select(0);key(106)
            if state()['selection']!=8:raise RuntimeError('Right did not move eight rows')
            key(105)
            if state()['selection']!=0:raise RuntimeError('Left did not return to the first row')
            key(105)
            if state()['selection']!=0:raise RuntimeError('Paging wrapped before the first page')
            checks['eight_row_paging_no_wrap']=True
        before=state();key(400)
        wait(lambda value:value['selected_favorite']!=before['selected_favorite'],timeout=5)
        time.sleep(.4);key(400)
        wait(lambda value:value['selected_favorite']==before['selected_favorite'],timeout=5)
        deadline=time.monotonic()+10
        while time.monotonic()<deadline:
            after=optional('/etc/enigma2/magicbox-favorites/favorites.json')
            if (json.loads(after) if after else None)==(json.loads(original_favorites) if original_favorites else None):break
            time.sleep(.2)
        else:raise RuntimeError('The favorite toggle did not restore the original favorites')
        checks['favorites_round_trip_preserved']=True
        key(352)
        live=wait(lambda value:value['fullscreen'] and value['playback_ready'] and value['video_width']>0)
        checks['existing_live_iptv_video_metadata']=True
        key(103);wait(lambda value:not value['fullscreen'])
        # Make rapid selections, then leave before a preview may reopen a view.
        key(108);key(103);tab(2);time.sleep(1)
        if state()['fullscreen']:raise RuntimeError('An old preview reopened full screen')
        checks['preview_cancellation_after_leaving']=True
        # Preserve the existing NAS preference; visit the HDD through parent rows.
        parts=Path(original_home).parts
        if len(parts)<2 or parts[1]!='media':raise RuntimeError('Unexpected media home; leave the user preference unchanged')
        source="from pathlib import Path\nimport os,json\np=Path('/media/hdd');s=os.statvfs(str(p))\nassert p.is_dir() and not p.is_symlink() and not(s.f_flag&os.ST_RDONLY) and s.f_bavail*s.f_frsize>%d\nprint('REGRESSION_HDD_READY')"%(2*len(data)+16*1024*1024)
        if 'REGRESSION_HDD_READY' not in device.script(source):raise RuntimeError('The existing HDD is not ready')
        device.put(remote,data);staged=True
        if hashlib.sha256(device.get(remote)).hexdigest()!=hashlib.sha256(data).hexdigest():raise RuntimeError('Diagnostic clip transfer differed')
        for _ in range(len(parts)-2):
            select(0);key(352);wait(lambda value:not value['loading']);media_depth+=1
        select(directory_index('/media','hdd'));key(352);wait(lambda value:not value['loading']);media_depth+=1
        # This public fixture was added externally after the folder was cached.
        key(399);wait(lambda value:not value['loading'])
        select(directory_index('/media/hdd',public_name));key(352)
        movie=wait(lambda value:value['media_active'] and value['fullscreen'] and value['video_width']==640 and value['video_height']==360 and value['play_length_pts']>600*90000,timeout=40)
        time.sleep(1.5);device.screenshot(out/'native-media-video-a.png',mode='video')
        time.sleep(1.5);device.screenshot(out/'native-media-video-b.png',mode='video')
        first=Image.open(out/'native-media-video-a.png').convert('RGB').crop((90,80,1190,570))
        second=Image.open(out/'native-media-video-b.png').convert('RGB').crop((90,80,1190,570))
        if ImageChops.difference(first,second).getbbox() is None:raise RuntimeError('The H.264 file did not expose changing decoded video')
        checks['native_media_changing_decoded_video']=True
        key(119);paused=wait(lambda value:value['paused'])
        time.sleep(1.2);position=state()['play_position_pts'];time.sleep(2)
        if abs(state()['play_position_pts']-position)>90000:raise RuntimeError('Media pause did not stop the playback clock')
        checks['native_media_pause']=True
        for code,seconds in ((7,60),(4,15),(2,-15),(7,60),(5,-60),(10,300),(8,-300)):
            before=state()['play_position_pts'];key(code)
            wait(lambda value:abs((value['play_position_pts']-before)/90000-seconds)<3,timeout=8)
        checks['media_1_3_4_6_7_9_seek']=True
        device.screenshot(out/'native-media-paused-before-audio.png',mode='video')
        key(392);wait(lambda value:value['panel_open']);key(174);wait(lambda value:not value['panel_open'])
        device.screenshot(out/'native-media-paused-after-audio.png',mode='video')
        checks['native_audio_selection_dialog']=True
        device.screenshot(out/'native-media-osd.png')
        key(119);wait(lambda value:not value['paused']);time.sleep(1.5)
        device.screenshot(out/'native-media-after-seek-a.png',mode='video')
        time.sleep(1.5);device.screenshot(out/'native-media-after-seek-b.png',mode='video')
        first=Image.open(out/'native-media-after-seek-a.png').convert('RGB').crop((90,80,1190,570))
        second=Image.open(out/'native-media-after-seek-b.png').convert('RGB').crop((90,80,1190,570))
        if ImageChops.difference(first,second).getbbox() is None:raise RuntimeError('Decoded video did not resume after seeking and the audio dialog')
        checks['decoded_video_resumes_after_seek_and_audio_dialog']=True
        key(128);wait(lambda value:not value['media_active'] and not value['fullscreen'])
        checks['media_stop_returns_to_list']=True
    finally:
        try:
            current=raw()
            if current.get('media_active'):device.native_request('key',code=128);time.sleep(.5)
            if staged:
                with device.ftp() as client:client.delete(remote)
                # Remove only the diagnostic resume key. Preserve concurrent user entries.
                source=r'''from pathlib import Path
import json,os
p=Path('/etc/enigma2/magicbox-media/resume.json')
if p.is_file() and not p.is_symlink():
    data=json.loads(p.read_text());data.pop(%r,None)
    if not data and %r:p.unlink()
    else:
        temporary=p.with_suffix('.diagnostic-cleanup')
        assert not temporary.exists()
        temporary.write_text(json.dumps(data,separators=(',',':')));temporary.chmod(0o600);os.replace(str(temporary),str(p))
print('REGRESSION_MEDIA_CLEANED')
'''%(resume_key,initial_resume is None)
                device.script(source)
            if not current.get('recordings') and not current.get('critical_operation'):
                if media_depth:
                    device.native_request('key',code=399);time.sleep(.4)
                    for _ in range(media_depth):key(174);wait(lambda value:not value['loading'])
                if nostalji_verified:
                    tab(5);wait(lambda value:value['fullscreen'] and value['playback_ready'])
                else:
                    live_row();key(352);wait(lambda value:value['fullscreen'] and value['playback_ready'])
        except Exception as error:
            # Preserve the primary failure, while leaving the owned clip pathname
            # in the private report for a deliberate cleanup on reconnection.
            (out/'native-regression-cleanup-pending.json').write_text(json.dumps({'owned_test_clip':remote,'media_depth':media_depth})+'\n')
            cleanup_error=error
    if cleanup_error is not None:
        raise RuntimeError('Native regression cleanup needs attention; no passed result was recorded') from cleanup_error
    after=device.get('/etc/enigma2/settings')
    final_home=next((line for line in after.splitlines() if line.startswith(b'config.EMC.movie_homepath=')),None)
    before_home=next((line for line in settings.splitlines() if line.startswith(b'config.EMC.movie_homepath=')),None)
    if final_home!=before_home:raise RuntimeError('The original NAS/media preference changed')
    checks['original_media_home_preserved']=True
    record=dict(passed=True,verified_at=datetime.now(timezone.utc).isoformat(),core_sha256=expected,runtime='cpp',python_bridge=False,python_initialized=False,nostalji_playback_verified=nostalji_verified,synthetic_h264_media=True,checks=checks,scope='Independent receiver IPTV/favorites/media checks; does not certify Nostalji playback, flash, universal formats or end-to-end latency')
    (ROOT/'private/native-device-regressions.json').write_text(json.dumps(record,indent=2)+'\n');print(json.dumps(record))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--media-file',type=Path,required=True);parser.add_argument('--allow-unavailable-nostalji-source',action='store_true');args=parser.parse_args();main(args.media_file,args.allow_unavailable_nostalji_source)
