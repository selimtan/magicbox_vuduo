"""Check administrative preconditions on the real optimized Duo interpreter.

No image is supplied, no flash tool is invoked and the GUI stays running. An
impossible free-space request must fail before creating a staging directory.
"""
from datetime import datetime, timezone
import importlib.util
import json
from pathlib import Path
import uuid

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('optimized_receiver_stage',ROOT/'scripts/device-stage-image.py')
stage=importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)

proof=stage.receiver_script('''
import json,sys
fired=False
try:
 require(False,'Intentional optimized-interpreter validation test')
except ValueError:
 fired=True
print('MAGICBOX_STAGE_RESULT='+json.dumps({'optimize':sys.flags.optimize,'explicit_guard_rejected':fired}))
''')
if proof.get('explicit_guard_rejected') is not True:
    raise RuntimeError('Optimized receiver skipped an administrative validation')
directory='/media/hdd/magicbox-install-'+uuid.uuid4().hex[:16]+'-'+uuid.uuid4().hex[:12]
rejected=False
try:
    stage.storage_prepare(directory,2**63)
except RuntimeError as error:
    if 'Insufficient space on the existing staging mount' not in str(error):
        raise
    rejected=True
state=stage.receiver_script('''
import json,pathlib
p=pathlib.Path(DIRECTORY)
print('MAGICBOX_STAGE_RESULT='+json.dumps({'directory_created':p.exists() or p.is_symlink()}))
'''.replace('DIRECTORY',repr(directory)))
if not rejected or state['directory_created']:
    raise RuntimeError('The space gate did not reject before creating a receiver directory')
result={'passed':True,'checked_at':datetime.now(timezone.utc).isoformat(),
        'scope':'actual Duo optimized interpreter: explicit guard and insufficient-space rejection before mkdir only',
        **proof,'space_gate_rejected':rejected,'staging_directory_created':False,
        'image_transferred':False,'flash_invoked':False,'gui_stopped':False}
path=ROOT/'private'/'optimized-receiver-controls-20261104.json'
path.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
print(json.dumps(result))
