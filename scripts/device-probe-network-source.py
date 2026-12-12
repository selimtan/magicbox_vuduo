"""Read a bounded non-OS NFS fixture on the Duo; never flash or install.

Only the task's temporary export on the user's server is allowed. The receiver
mount is read-only and removed afterwards. Soft, bounded retry options are for
this disposable probe only; an actual flash source requires separate hard-mount
staging, a genuine image, full backup, capacity checks and no-write MTD proof.
"""
import argparse
from datetime import datetime
import json
from pathlib import Path
import re
import sys
import uuid

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/'magicbox-launcher'))
import device


def probe(share, expected, size):
    if not re.fullmatch(r'/srv/magicbox-image-source-probe-[0-9a-f]{12}/source',share):
        raise ValueError('Only a temporary task export may be probed')
    if not re.fullmatch('[0-9a-f]{64}',expected) or not 1 <= size <= 1024*1024:
        raise ValueError('A bounded fixture and its server digest are required')
    config={'share':share,'expected':expected,'size':size,'nonce':uuid.uuid4().hex}
    source='''
import errno,hashlib,json,pathlib,subprocess
cfg=CONFIG
def require(value,message='Network source probe validation failed'):
 if not value: raise ValueError(message)
require(pathlib.Path('/proc/stb/info/vumodel').read_text().strip()=='duo')
require(pathlib.Path('/proc/stb/info/chipset').read_text().strip()=='7335')
target=pathlib.Path('/tmp').resolve()/('magicbox-network-probe-'+cfg['nonce'])
require(not target.exists() and not target.is_symlink())
target.mkdir(mode=0o700)
result={'nonce':cfg['nonce'],'scope':'non-OS readonly fixture; no flash or settings change','passed':False}
def mounted():
 return [line.split() for line in pathlib.Path('/proc/mounts').read_text().splitlines() if line.split()[1]==str(target)]
try:
 options='ro,vers=3,proto=tcp,mountproto=tcp,port=32049,mountport=32048,nolock,soft,timeo=20,retrans=1,rsize=16384,wsize=16384'
 command=subprocess.run(['/bin/mount','-t','nfs','-o',options,'45.87.174.241:'+cfg['share'],str(target)],capture_output=True,text=True,timeout=15)
 result['mount_exit']=command.returncode
 result['mount_error']=command.stderr[-1000:]
 require(command.returncode==0,'NFS fixture mount failed')
 rows=mounted()
 require(len(rows)==1 and rows[0][2]=='nfs' and 'ro' in rows[0][3].split(','))
 with (target/'probe.bin').open('rb') as data:
  payload=data.read(cfg['size']+1)
 require(len(payload)==cfg['size'] and hashlib.sha256(payload).hexdigest()==cfg['expected'],'NFS fixture digest differs')
 try:
  with (target/'must-not-write').open('xb') as data: data.write(b'not allowed')
 except OSError as error:
  require(error.errno in (errno.EROFS,errno.EACCES))
  result['client_readonly_write_refused']=True
 else:
  raise AssertionError('Readonly client unexpectedly accepted a write')
 result.update(passed=True,bytes=len(payload),sha256=hashlib.sha256(payload).hexdigest(),mount_options=rows[0][3])
except Exception as error:
 result.update(error_type=type(error).__name__,error=str(error))
finally:
 try:
  if mounted():
   command=subprocess.run(['/bin/umount',str(target)],capture_output=True,text=True,timeout=10)
   result['unmount_exit']=command.returncode
 except Exception as error:
  result.update(passed=False,cleanup_error_type=type(error).__name__)
 result['mount_removed']=not bool(mounted())
 if result['mount_removed']:
  try: target.rmdir()
  except OSError as error: result.update(passed=False,cleanup_error_type=type(error).__name__)
 else:
  result['passed']=False
print('MAGICBOX_NETWORK_SOURCE_RESULT='+json.dumps(result,sort_keys=True))
'''.replace('CONFIG',repr(config))
    remote='/tmp/magicbox-network-probe-control-'+config['nonce']+'.py'
    device.put(remote,source.encode('utf-8'))
    try:
        output=device.shell('python3 '+remote,timeout=60)
        rows=[line.split('=',1)[1] for line in output.splitlines() if line.startswith('MAGICBOX_NETWORK_SOURCE_RESULT=')]
        if len(rows)!=1:
            raise RuntimeError('The receiver network-source probe did not finish: '+output[-1500:])
        result=json.loads(rows[0])
        if result.get('nonce')!=config['nonce']:
            raise RuntimeError('Unexpected network-source probe response')
    finally:
        with device.ftp() as client:
            client.delete(remote)
    path=ROOT/'private'/('network-source-probe-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+config['nonce'][:6]+'.json')
    path.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'saved':str(path),**result}),flush=True)
    if result.get('passed') is not True or result.get('mount_removed') is not True:
        raise RuntimeError('The network-source fixture probe did not pass')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--share',required=True)
    parser.add_argument('--sha256',required=True)
    parser.add_argument('--bytes',type=int,required=True)
    args=parser.parse_args()
    probe(args.share,args.sha256,args.bytes)
