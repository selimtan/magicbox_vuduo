"""Compare a native MIPS game core in isolation; never claim this is a TV FPS test."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import uuid
import device

ROOT=Path(__file__).resolve().parents[2]

def main(core,label,rom,frames,frontend,with_audio=False):
    if not re.fullmatch('[a-zA-Z0-9_-]{1,60}',label) or not 1<=frames<=600:
        raise ValueError('Invalid benchmark label or frame limit')
    data=core.read_bytes()
    if data[:7]!=b'\x7fELF\x01\x01\x01' or struct.unpack_from('<I',data,36)[0]&0xf0000000!=0x50000000:
        raise RuntimeError('A MIPS32r1 little-endian core is required')
    state=device.native_request()
    if any(state.get(k) for k in ['game_active','recordings','recording_due_soon','timeshift_enabled','critical_operation']):
        raise RuntimeError('Leave the active game or recording running; no benchmark started')
    remote='/tmp/magicbox-core-bench-'+uuid.uuid4().hex+'.so'
    device.put(remote,data)
    source=device.identity_source()+r'''import tempfile,subprocess,json,struct,hashlib,shutil,time
core=Path(%r);assert hashlib.sha256(core.read_bytes()).hexdigest()==%r
base=Path(tempfile.mkdtemp(prefix='magicbox-core-bench-',dir='/tmp'))
try:
 start=time.monotonic()
 with (base/'worker.log').open('wb') as log:
  arguments=[%r,'--core',str(core),'--rom',%r,'--shared',str(base/'shared'),'--save',str(base),'--frames',str(%r)]
  if not %r:arguments+=['--no-audio','1']
  run=subprocess.run(arguments,stdout=log,stderr=subprocess.STDOUT,timeout=22)
 wall=time.monotonic()-start
 data=(base/'shared').read_bytes();values=struct.unpack_from('<17I',data,0)
 assert values[0]==0x4d424731 and values[1] in [2,3,4]
 size=2 if values[1]==2 else 4;index=values[7];off=324+index*(16+512*512*size+(1032 if values[1]==4 else 0))
 _,width,height,sequence=struct.unpack_from('<4I',data,off)
 pixels=data[off+16:off+16+width*height*size];fmt=0;colors=0
 if values[1]==4:
  fmt,colors=struct.unpack_from('<II',data,off+16+512*512*4)
  if fmt==1:
   assert 0<colors<=256
   palette=[data[off+16+512*512*4+8+i*4:off+16+512*512*4+12+i*4] for i in range(colors)]
   pixels=b''.join(palette[index] for index in data[off+16:off+16+width*height])
 row={'returncode':run.returncode,'frames':values[6],'duration_ms':values[16],'emulated_fps':values[6]*1000/max(1,values[16]),'wall_seconds':wall,'generated_audio_frames':values[11],'protocol_version':values[1],'last_frame_format':fmt,'last_frame_colors':colors,'last_frame_sha256':hashlib.sha256(pixels).hexdigest(),'error':data[68:324].split(b'\0')[0].decode('utf-8','replace'),'log_begin':(base/'worker.log').read_text()[:500],'log_tail':(base/'worker.log').read_text()[-2200:]}
 print('GAME_CORE_BENCH='+json.dumps(row))
finally:shutil.rmtree(base)
'''%(remote,hashlib.sha256(data).hexdigest(),frontend,rom,frames,with_audio)
    try:
        output=device.script(source)
        rows=[r.split('=',1)[1] for r in output.splitlines() if r.startswith('GAME_CORE_BENCH=')]
        if len(rows)!=1:raise RuntimeError(output[-1500:])
        report=json.loads(rows[0]);report.update(label=label,core_sha256=hashlib.sha256(data).hexdigest(),
            frontend_sha256=hashlib.sha256(device.get(frontend)).hexdigest(),
            scope='Isolated emulation; ALSA enabled='+str(with_audio)+'; no TV presentation test')
        path=ROOT/'private/games-work'/('benchmark-'+label+'.json');path.write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps({k:v for k,v in report.items() if k not in ('log_tail','log_begin')}),flush=True)
    finally:
        with device.ftp() as client:client.delete(remote)

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('core',type=Path);parser.add_argument('--label',required=True)
    parser.add_argument('--frontend',default='/usr/bin/magicbox-game');parser.add_argument('--rom',default='/media/hdd/games/roms/cps1/sf2.zip');parser.add_argument('--frames',type=int,default=600)
    parser.add_argument('--audio',action='store_true')
    args=parser.parse_args();main(args.core,args.label,args.rom,args.frames,args.frontend,args.audio)
