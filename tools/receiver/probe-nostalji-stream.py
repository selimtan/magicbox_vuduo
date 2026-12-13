"""Read stream metadata on the host, without printing private account values."""
from datetime import datetime, timezone
import json
import re
from pathlib import Path
import subprocess
import device

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = r'''
import json,re,subprocess,sys,urllib.parse,urllib.request
phase='account';a={};base=''
try:
 a=json.load(sys.stdin);base=a['url'].rstrip('/')
 for tail in ('/player_api.php','/get.php','/xmltv.php'):
  if base.endswith(tail):base=base[:-len(tail)].rstrip('/')
 phase='channel-resolution'
 query=urllib.parse.urlencode({'username':a['username'],'password':a['password'],'action':'get_live_streams'})
 with urllib.request.urlopen(base+'/player_api.php?'+query,timeout=12) as response:rows=json.load(response)
 rows=[row for row in rows if ''.join(c.lower() for c in row.get('name','') if c.isascii() and c.isalnum())=='nostaljitv']
 if len(rows)!=1:raise RuntimeError('ChannelCount')
 output='m3u8' if a.get('output')=='m3u8' else 'ts'
 model_url=base+'/live/'+urllib.parse.quote(a['username'],safe='')+'/'+urllib.parse.quote(a['password'],safe='')+'/'+str(rows[0]['stream_id'])+'?output_format='+output
 phase='provider-playlist'
 with urllib.request.urlopen(base+'/get.php?'+urllib.parse.urlencode({'username':a['username'],'password':a['password'],'type':'m3u_plus','output':output}),timeout=15) as response:
  data=response.read(2*1024*1024+1)
 assert len(data)<=2*1024*1024
 matches=[];selected=False
 for line in data.decode('utf-8-sig','replace').splitlines():
  if line.startswith('#EXTINF:'):selected=''.join(c.lower() for c in line.rsplit(',',1)[-1] if c.isascii() and c.isalnum())=='nostaljitv'
  elif line.strip() and not line.startswith('#'):
   if selected:matches.append(line.strip())
   selected=False
 assert len(matches)==1
 url=matches[0]
 phase='ffprobe'
 command=['ffprobe','-v','error','-user_agent',a['probe_user_agent'],'-rw_timeout','30000000','-analyzeduration','5000000','-probesize','1000000','-show_entries','stream=codec_type,codec_name,profile,width,height,level,pix_fmt,sample_rate,channels','-of','json',url]
 result=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,timeout=55)
 report=dict(passed=result.returncode==0,phase=phase,returncode=result.returncode,unique_channel_name=True,output=output,provider_playlist_used=True,model_url_matches_playlist=url==model_url,playlist_has_live_prefix=urllib.parse.urlsplit(url).path.startswith('/live/'))
 if result.returncode==0:report['streams']=json.loads(result.stdout).get('streams',[])
 else:
  error=re.sub(r'[A-Za-z][A-Za-z0-9+.-]*://\S+','[stream]',result.stderr)
  private=[base,urllib.parse.urlsplit(base).hostname,a.get('username'),a.get('password'),str(rows[0]['stream_id'])]
  for value in sorted((str(x) for x in private if x),key=len,reverse=True):
   error=error.replace(value,'[redacted]').replace(urllib.parse.quote(value,safe=''),'[redacted]')
  report['sanitized_error']=error[:1200]
 print(json.dumps(report))
except Exception as error:print(json.dumps(dict(passed=False,phase=phase,error_type=type(error).__name__)))
'''

if __name__ == '__main__':
    stage = json.loads((ROOT / 'handoff/HANDOFF_STATE.json').read_text())['nostalji_device_stage']['stage']
    account = json.loads(device.get(stage))
    source = (ROOT / 'servicemp3/servicemp3/servicemp3.cpp').read_text()
    account['probe_user_agent'] = re.search(r'm_useragent = "([^"\n]+)"', source).group(1)
    result = subprocess.run(['docker', 'exec', '-i', 'magicbox-vuduo-native-check', 'python3', '-c', PROGRAM],
                            input=json.dumps(account), capture_output=True, text=True, timeout=75)
    if result.returncode:
        raise RuntimeError('The isolated host stream probe could not run')
    record = json.loads(result.stdout)
    record.update(probed_at=datetime.now(timezone.utc).isoformat(),
                  scope='Host ffprobe metadata only; not receiver playback', receiver_playback_verified=False)
    (ROOT / 'private/macos-nostalji/stream-codecs.json').write_text(json.dumps(record, indent=2) + '\n')
    print(json.dumps(record))
