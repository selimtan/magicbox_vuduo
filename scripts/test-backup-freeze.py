"""Test backup ordering/recovery with mocks; never contact or stop a receiver."""
import ast
from contextlib import ExitStack,redirect_stdout
from io import StringIO
import importlib.util
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
from unittest.mock import MagicMock,patch

scripts=Path(__file__).parent
spec=importlib.util.spec_from_file_location('freeze_backup',scripts/'device-backup.py')
backup=importlib.util.module_from_spec(spec);spec.loader.exec_module(backup)

# Exercise the pure frozen-state gate without importing the CLI/network code.
tree=ast.parse((scripts/'device-preflight.py').read_text())
function=next(node for node in tree.body if isinstance(node,ast.FunctionDef) and node.name=='require_frozen_receiver')
scope={};exec(compile(ast.Module(body=[function],type_ignores=[]),'frozen-gate','exec'),scope)
gate=scope['require_frozen_receiver']
ubifs={'mount':'/','source':'ubi0:rootfs','type':'ubifs','readonly':True}
legacy={'mount':'/','source':'rootfs','type':'rootfs','readonly':False}
gate({'enigma_pids':[],'storage':[ubifs],'enigma_config_on_root':True})
gate({'enigma_pids':[],'storage':[legacy,ubifs],'enigma_config_on_root':True})
for facts in ({'enigma_pids':[123],'storage':[ubifs]},
              {'enigma_pids':[],'storage':[dict(ubifs,readonly=False)]},
              {'enigma_pids':[],'storage':[]},
              {'enigma_pids':[],'storage':[ubifs],'enigma_config_on_root':False},
              {'enigma_pids':[],'storage':[legacy],'enigma_config_on_root':True},
              {'enigma_pids':[],'storage':[ubifs,ubifs],'enigma_config_on_root':True},
              {'enigma_pids':[],'storage':[dict(ubifs,source='/dev/sda2',type='ext4')],'enigma_config_on_root':True}):
    try: gate(facts)
    except RuntimeError: pass
    else: raise AssertionError('An unfrozen receiver was accepted')

with patch.object(backup.subprocess,'run',return_value=SimpleNamespace(stdout='{}')) as runner:
    try: backup.configuration_snapshot(frozen=True)
    except RuntimeError: pass
    else: raise AssertionError('A snapshot without frozen confirmation was accepted')
    assert '--require-frozen' in runner.call_args.args[0]


def exercise(root,fail_snapshot):
    (root/'scripts').mkdir(parents=True)
    (root/'scripts/receiver-backup-agent.py').write_text('# NON-OS CONTROL-FLOW FIXTURE ONLY\n')
    state={'root_readonly':False,'enigma_stopped':False}
    services={'smbd':True,'nmbd':True,'wsdd':False}
    events=[]
    facts=dict(state,root_bytes=3*126976,root_lebs=3,leb_bytes=126976,
               kernel_bad_blocks=[],scope='NON-OS CONTROL-FLOW FIXTURE ONLY')

    def command(value):
        events.append(value)
        if value=='init 4': state['enigma_stopped']=True
        elif value=='sync && mount -o remount,ro /': state['root_readonly']=True
        elif value=='mount -o remount,rw /': state['root_readonly']=False
        elif value=='init 3': state['enigma_stopped']=False

    def snapshot(frozen=False):
        events.append('snapshot-frozen' if frozen else 'snapshot-before')
        if frozen:
            assert state=={'root_readonly':True,'enigma_stopped':True}
            if fail_snapshot: raise RuntimeError('INJECTED SNAPSHOT FAILURE')
        return {'private_snapshot':str(root/('frozen-config' if frozen else 'before-config')),
                'frozen_consistent_snapshot':frozen}

    def sharing(expected):
        events.append('sharing-start' if expected['smbd'] else 'sharing-stop')
        if expected['smbd']:
            assert not state['root_readonly']
        else:
            assert state['enigma_stopped']
        services.update(expected)

    def response(request,timeout=None):
        url=request.full_url if hasattr(request,'full_url') else request
        result=MagicMock()
        if url.endswith('/info'): payload=json.dumps(state).encode()
        elif url.endswith('/web/about'): payload=b'<e2abouts/>'
        else: payload=b'{}'
        result.__enter__.return_value.read.return_value=payload
        return result

    def download(base,token,name,size,target):
        assert 'snapshot-frozen' in events and state=={'root_readonly':True,'enigma_stopped':True}
        events.append('export-'+name)
        target.write_bytes(b'NOT AN OS BACKUP; CONTROL-FLOW FIXTURE')
        return {'complete':True,'file':target.name}

    route=MagicMock();route.__enter__.return_value.getsockname.return_value=('127.0.0.1',0)
    device=SimpleNamespace(HOST='fixture.invalid',put=lambda *args:None,
                           get=lambda *args:json.dumps({'port':12345,'pid':42}).encode(),
                           ftp=lambda:MagicMock())
    with ExitStack() as stack:
        for name,value in {'ROOT':root,'device':device,'probe':lambda:facts,
                           'command':command,'configuration_snapshot':snapshot,
                           'no_recordings_due':lambda:None,'download':download,
                           'samba_services':lambda:dict(services),'set_samba_services':sharing,
                           'validate_backup_headers':lambda *args:{'fixture':True},
                           'module':lambda *args:SimpleNamespace(verify=lambda *args:{'fixture':True,
                               'members':{'vuplus/duo/root_cfe_auto.jffs2':{'reserved_root_eraseblocks':3}}})}.items():
            stack.enter_context(patch.object(backup,name,value))
        stack.enter_context(patch.object(backup.socket,'socket',return_value=route))
        stack.enter_context(patch.object(backup.urllib.request,'urlopen',side_effect=response))
        stack.enter_context(redirect_stdout(StringIO()))
        try: backup.backup(root/'NOT-AN-IMAGE.zip','a'*64)
        except RuntimeError as error:
            assert fail_snapshot and str(error)=='INJECTED SNAPSHOT FAILURE'
        else: assert not fail_snapshot
    assert state=={'root_readonly':False,'enigma_stopped':False}
    assert events.index('sync && mount -o remount,ro /')<events.index('snapshot-frozen')
    assert events.index('mount -o remount,rw /')<events.index('init 3')
    assert events.index('sharing-stop')<events.index('sync && mount -o remount,ro /')
    assert events.index('mount -o remount,rw /')<events.index('sharing-start')<events.index('init 3')
    assert services=={'smbd':True,'nmbd':True,'wsdd':False}
    manifest=json.loads(next((root/'private').glob('receiver-full-*/manifest.json')).read_text())
    assert manifest['complete'] is (not fail_snapshot) and manifest['receiver_recovery_errors']==[]
    assert manifest['sharing_services_restored']
    if fail_snapshot:
        assert not any(item.startswith('export-') for item in events)
        assert not manifest['configuration_snapshot_frozen']
    else:
        assert events.index('snapshot-frozen')<events.index('export-rootfs')
        assert manifest['configuration_snapshot_frozen']
        assert manifest['configuration_snapshot']==str(root/'frozen-config')


with tempfile.TemporaryDirectory(prefix='magicbox-frozen-backup-test-') as temporary:
    root=Path(temporary)
    exercise(root/'success',False)
    exercise(root/'injected-failure',True)
print('PASS: frozen-state gate, explicit confirmation, snapshot-after-freeze ordering, and root/GUI recovery after injected snapshot failure. No receiver contacted; non-OS fixtures removed.')
