"""Validate the transfer inventory without building, deploying or contacting services."""
from pathlib import Path
import hashlib,json,os,sys
root=Path(__file__).resolve().parents[2]
manifest=json.loads((root/'handoff/FILE_MANIFEST.json').read_text(encoding='utf-8'))
for row in manifest['files']:
    p=root/row['path']
    if row['kind']=='symlink':
        if not p.is_symlink() or os.readlink(p)!=row['target']:
            raise SystemExit('Symlink not preserved: '+row['path']+'; re-extract using a Unix-aware ZIP tool.')
        data=os.readlink(p).encode()
    else:
        if not p.is_file() or p.is_symlink(): raise SystemExit('Missing regular file: '+row['path'])
        data=p.read_bytes()
    if len(data)!=row['bytes'] or hashlib.sha256(data).hexdigest()!=row['sha256']:
        raise SystemExit('Transfer file differs: '+row['path'])
    if os.name!='nt' and row.get('executable') and not os.access(p,os.X_OK):
        raise SystemExit('Executable permission missing: '+row['path'])
print(json.dumps({'passed':True,'files':len(manifest['files']),'scope':'file hashes, Unix links and executable modes; no build/device test'}))
