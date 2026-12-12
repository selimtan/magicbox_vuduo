"""Compress a verified public-code rollback on the receiver, retaining all payloads."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import tarfile
import uuid
import device
ROOT=Path(__file__).resolve().parents[2]

def main(manifest):
    manifest=manifest.resolve()
    if not manifest.is_relative_to(ROOT/'private'):raise ValueError('A local private transaction is required')
    record=json.loads(manifest.read_text())
    if record.get('phase')!='installed-home-ready' or record.get('host')!=device.HOST:raise RuntimeError('A completed receiver transaction is required')
    if record.get('remote_public_code_backup_archive'):raise RuntimeError('This rollback is already archived')
    rows=[];payload=io.BytesIO()
    with tarfile.open(fileobj=payload,mode='w:gz',compresslevel=1) as archive:
        for index,row in enumerate(record['rows']):
            if row['old_sha256'] is None or row['target'].startswith('/etc/'):continue
            data=(manifest.parent/row['backup']).read_bytes()
            if hashlib.sha256(data).hexdigest()!=row['old_sha256']:raise RuntimeError('Local rollback payload differs')
            name=str(index)+'-'+Path(row['target']).name
            info=tarfile.TarInfo(name);info.size=len(data);info.mode=row['old_mode'];archive.addfile(info,io.BytesIO(data))
            rows.append(dict(name=name,target=row['target'],sha256=row['old_sha256'],mode=row['old_mode'],bytes=len(data)))
    data=payload.getvalue();digest=hashlib.sha256(data).hexdigest()
    host=manifest.parent/'public-code-rollback.tar.gz';host.write_bytes(data)
    base=record['remote_public_code_backup'];stage=base+'/rollback-'+uuid.uuid4().hex+'.incoming'
    record['public_code_archive_preparing']=dict(host=str(host),sha256=digest,bytes=len(data));manifest.write_text(json.dumps(record,indent=2)+'\n')
    try:
        device.put(stage,data)
        source=device.identity_source()+"""import hashlib,json,os,tarfile
base=Path(%r);stage=Path(%r);rows=json.loads(%r)
assert base.parent==Path('/media/hdd') and base.name.startswith('magicbox-nostalji-') and not base.is_symlink()
assert not stage.is_symlink() and hashlib.sha256(stage.read_bytes()).hexdigest()==%r
assert {p.name for p in base.iterdir()}=={r['name'] for r in rows}|{stage.name}
with tarfile.open(stage,'r:gz') as archive:
 members=archive.getmembers();assert {m.name for m in members}=={r['name'] for r in rows} and len(members)==len(rows)
 for row in rows:
  member=archive.getmember(row['name']);assert member.isfile() and member.mode==row['mode'] and member.size==row['bytes']
  assert hashlib.sha256(archive.extractfile(member).read()).hexdigest()==row['sha256']
  old=base/row['name'];assert not old.is_symlink() and hashlib.sha256(old.read_bytes()).hexdigest()==row['sha256']
archive=base/'rollback.tar.gz';assert not archive.exists();os.replace(str(stage),str(archive));os.sync()
(base/'restore-manifest.json').write_text(json.dumps({'archive':'rollback.tar.gz','sha256':%r,'rows':rows},indent=2)+chr(10));os.sync()
for row in rows:(base/row['name']).unlink()
os.sync()
print('ROLLBACK_COMPRESSED='+json.dumps({'archive':str(archive),'sha256':%r,'archive_bytes':archive.stat().st_size,'original_bytes':sum(r['bytes'] for r in rows),'hdd_free':os.statvfs('/media/hdd').f_bavail*os.statvfs('/media/hdd').f_frsize}))
"""%(base,stage,json.dumps(rows),digest,digest,digest)
        output=device.script(source,timeout=45)
        matches=[r.split('=',1)[1] for r in output.splitlines() if r.startswith('ROLLBACK_COMPRESSED=')]
        if len(matches)!=1:raise RuntimeError(output[-1500:])
        result=json.loads(matches[0]);record['remote_public_code_backup_archive']=result;record.pop('public_code_archive_preparing',None)
        manifest.write_text(json.dumps(record,indent=2)+'\n');print(json.dumps(result),flush=True)
    finally:
        try:
            with device.ftp() as ftp:ftp.delete(stage)
        except Exception:pass

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);main(p.parse_args().manifest)
