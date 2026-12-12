"""Exercise the user's selected NAS movie through the native media controls.

No movie or sidecar is written. Only this movie's temporary test resume entry
is restored, preserving other entries, before leaving the movie playing.
"""
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
from pathlib import Path
import sys
import time

from PIL import Image, ImageChops
import device

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'private/media-film-20261116'
spec = importlib.util.spec_from_file_location('reg',
    Path(__file__).with_name('verify-native-regressions.py'))
reg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reg)


def main():
    plan = json.loads((OUT / 'test-plan.json').read_text())
    film = plan['film']
    initial = reg.state()
    if (not initial['media_active'] or not initial['fullscreen']
            or initial['playing_name'] != Path(film).name or initial['panel_open']):
        raise RuntimeError('The expected movie is not the active native media service')
    continuing = '--finish-controls' in sys.argv[1:]
    report = dict(passed=False, started_at=datetime.now(timezone.utc).isoformat(),
        film=film, core_sha256=hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest(),
        runtime='cpp', python_initialized=initial['python_initialized'],
        duration_seconds=initial['play_length_pts']/90000,
        checks={}, seeks=[], screenshots={},
        audio_scope='Track metadata and native selection dialog; audible output is not recorded',
        video_scope='Composite video and OSD; checks include opaque overlays above the decoder',
        timing_scope='Host-observed playback position acknowledgement, including transport '
                     'and the native position timer; not HDMI latency')
    if continuing:
        previous = json.loads((OUT/'report.json').read_text())
        if (previous['core_sha256'] != report['core_sha256']
                or previous.get('video_scope') != report['video_scope']
                or len(previous['seeks']) != 8
                or not all(row.get('changing_video_after_seek') for row in previous['seeks'])):
            raise RuntimeError('Completed seeks from this exact core are required')
        (OUT/'before-paused-position-observation.json').write_text(
            json.dumps(previous,indent=2)+'\n')
        report = previous
        for field in ('error','error_type','finished_at'):
            report.pop(field,None)
        report['controls_continued_at'] = datetime.now(timezone.utc).isoformat()

    def save():
        (OUT / 'report.json').write_text(json.dumps(report, indent=2)+'\n')

    def shot(name, mode='all'):
        device.screenshot(OUT / (name+'.png'), mode=mode)
        report['screenshots'][name] = str(OUT / (name+'.png'))
        save()

    def moving(name):
        for attempt in range(2):
            # Video-only capture bypasses an opaque OSD hiding the movie.
            # Keep the crop above the information bar to require visible film.
            shot(name+'-a');time.sleep(2);shot(name+'-b')
            a = Image.open(OUT / (name+'-a.png')).convert('RGB').crop((90,80,1190,520))
            b = Image.open(OUT / (name+'-b.png')).convert('RGB').crop((90,80,1190,520))
            if ImageChops.difference(a,b).getbbox() is not None:
                return True
            time.sleep(1)
        raise RuntimeError('Changing movie frames were not visible in the composite image: '+name)

    def pause(value):
        if reg.state()['paused'] != value:
            reg.key(119)
        return reg.wait(lambda s:s['paused']==value)

    def seek(code, seconds, label):
        before = reg.state()
        if before['paused'] or before['panel_open']:
            raise RuntimeError('Expected uninterrupted playback before a seek')
        target = before['play_position_pts']/90000 + seconds
        started = time.monotonic()
        row = dict(key=label, requested_seconds=seconds,
                   before_seconds=before['play_position_pts']/90000,
                   requested_target_seconds=target)
        report['seeks'].append(row);save()
        reg.key(code)
        # NAS/demuxer preroll may pause the movie clock during a seek. Check
        # the requested target and possible subsequent playback, rather than
        # treating the entire wall-clock wait as uninterrupted playback.
        result = reg.wait(lambda s:target-2 <= s['play_position_pts']/90000
                         <= target+(time.monotonic()-started)+2, timeout=10)
        row.update(after_seconds=result['play_position_pts']/90000,
                   observed_position_ready_ms=(time.monotonic()-started)*1000)
        save()
        if seconds == 300:
            pause(True);shot('film-forward-5min');pause(False)
        if seconds == -300:
            pause(True);shot('film-back-5min');pause(False)
        time.sleep(1)
        row['changing_video_after_seek'] = moving('seek-'+label)
        save();print(json.dumps(row),flush=True)

    save()
    try:
        if not continuing:
            report['checks']['changing_movie_video'] = moving('film-playing')
            report['audio_tracks'] = reg.state()['audio_tracks']
            if report['audio_tracks'] < 1:
                raise RuntimeError('The movie has no exposed audio track')
            pause(True);time.sleep(1)
            before = reg.state()['play_position_pts'];time.sleep(2)
            if abs(reg.state()['play_position_pts']-before)>90000:
                raise RuntimeError('The paused movie clock continued')
            shot('film-paused')
            report['checks']['pause_stops_position_clock'] = True
            pause(False);report['checks']['resume_has_changing_video'] = moving('film-resumed')
            for code, seconds, label in ((4,15,'3-plus15'),(2,-15,'1-minus15'),
                    (7,60,'6-plus60'),(5,-60,'4-minus60'),
                    (10,300,'9-plus300'),(8,-300,'7-minus300'),
                    (106,30,'right-plus30'),(105,-30,'left-minus30')):
                seek(code,seconds,label)
        pause(True)
        # The native snapshot caches position on a one-second timer. A pause
        # key acknowledgement precedes that timer: compare settled paused
        # positions, rather than the final stale playing-clock sample.
        time.sleep(1.2)
        report['paused_seeks'] = []
        for code,seconds in ((7,60),(5,-60)):
            before=reg.state()['play_position_pts']
            row=dict(requested_seconds=seconds,before_seconds=before/90000)
            report['paused_seeks'].append(row);save()
            reg.key(code)
            after=reg.wait(lambda s:s['paused'] and
                abs((s['play_position_pts']-before)/90000-seconds)<3,timeout=10)
            row['after_seconds']=after['play_position_pts']/90000;save()
        report['checks']['paused_forward_and_back_60_seconds'] = True
        pause(False);report['checks']['video_after_paused_seeks'] = moving('paused-seek-resumed')
        reg.key(392);audio_state=reg.wait(lambda s:s['panel_open']);shot('film-audio-tracks')
        original_track=audio_state.get('audio_current_track',-1)
        if not 0<=original_track<report['audio_tracks']:
            raise RuntimeError('The native audio dialog did not expose its current track')
        # Selecting the already active nonzero track must also close cleanly.
        for _ in range(original_track):reg.key(108)
        reg.key(352);reg.wait(lambda s:not s['panel_open'])
        report['checks']['selecting_current_audio_track_is_idempotent'] = True
        if report['audio_tracks'] > 1:
            other_track=(original_track+1)%report['audio_tracks']
            reg.key(392);reg.wait(lambda s:s['panel_open'])
            for _ in range(other_track):reg.key(108)
            reg.key(352);reg.wait(lambda s:not s['panel_open'])
            reg.key(392);reg.wait(lambda s:s['panel_open'] and s['audio_current_track']==other_track)
            shot('film-audio-second-selected')
            for _ in range(original_track):reg.key(108)
            reg.key(352);reg.wait(lambda s:not s['panel_open'])
            reg.key(392);reg.wait(lambda s:s['panel_open'] and s['audio_current_track']==original_track)
            reg.key(174);reg.wait(lambda s:not s['panel_open'])
            report['checks']['two_audio_tracks_selected_and_restored'] = True
        report['checks']['native_audio_dialog'] = True
        report['checks']['video_after_audio_dialog'] = moving('audio-dialog-resumed')
        # Verify the native resume prompt against the real checkpoint, then
        # restore this test's cache entry before the final clean start.
        before = reg.state()['play_position_pts'];reg.key(128)
        reg.wait(lambda s:not s['media_active'] and not s['fullscreen'])
        shot('film-stopped-list')
        report['checks']['stop_returns_to_movie_list'] = True
        saved=json.loads(device.get('/etc/enigma2/magicbox-media/resume.json'))[plan['resume_key']]
        if abs(saved-before)>2*90000 or saved<30*90000:
            raise RuntimeError('The movie checkpoint was not recorded')
        reg.key(352)
        reg.wait(lambda s:s['panel_open'] and s.get('panel_kind')=='resume'
                 and s['playing_name']==Path(film).name,timeout=15)
        shot('film-resume-prompt')
        reg.key(352);reg.wait(lambda s:not s['panel_open'])
        reg.wait(lambda s:abs(s['play_position_pts']-saved)<5*90000,timeout=10)
        report['checks']['continue_from_native_checkpoint'] = moving('checkpoint-resumed')
        reg.key(128);reg.wait(lambda s:not s['media_active'] and not s['fullscreen'])
        before_resume = json.loads((OUT/'resume.before.json').read_text()) if plan['resume_existed'] else {}
        original_present = plan['resume_key'] in before_resume
        original_value = before_resume.get(plan['resume_key'])
        program = r'''from pathlib import Path
import json,os
p=Path('/etc/enigma2/magicbox-media/resume.json')
assert p.is_file() and not p.is_symlink()
data=json.loads(p.read_text())
key=%r
if %r:data[key]=%r
else:data.pop(key,None)
if not data and %r:p.unlink()
else:
 temporary=p.with_suffix('.film-test-restore')
 assert not temporary.exists()
 temporary.write_text(json.dumps(data,separators=(',',':')));temporary.chmod(0o600)
 os.replace(str(temporary),str(p))
print('FILM_RESUME_RESTORED')
''' % (plan['resume_key'],original_present,original_value,not plan['resume_existed'])
        if 'FILM_RESUME_RESTORED' not in device.script(program):
            raise RuntimeError('The original movie resume entry could not be restored')
        report['checks']['original_resume_entry_restored'] = True
        reg.key(352);reg.wait(lambda s:s['media_active'] and s['fullscreen'])
        # Existing user resume prompts are left untouched; normally this test
        # began without one, so a fresh start needs no additional dialog key.
        time.sleep(1)
        if reg.state()['panel_open']:
            raise RuntimeError('The original resume prompt is open for the user')
        report['checks']['final_movie_playing'] = moving('final-playing')
        final = reg.state()
        report['final_position_seconds'] = final['play_position_pts']/90000
        report['original_volume_preserved'] = (final['volume'],final['muted']) == (
            plan['initial_state']['volume'],plan['initial_state']['muted'])
        report['settings_file_unchanged'] = device.get('/etc/enigma2/settings') == (OUT/'settings.before').read_bytes()
        if not report['original_volume_preserved'] or not report['settings_file_unchanged']:
            raise RuntimeError('A protected receiver setting changed')
        report['passed'] = True
    except Exception as error:
        report['error_type']=type(error).__name__;report['error']=str(error)
        raise
    finally:
        report['finished_at']=datetime.now(timezone.utc).isoformat();save()
    print(json.dumps(dict(passed=report['passed'],checks=report['checks'],report=str(OUT/'report.json'))),flush=True)


if __name__ == '__main__':
    main()
