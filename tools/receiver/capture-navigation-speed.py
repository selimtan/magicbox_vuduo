"""Measure real receiver OSD navigation and capture unmodified screenshots.

The observer is an external admin helper, not application runtime code.
It injects the receiver's Linux remote events and only reads OSD memory.
"""
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import statistics
import time

import device

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('regressions',
    Path(__file__).with_name('verify-native-regressions.py'))
reg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reg)
OBSERVER = (ROOT / 'scripts/receiver-framebuffer-transition.py').read_text().split(
    "if __name__=='__main__':")[0]
REMOTE = r'''
import uuid
def native_state():
    nonce=uuid.uuid4().hex
    directory=Path('/tmp/magicbox-native-control')
    fd=os.open(str(directory/'request.json'),os.O_WRONLY|os.O_CREAT|os.O_TRUNC,0o600)
    with os.fdopen(fd,'w') as out:json.dump({'request_id':nonce,'action':'snapshot'},out)
    end=time.monotonic()+3
    while time.monotonic()<end:
        try:
            value=json.loads((directory/'result.json').read_text())
            if value.get('request_id')==nonce:
                require(value.get('runtime')=='cpp' and value.get('python_initialized') is False,'Native runtime changed')
                require(not any(value.get(k) for k in ('recordings','recording_due_soon','critical_operation','timeshift_enabled')),'Receiver is busy')
                return value
        except (FileNotFoundError,json.JSONDecodeError):pass
        time.sleep(.003)
    raise TimeoutError('Native snapshot timeout')

def run(cases,roi):
    rows=[]
    for case in cases:
        before=native_state()
        require(not before['loading'],'List is still loading')
        row=measure(case['key'],tuple(roi))
        started=row.pop('input_started_monotonic')
        end=started+5
        while True:
            after=native_state()
            matching=all(after.get(k)==v for k,v in case['expected'].items())
            if matching and not after['loading']:break
            require(time.monotonic()<end,'Unexpected navigation result')
            time.sleep(.005)
        row['matching_state_ready_upper_bound_ms']=(time.monotonic()-started)*1000
        row['expected_state']=case['expected']
        row['rows_after']=after['rows']
        old=before['input_to_paint_ms'];new=after['input_to_paint_ms']
        row['home_dispatch_to_paint_ms']=None
        if new!=old:
            for shift in range(len(old)+1):
                overlap=len(old)-shift
                if old[shift:]==new[:overlap]:
                    appended=new[overlap:]
                    if len(appended)==1:row['home_dispatch_to_paint_ms']=appended[0]
                    break
        rows.append(row)
        time.sleep(.06)
    return rows
'''


def summary(rows, field):
    values = sorted(row[field] for row in rows if row.get(field) is not None)
    return dict(n=len(values), median_ms=statistics.median(values) if values else None,
                p95_ms=values[max(0, math.ceil(len(values)*.95)-1)] if values else None,
                max_ms=max(values) if values else None)


def main():
    initial = reg.state()
    if initial['panel_open'] or initial['media_active']:
        raise RuntimeError('Leave the current receiver dialog or media playback to the user')
    identity = device.script(device.identity_source() + "print('SPEED_IDENTITY_OK')")
    if 'SPEED_IDENTITY_OK' not in identity:
        raise RuntimeError('Receiver identity differs')
    out = ROOT / 'private' / ('navigation-speed-' + datetime.now().strftime('%Y%m%d-%H%M%S'))
    out.mkdir()
    groups = []
    report = dict(passed=False, measured_at=datetime.now(timezone.utc).isoformat(),
        core_sha256=hashlib.sha256(device.get('/usr/bin/enigma2')).hexdigest(),
        receiver=device.HOST, runtime='cpp', python_initialized=False,
        scope='Receiver-local evdev press to first changed read-only framebuffer ROI; '
              'warm lists; excludes LAN, physical remote IR and HDMI/display presentation',
        stable_scope='Sparse static OSD ROI unchanged for at least 25ms; excludes live video; '
                     'not a full screen or network completion guarantee',
        state_ready_scope='Conservative upper bound to matching native tab/selection/panel '
                          'with loading=false, checked after the framebuffer observation',
        observer='external admin helper; no application changes', groups=groups,
        screenshots={}, full_image_built=False)

    def save():
        (out / 'report.json').write_text(json.dumps(report, indent=2) + '\n')

    def shot(name):
        device.screenshot(out / (name + '.png'))
        report['screenshots'][name] = str(out / (name + '.png'))
        save()

    def pair(key_a, expected_a, key_b, expected_b, count=6):
        return [dict(key=key, expected=expected) for _ in range(count)
                for key, expected in ((key_a, expected_a), (key_b, expected_b))]

    def group(name, cases, roi=(39, 194, 531, 416)):
        program = OBSERVER + REMOTE + '\nprint("NAVIGATION_SPEED="+json.dumps(run(' + repr(cases) + ',' + repr(roi) + ')))\n'
        result = device.script(program)
        lines = [line.split('=', 1)[1] for line in result.splitlines()
                 if line.startswith('NAVIGATION_SPEED=')]
        if len(lines) != 1:
            raise RuntimeError('Receiver navigation observer did not complete: ' + result[-1800:])
        rows = json.loads(lines[0])
        record = dict(name=name, trials=rows, summary={field: summary(rows, field)
            for field in ('first_visible_change_ms', 'sampled_stable_roi_ms',
                          'matching_state_ready_upper_bound_ms', 'home_dispatch_to_paint_ms')})
        groups.append(record)
        save()
        print(json.dumps(dict(group=name, summary=record['summary'])), flush=True)
        if any(row['first_visible_change_ms'] is None or row['sampled_stable_roi_ms'] is None for row in rows):
            raise RuntimeError('A requested OSD transition was not observed')

    save()
    try:
        reg.tab(0);reg.select(0)
        group('tv_row', pair(108, dict(tab=0, selection=1), 103, dict(tab=0, selection=0)))
        shot('tv-page-1')
        group('tv_page', pair(106, dict(tab=0, selection=8), 105, dict(tab=0, selection=0)))
        reg.key(106);shot('tv-page-2');reg.key(105)
        reg.live_row();reg.select(0);reg.tab(0)
        group('tv_iptv_tabs', pair(407, dict(tab=1, selection=0), 412, dict(tab=0, selection=0)), (30, 125, 544, 520))
        reg.tab(1);reg.select(0)
        group('iptv_row', pair(108, dict(tab=1, selection=1), 103, dict(tab=1, selection=0)))
        shot('iptv-page-1')
        group('iptv_page', pair(106, dict(tab=1, selection=8), 105, dict(tab=1, selection=0)))
        reg.key(106);shot('iptv-page-2');reg.key(105)
        # Read the current live-category parent and re-enter exactly that row.
        reg.key(174);parent=reg.wait(lambda s:not s['loading'])
        if parent['tab']==1 and parent['selected_kind']=='category' and parent['selected_group']=='live':
            parent_index=parent['selection']
            shot('iptv-categories')
            reg.key(352);reg.wait(lambda s:not s['loading'])
            group('iptv_category_back_enter', pair(174,dict(tab=1,selection=parent_index,selected_kind='category'),352,dict(tab=1,selection=0,selected_kind='stream')))
        else:
            reg.live_row()
        reg.tab(4);reg.select(4);reg.tab(0)
        group('settings_menu_return', pair(139, dict(tab=4,selection=4),174,dict(tab=0,selection=0)), (30,125,544,520))
        reg.tab(4)
        group('settings_info_open_close', pair(352,dict(tab=4,panel_open=True),174,dict(tab=4,panel_open=False)))
        shot('settings-menu')
        reg.key(352);reg.wait(lambda s:s['panel_open']);shot('settings-info');reg.key(174)
        reg.tab(2);media=reg.state();shot('media-list')
        reg.tab(3);favorites=reg.state();reg.tab(2)
        group('media_favorites_tabs',pair(407,dict(tab=3,selection=favorites['selection']),412,dict(tab=2,selection=media['selection'])),(30,125,544,520))
        report['passed']=True
    except Exception as error:
        report['error_type']=type(error).__name__
        report['error']=str(error)
        raise
    finally:
        try:
            current=reg.state()
            if current['panel_open']:
                reg.key(174);reg.wait(lambda s:not s['panel_open'])
            reg.live_row();reg.key(352)
            restored=reg.wait(lambda s:s['fullscreen'] and s['playback_ready'],timeout=35)
            report['normal_iptv_restored']=True
            report['original_volume_preserved']=(restored['volume'],restored['muted'])==(initial['volume'],initial['muted'])
        except Exception as error:
            report['cleanup_error_type']=type(error).__name__
            report['passed']=False
        save()
    print('NAVIGATION_REPORT='+str(out/'report.json'),flush=True)


if __name__ == '__main__':
    main()
