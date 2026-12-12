"""Reversible receiver-only scheduling experiment for an already running game."""
import json
from pathlib import Path
import uuid
import device

def apply(mode, output):
    if mode not in ('split','reverse'):
        raise ValueError('Unknown affinity experiment')
    remote='/tmp/magicbox-owned-game-affinity-'+uuid.uuid4().hex+'.json'
    source=device.identity_source()+'''import os,json
lease=Path(%r);assert not lease.exists()
gui=int(json.loads(Path('/tmp/magicbox-native-control/runtime.json').read_text())['pid'])
def start(tid):return int(Path('/proc/'+str(tid)+'/stat').read_text().rsplit(')',1)[1].split()[19])
workers=[]
for p in Path('/proc').glob('[0-9]*/cmdline'):
 try:
  args=p.read_bytes().split(bytes([0]));status=(p.parent/'status').read_text().splitlines()
  if 'PPid:'+chr(9)+str(gui) in status and b'--shared' in args:workers.append(int(p.parent.name))
 except OSError:pass
assert len(workers)==1
worker=workers[0];main_cpu=%r;other_cpu=1-main_cpu
plan=[]
for pid in (gui,worker):
 for p in Path('/proc/'+str(pid)+'/task').iterdir():
  tid=int(p.name)
  try:
   before=sorted(os.sched_getaffinity(tid));stamp=start(tid)
  except ProcessLookupError:continue
  assert set(before)=={0,1},'Preserve existing non-default affinity'
  after=[main_cpu] if pid==worker and tid==worker else [other_cpu]
  plan.append(dict(pid=pid,tid=tid,start=stamp,before=before,after=after))
record=dict(phase='prepared',mode=%r,gui=gui,worker=worker,gui_start=start(gui),plan=plan)
lease.write_text(json.dumps(record));lease.chmod(0o600)
try:
 for row in plan:
  if start(row['tid'])!=row['start']:raise RuntimeError('Thread identity changed')
  os.sched_setaffinity(row['tid'],row['after'])
  assert sorted(os.sched_getaffinity(row['tid']))==row['after']
 record['phase']='applied';lease.write_text(json.dumps(record))
except BaseException:
 for row in plan:
  try:
   if start(row['tid'])==row['start']:os.sched_setaffinity(row['tid'],row['before'])
  except (FileNotFoundError,ProcessLookupError):pass
 record['phase']='rolled-back';lease.write_text(json.dumps(record));raise
print('GAME_AFFINITY_APPLIED')
'''%(remote,1 if mode=='split' else 0,mode)
    try:
        result=device.script(source)
        if 'GAME_AFFINITY_APPLIED' not in result:
            raise RuntimeError(result[-1000:])
        Path(output).write_bytes(device.get(remote))
    except BaseException:
        restore(remote,output)
        raise
    return remote

def restore(remote, output):
    source=device.identity_source()+'''import os,json
p=Path(%r)
if not p.exists():print('GAME_AFFINITY_ABSENT')
else:
 record=json.loads(p.read_text())
 def start(tid):return int(Path('/proc/'+str(tid)+'/stat').read_text().rsplit(')',1)[1].split()[19])
 for row in record['plan']:
  try:
   if start(row['tid'])==row['start']:
    os.sched_setaffinity(row['tid'],row['before'])
    assert sorted(os.sched_getaffinity(row['tid']))==row['before']
  except (FileNotFoundError,ProcessLookupError):pass
 # Any GUI threads born during this short lease inherited the temporary main
 # thread mask. Restore that original mask too, after checking process identity.
 try:
  gui=record['gui']
  if start(gui)==record['gui_start']:
   known={r['tid'] for r in record['plan'] if r['pid']==gui}
   default=next(r['before'] for r in record['plan'] if r['tid']==gui)
   for task in Path('/proc/'+str(gui)+'/task').iterdir():
    if int(task.name) not in known:os.sched_setaffinity(int(task.name),default)
 except (FileNotFoundError,ProcessLookupError):pass
 record['phase']='original-restored';p.write_text(json.dumps(record))
 print('GAME_AFFINITY_RESTORED')
'''%remote
    result=device.script(source)
    if 'GAME_AFFINITY_ABSENT' in result:
        return
    if 'GAME_AFFINITY_RESTORED' not in result:
        raise RuntimeError(result[-1000:])
    Path(output).write_bytes(device.get(remote))
    with device.ftp() as ftp:
        ftp.delete(remote)
