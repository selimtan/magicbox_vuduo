"""Verify native planning/atomic commit/recovery with isolated synthetic data."""
import copy
import json
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
from test_tkgs import fixtures, DATABASE
from MagicBox import tkgs_protocol as wire, tkgs_store as reference

work_root = ROOT/'test-work'
work_root.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(prefix='tkgs-store-', dir=work_root) as temporary:
    work = pathlib.Path(temporary)
    executable = work/'store-test'
    subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-I'+str(ROOT/'enigma2/lib/magicbox'), str(ROOT/'enigma2/lib/magicbox/tkgsstore.cpp'),
                    str(ROOT/'scripts/native-tkgs-store-cli.cpp'), '-Wl,--wrap=rename', '-ljson-c', '-o', str(executable)], check=True)
    def run(*args, check=True, env=None):
        return subprocess.run([str(executable), *map(str,args)], check=check, capture_output=True, text=True, env=env)
    def save(name, value):
        path = work/name
        path.write_text(json.dumps(value) if not isinstance(value,str) else value)
        return path
    table = wire.decode(fixtures()[1])
    options = {'mode': 'auto', 'order': 'HD', 'encrypted': False}
    previous = {'channels': [{'name': 'TRT 1 HD', 'reference': 'old', 'picon': 'trt.png'}]}
    table_path, db_path, previous_path, options_path = [save(name, value) for name,value in [('table.json',table),('lamedb',DATABASE),('previous.json',previous),('options.json',options)]]
    result = json.loads(run('plan', table_path, db_path, previous_path, options_path).stdout)
    expected = reference.plan(table, DATABASE, previous, options)
    assert reference.read_db(result['database']) == reference.read_db(expected['database'])
    actual_channel, expected_channel = result['catalog']['channels'][0], expected['catalog']['channels'][0]
    for key in ['name','frequency','symbol_rate','polarization','quality','satellite','lcn','tkgs_lcn','picon','encrypted']:
        assert actual_channel[key] == expected_channel[key], key
    assert actual_channel['reference'].lower() == expected_channel['reference'].lower()
    result_path = save('plan.json', result)
    receiver = work/'receiver'; receiver.mkdir()
    (receiver/'lamedb').write_text(DATABASE)
    (receiver/'userbouquet.magicbox.tv').write_text('#NAME Before\n')
    backup = pathlib.Path(run('commit', result_path, receiver).stdout)
    assert (receiver/'magicbox-tkgs/channels.json').exists()
    run('restore', receiver)
    assert (receiver/'lamedb').read_text() == DATABASE
    assert (receiver/'userbouquet.magicbox.tv').read_text() == '#NAME Before\n'
    assert not (receiver/'magicbox-tkgs/channels.json').exists()
    # Inject an actual rename failure after lamedb/bouquets were replaced.
    environment = dict(os.environ, MAGICBOX_TEST_FAIL_CATALOG='1')
    assert run('commit', result_path, receiver, check=False, env=environment).returncode == 1
    assert (receiver/'lamedb').read_text() == DATABASE
    assert not (receiver/'magicbox-tkgs/transaction.json').exists()
    backup = pathlib.Path(run('commit', result_path, receiver).stdout)
    (receiver/'magicbox-tkgs/transaction.json').write_text(json.dumps({'backup': backup.name}))
    assert run('recover', receiver).stdout == '1'
    assert (receiver/'lamedb').read_text() == DATABASE
    for index in range(5):
        (receiver/'userbouquet.magicbox.tv').write_text('#NAME Before %d\n' % index)
        run('commit', result_path, receiver)
    retained = list((receiver/'magicbox-tkgs/backups').iterdir())
    assert len(retained) == 3
    run('restore', receiver)
    assert (receiver/'userbouquet.magicbox.tv').read_text() == '#NAME Before 4\n'
    for change in [{'tsid':0,'onid':0}, {'encrypted':True}, {'video_type':7}]:
        invalid = copy.deepcopy(table); invalid['channels'][0].update(change)
        # Empty DVB db prevents the original service rescuing the missing IDs.
        empty = save('empty-db', 'eDVB services /4/\ntransponders\nend\nservices\nend\n')
        assert run('plan', save('invalid.json',invalid), empty, previous_path, options_path, check=False).returncode == 1
print('PASS native TKGS store: reference plan equivalence, other-satellite preservation, private backup, restore, write-failure rollback, interrupted-transaction recovery, invalid-ID/encrypted/HEVC rejection')
