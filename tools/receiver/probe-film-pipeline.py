"""Isolate the selected movie's native GStreamer branches outside Magic Box."""
from pathlib import Path
import importlib.util
import json
import uuid

from PIL import Image, ImageChops
import device

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'private/media-film-20261116'
spec = importlib.util.spec_from_file_location('reg', Path(__file__).with_name('verify-native-regressions.py'))
reg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reg)


def main():
    if reg.state()['media_active']:
        device.native_request('key', code=128, timeout=15)
        reg.wait(lambda s:not s['media_active'] and not s['fullscreen'])
    report = {}
    for name, flags, text in (('text-native',71,'subsink'),
                             ('text-off',67,'subsink'),
                             ('text-nosync',71,'"subsink sync=false"')):
        reg.state()
        source = r'''
from pathlib import Path
import subprocess,os,signal,time
log=Path('/tmp/magicbox-film-variant.log')
command=['gst-launch-1.0','playbin','uri=file:///media/net/disk1/Film/Airplane%%201980%%20Bluray%%201080p%%20DUAL.mp4','flags=%s','video-sink=dvbvideosink','audio-sink=dvbaudiosink','text-sink=%s']
with log.open('w') as out:
 child=subprocess.Popen(command,stdout=out,stderr=subprocess.STDOUT,env=dict(os.environ,GST_DEBUG='2',GST_DEBUG_NO_COLOR='1'))
 try:
  time.sleep(7)
  subprocess.run(['/usr/bin/grab','-v','-n','-p','/tmp/magicbox-film-variant-a.png'],stdout=out,stderr=subprocess.STDOUT,timeout=6)
  time.sleep(2)
  subprocess.run(['/usr/bin/grab','-v','-n','-p','/tmp/magicbox-film-variant-b.png'],stdout=out,stderr=subprocess.STDOUT,timeout=6)
 finally:
  if child.poll() is None:
   child.send_signal(signal.SIGINT)
   try:child.wait(timeout=4)
   except subprocess.TimeoutExpired:child.kill();child.wait()
print('VARIANT_DONE='+str(child.returncode))
''' % (flags, text)
        remote='/tmp/magicbox-film-variant-'+uuid.uuid4().hex+'.py'
        device.put(remote,device.checked_source(source).encode())
        try:
            result=device.shell('python3 '+remote,timeout=35)
            if 'VARIANT_DONE=' not in result:
                raise RuntimeError('The owned movie pipeline did not finish')
            for tail in ('a.png','b.png'):
                (OUT/(name+'-'+tail)).write_bytes(device.get('/tmp/magicbox-film-variant-'+tail))
            (OUT/(name+'.log')).write_bytes(device.get('/tmp/magicbox-film-variant.log'))
        finally:
            with device.ftp() as ftp:
                for path in (remote,'/tmp/magicbox-film-variant-a.png',
                             '/tmp/magicbox-film-variant-b.png','/tmp/magicbox-film-variant.log'):
                    try:ftp.delete(path)
                    except Exception:pass
        a=Image.open(OUT/(name+'-a.png')).convert('RGB').crop((90,80,760,400))
        b=Image.open(OUT/(name+'-b.png')).convert('RGB').crop((90,80,760,400))
        report[name]=dict(moving=ImageChops.difference(a,b).getbbox() is not None,
                          extrema=a.getextrema())
        (OUT/'text-pipeline-probes.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps({name:report[name]}),flush=True)


if __name__ == '__main__':
    main()
