"""Sample a native receiver's OSD transition after one explicit remote key.

The interval includes key HTTP transport, OSD capture and image transfer, so
it is an upper bound for the first observed change in the selected region.
Two matching samples mean only that region was sampled as stable. This does
not establish content readiness outside it, HDMI latency or every menu's speed.
Screenshots and reports stay in the task's private directory.
"""
import argparse
from datetime import datetime, timezone
import importlib.util
import io
import json
from pathlib import Path
import sys
import time
import urllib.request
import uuid
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
import device

NAVIGATION_KEYS = {103, 108, 105, 106, 407, 412, 139, 174, 352}


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT/'scripts'/filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def region(value):
    try:
        x, y, width, height = map(int, value.split(','))
    except (ValueError, AttributeError):
        raise argparse.ArgumentTypeError('Use x,y,width,height in 1280x720 coordinates')
    if min(x, y) < 0 or min(width, height) < 8 or x+width > 1280 or y+height > 720:
        raise argparse.ArgumentTypeError('The region must stay inside the 1280x720 OSD')
    return x, y, x+width, y+height


def capture(box, width):
    start = time.perf_counter()
    url = 'http://%s/grab?format=png&mode=osd&r=%d' % (device.HOST, width)
    with urllib.request.urlopen(url, timeout=10) as response:
        payload = response.read(8*1024*1024+1)
    if not payload.startswith(b'\x89PNG') or len(payload) > 8*1024*1024:
        raise ValueError('Unexpected OSD capture format or size')
    with Image.open(io.BytesIO(payload)) as source:
        w, h = source.size
        if not 320 <= w <= 1920 or not 180 <= h <= 1080 or abs(w/h-16/9) > .02:
            raise ValueError('Unexpected OSD capture dimensions')
        full = source.convert('RGB')
    crop = full.crop(tuple(round(v*(w/1280 if i % 2 == 0 else h/720))
                           for i, v in enumerate(box)))
    return payload, crop, (time.perf_counter()-start)*1000


def changed_pixels(first, second):
    if first.size != second.size:
        raise ValueError('Capture dimensions changed during the measurement')
    difference = ImageChops.difference(first, second).convert('L')
    return sum(difference.histogram()[17:])


def measure(key, box, width=640, timeout=5, limit_ms=500, minimum_pixels=20):
    if key not in NAVIGATION_KEYS:
        raise ValueError('Use an explicit navigation key')
    # Identity and a matching live native-widget nonce precede all remote keys.
    identity = module('visible_identity', 'device-restore-private.py').native_identity()
    module('visible_home', 'device-home-metrics.py').snapshot()
    baseline, initial, first_capture_ms = capture(box, width)
    if initial.width*initial.height < minimum_pixels:
        raise ValueError('The capture region is too small for the change threshold')
    time.sleep(.05)
    _, check, second_capture_ms = capture(box, width)
    if changed_pixels(initial, check) >= minimum_pixels:
        raise ValueError('The baseline region is moving; select a region without live video or a clock')
    folder = ROOT/'private'/('visible-transition-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:8])
    folder.mkdir(mode=0o700)
    (folder/'before.png').write_bytes(baseline)
    result = {
        'scope': __doc__.strip(), 'observed_at': datetime.now(timezone.utc).isoformat(),
        'receiver': identity, 'key': key, 'roi_xyxy_1280x720': list(box),
        'minimum_changed_pixels': minimum_pixels, 'capture_width': width,
        'baseline_capture_ms': [first_capture_ms, second_capture_ms],
        'limit_ms': limit_ms, 'first_visible_change_ms': None,
        'sampled_stable_roi_ms': None, 'all_menus_verified': False,
    }
    started = time.perf_counter()
    try:
        reply = ET.fromstring(device.key(key))
        state_tag = {'e2remotecontrol': 'e2result', 'e2simplexmlresult': 'e2state'}.get(reply.tag)
        if state_tag is None or reply.findtext(state_tag, '').strip().lower() != 'true':
            raise ValueError('The remote-control API did not accept the key')
        result['key_http_ms'] = (time.perf_counter()-started)*1000
        previous = None
        while time.perf_counter()-started < timeout:
            payload, current, capture_ms = capture(box, width)
            elapsed = (time.perf_counter()-started)*1000
            result['last_capture_ms'] = capture_ms
            if changed_pixels(initial, current) >= minimum_pixels:
                if result['first_visible_change_ms'] is None:
                    result['first_visible_change_ms'] = elapsed
                    (folder/'first-change.png').write_bytes(payload)
                if previous is not None and changed_pixels(previous, current) < minimum_pixels:
                    result['sampled_stable_roi_ms'] = elapsed
                    (folder/'sampled-stable.png').write_bytes(payload)
                    break
                previous = current
            else:
                previous = None
            time.sleep(.025)
        result['visible_change_within_limit'] = (
            result['first_visible_change_ms'] is not None and
            result['first_visible_change_ms'] <= limit_ms)
        result['sampled_stable_roi_within_limit'] = (
            result['sampled_stable_roi_ms'] is not None and
            result['sampled_stable_roi_ms'] <= limit_ms)
    except Exception as error:
        result['measurement_error'] = type(error).__name__
        raise
    finally:
        (folder/'report.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')
        print(json.dumps({'saved': str(folder), 'first_visible_change_ms': result['first_visible_change_ms'],
                          'sampled_stable_roi_ms': result['sampled_stable_roi_ms'],
                          'all_menus_verified': False}), flush=True)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--key', type=int, choices=sorted(NAVIGATION_KEYS), required=True)
    parser.add_argument('--roi', type=region, required=True)
    parser.add_argument('--width', type=int, choices=(640, 1280), default=640)
    args = parser.parse_args()
    measure(args.key, args.roi, args.width)
