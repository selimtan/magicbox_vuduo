"""Exercise installed native Games through real receiver keys, preserving private settings."""
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import time
import device

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'private/games-device-test'
ORDER=[0,1,5,2,6,3,4]

def state():
    value=device.native_request(timeout=8)
    if any(value.get(key) for key in ('recordings','recording_due_soon','critical_operation','timeshift_enabled')):
        raise RuntimeError('Receiver is recording or busy')
    return value

def wait(predicate,timeout=25):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        value=state()
        if predicate(value):return value
        time.sleep(.2)
    raise RuntimeError('The expected Games state was not reached')

def key(code):
    device.native_request('key',code=code,timeout=8)
    time.sleep(.15)

def games_tab():
    s=state()
    if s.get('game_active'):
        key(174);wait(lambda v:not v.get('game_active'))
    s=state()
    if s['panel_open']:raise RuntimeError('Close the existing dialog before testing Games')
    if s['fullscreen']:key(128 if s['media_active'] else 103)
    key(139)
    for _ in range(4):
        s=state()
        if s['tab']==6:return wait(lambda v:not v['loading'])
        key(412)
    raise RuntimeError('Games is absent from the visual tab order')

def open_core(core):
    s=games_tab()
    for _ in range(4):
        if s.get('selected_kind') in ('game-core','games-settings'):break
        key(174);s=games_tab()
    else:raise RuntimeError('Games root not reached')
    for _ in range(s['selection']):
        if s['selected_group'] == core:
            break
        key(103)
        s=state()
    for _ in range(s['rows']):
        if s['selected_kind']=='game-core' and s['selected_group']==core:
            key(352)
            return wait(lambda v:not v['loading'])
        key(108)
        s=state()
    raise RuntimeError('Games system unavailable: '+core)

def launch(core):
    s=open_core(core)
    if s['selected_kind']!='game-file':raise RuntimeError('No compatible game is available for '+core)
    key(352)
    return wait(lambda v:v.get('game_active') and v.get('game_ready'),timeout=90)

def shot(name):
    OUT.mkdir(mode=0o700,exist_ok=True)
    return device.screenshot(OUT/(name+'.png'),mode='all')

def sample(seconds=10):
    before=state();started=time.monotonic();time.sleep(seconds);after=state()
    elapsed=time.monotonic()-started
    return dict(seconds=elapsed,emulated_fps=(after['game_frames']-before['game_frames'])/elapsed,
        rendered_fps=(after['game_video_frames']-before['game_video_frames'])/elapsed,
        presented_fps=(after['game_presented_frames']-before['game_presented_frames'])/elapsed,
        pcm_frames=after['game_pcm_frames']-before['game_pcm_frames'],
        audio_error=after['game_audio_error'],audio_peak=after['game_audio_peak'],
        audio_underruns=after.get('game_audio_underruns',0)-before.get('game_audio_underruns',0),pcm_state=after.get('game_pcm_state'))

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser();parser.add_argument('core',choices=('cps1','cps2','cps3','neogeo','sega'));args=parser.parse_args()
    OUT.mkdir(mode=0o700,exist_ok=True)
    s=launch(args.core);time.sleep(8)
    result=dict(started_at=datetime.now(timezone.utc).isoformat(),core=args.core,
        game=s['game_name'],osd=[s.get('game_osd_width'),s.get('game_osd_height')],accelerated=s.get('game_surface_accelerated'),core_sha256=hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest(),
        runtime='cpp',python_initialized=s['python_initialized'],frontend_sha256=hashlib.sha256(device.get('/usr/bin/magicbox-game')).hexdigest(),performance=sample(),
        screenshot=shot(args.core+'-boot'),audible_output_verified=False,physical_gamepad_verified=False)
    (OUT/(args.core+'-boot.json')).write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,ensure_ascii=False),flush=True)
