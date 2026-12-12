"""Deployment guards use host-side fakes; no receiver connection is made."""
import importlib.util,json,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/receiver'))
import device
spec=importlib.util.spec_from_file_location('native_install',ROOT/'tools/receiver/install-nostalji.py')
installer=importlib.util.module_from_spec(spec);spec.loader.exec_module(installer)
requests=[]
def unexpected(*args,**kwargs):raise AssertionError('A rejected build attempted receiver access')
original_get,original_put=device.get,device.put
device.get=device.put=unexpected
with tempfile.TemporaryDirectory(prefix='native-install-guards-') as temporary:
    base=Path(temporary)
    for record in ({'runtime':'hybrid','python_bridge':True},
                   {'runtime':'cpp','python_bridge':False,'python_startup_enabled':True,'swig_module_built':False,'target_abi_verified':True,'native_entry_verified':True,'package_payload_verified':True,'sha256':'invalid'}):
        (base/'collection.json').write_text(json.dumps(record));(base/'enigma2').write_bytes(b'unverified artifact')
        try:installer.install(base)
        except RuntimeError:pass
        else:raise AssertionError('Unsafe build was accepted')
    original_root=installer.ROOT
    installer.ROOT=base
    private=base/'private';transaction=private/'verified-install';transaction.mkdir(parents=True)
    pointer={'directory':str(transaction)}
    (private/'nostalji-active-transaction.json').write_text(json.dumps(pointer))
    record=dict(phase='installed-home-ready',host=device.HOST,runtime='cpp',python_initialized=False,
                rows=[dict(target='/usr/bin/enigma2',sha256='a'*64)])
    (transaction/'manifest.json').write_text(json.dumps(record))
    assert installer.baseline_before_install(True)==('a'*64,pointer)
    assert installer.baseline_before_install(False)==(installer.BASELINE_CORE,None)
    for change in ({'phase':'committed'},{'host':'192.0.2.1'},{'python_initialized':True},
                   {'rows':record['rows']*2}):
        (transaction/'manifest.json').write_text(json.dumps(dict(record,**change)))
        try:installer.baseline_before_install(True)
        except RuntimeError:pass
        else:raise AssertionError('An unverified native baseline was accepted')
    (private/'nostalji-active-transaction.json').write_text(json.dumps({'directory':str(base)}))
    try:installer.baseline_before_install(True)
    except RuntimeError:pass
    else:raise AssertionError('A transaction outside the private workspace was accepted')
    installer.ROOT=original_root
response={}
def put(path,payload):
    request=json.loads(payload);requests.append(request)
    response.clear();response.update(request_id=request['request_id'],runtime='cpp',python_bridge=False,python_initialized=False,paint_count=1)
def get(path):return json.dumps(response).encode()
device.put,device.get=put,get
assert device.native_request('snapshot')['runtime']=='cpp'
assert requests[-1]['action']=='snapshot'
def initialized(path):
    value=dict(response,python_initialized=True);return json.dumps(value).encode()
device.get=initialized
try:device.native_request('snapshot')
except RuntimeError:pass
else:raise AssertionError('A Python-initialized GUI was accepted as native')
device.get,device.put=original_get,original_put
print('PASS artifact rejection, pinned prior native installation and native control identity checks')

# Exercise the actual receiver-side backup selector with isolated files and
# simulated capacities. No receiver connection or host system path is used.
import ast,gzip,types,hashlib
tree=ast.parse((ROOT/'tools/receiver/install-nostalji.py').read_text())
backup_source=next(node.value for node in ast.walk(tree) if isinstance(node,ast.Constant)
    and isinstance(node.value,str) and 'Insufficient disk space for compressed public rollback' in node.value)
with tempfile.TemporaryDirectory(prefix='native-rollback-space-') as temporary:
    root=Path(temporary);hdd=root/'hdd';library=root/'library';hdd.mkdir();library.mkdir()
    engine=root/'engine';engine.write_bytes(hashlib.shake_256(b'rollback-capacity-fixture').digest(512*1024))
    mounts=root/'mounts';mounts.write_text('device '+str(hdd)+' ext4 rw 0 0\n')
    target='/usr/lib/magicbox/games/magicbox-game-cps2'
    def choose(rows,hdd_free,root_free,persistent=True,symlink=False):
        selected_library=library
        if symlink:
            selected_library=root/'library-link'
            if not selected_library.exists():selected_library.symlink_to(library,target_is_directory=True)
        def path(value):
            value=str(value)
            if value=='/media/hdd':return hdd
            if value.startswith('/media/hdd/'):return hdd/value.rsplit('/',1)[1]
            if value=='/usr/lib/magicbox':return selected_library
            if value.startswith('/usr/lib/magicbox/games/magicbox-game-'):return engine
            if value=='/proc/mounts':return mounts
            if value=='/':
                return root if persistent else types.SimpleNamespace(stat=lambda:types.SimpleNamespace(st_dev=library.stat().st_dev+1))
            raise AssertionError('Unexpected filesystem access: '+value)
        def statvfs(value):
            assert value in (str(hdd),str(selected_library))
            return types.SimpleNamespace(f_bavail=hdd_free if value==str(hdd) else root_free,f_frsize=1)
        code=backup_source%(json.dumps(rows),'/media/hdd/magicbox-nostalji-test')
        code=code[code.index('rows=json.loads'):code.index('backup.mkdir(mode=0o700)')]
        context=dict(json=json,gzip=gzip,os=types.SimpleNamespace(statvfs=statvfs),pathlib=types.SimpleNamespace(Path=path))
        exec(compile(code,'receiver-backup-selector','exec'),context)
        return context['base'],context['backup']
    row=dict(target=target,old_sha256='a'*64)
    sega=dict(row,target=target.replace('cps2','sega'))
    assert choose([row],4*1024**2,8*1024**2)[0]==hdd
    assert choose([row],1100*1024,8*1024**2)[0]==library
    assert choose([sega],1100*1024,8*1024**2)[0]==library
    assert choose([dict(row,old_sha256=None)],1100*1024,8*1024**2)[0]==hdd
    for rows,root_free,persistent,symlink in (
        ([row],512*1024,True,False),
        ([row,row],8*1024**2,True,False),
        ([row,sega],8*1024**2,True,False),
        ([dict(row,target=target.replace('cps2','cps1'))],8*1024**2,True,False),
        ([row],8*1024**2,False,False),
        ([row],8*1024**2,True,True),
    ):
        try:choose(rows,1100*1024,root_free,persistent,symlink)
        except AssertionError:pass
        else:raise AssertionError('Unsafe or unsupported internal rollback selection was accepted')
    collision=library/'magicbox-nostalji-test';collision.mkdir()
    try:choose([row],1100*1024,8*1024**2)
    except AssertionError:pass
    else:raise AssertionError('Existing rollback directory was accepted')
    assert list(collision.iterdir())==[]
    collision.rmdir()
    for mount_lines in ('device '+str(hdd)+' ext4 ro 0 0\n',
                        'under '+str(hdd)+' fuseblk ro 0 0\nupper '+str(hdd)+' vfat rw 0 0\n'):
        mounts.write_text(mount_lines)
        assert choose([row],4*1024**2,8*1024**2)[0]==library
        assert choose([sega],4*1024**2,8*1024**2)[0]==library
        try:choose([row,row],4*1024**2,8*1024**2)
        except AssertionError:pass
        else:raise AssertionError('Ambiguous or read-only HDD was accepted for multiple payloads')
print('PASS persistent engine-only rollback selection, capacity, scope, symlink and collision guards')
