"""Read the native home widget's on-demand diagnostics from the receiver.

This measures C++ input dispatch to paint command submission. It does not
measure LAN input transport, HDMI presentation or other modal screens.
No account data, channel names, provider URL or passwords are exported.
"""
import argparse
from datetime import datetime, timezone
from ftplib import error_perm
import json
import math
from pathlib import Path
import statistics
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/receiver'))
import device


def snapshot(timeout=5):
    request_id = uuid.uuid4().hex
    device.put('/tmp/magicbox-native-metrics.request', request_id.encode('ascii'))
    deadline = time.monotonic()+timeout
    while time.monotonic() < deadline:
        try:
            value = json.loads(device.get('/tmp/magicbox-native-metrics.json'))
            if value.get('request_id') == request_id:
                samples = value['input_to_paint_ms']
                if (not isinstance(samples, list) or len(samples) > 256 or
                        not all(isinstance(item, (int, float)) and math.isfinite(item) and item >= 0 for item in samples)):
                    raise ValueError('Invalid native timing samples')
                return value
        except error_perm as error:
            if not str(error).startswith('550'):
                raise
        time.sleep(0.05)
    raise TimeoutError('No matching native home report; the new image must be running')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    value = snapshot()
    samples = sorted(value['input_to_paint_ms'])
    value['observed_at'] = datetime.now(timezone.utc).isoformat()
    value['summary'] = {'samples': len(samples), 'median_ms': statistics.median(samples) if samples else None,
                        'p95_ms': samples[max(0, math.ceil(len(samples)*0.95)-1)] if samples else None,
                        'max_ms': max(samples) if samples else None}
    output = args.output or ROOT/'private'/('home-metrics-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'.json')
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(value, indent=2)+'\n', encoding='utf-8')
    print(json.dumps({'scope': value['scope'], **value['summary'], 'saved': str(output)}, ensure_ascii=False))
