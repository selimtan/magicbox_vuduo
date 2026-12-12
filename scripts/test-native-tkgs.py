"""Compare the native parser with the established synthetic protocol vectors."""
import json
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent/'magicbox-launcher'))
from test_tkgs import fixtures, packets, section
from MagicBox import tkgs_protocol as reference

payload, sections = fixtures()
with tempfile.TemporaryDirectory(prefix='magicbox-tkgs-native-') as temporary:
    work = pathlib.Path(temporary)
    executable = work/'tkgs-native-test'
    subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-pthread',
                    '-I'+str(ROOT/'enigma2/lib/magicbox'), str(ROOT/'enigma2/lib/magicbox/model.cpp'),
                    str(ROOT/'enigma2/lib/magicbox/tkgs.cpp'), str(ROOT/'scripts/native-tkgs-cli.cpp'),
                    '-ljson-c', '-lcurl', '-lcrypto', '-lz', '-o', str(executable)], check=True)
    good = [b''.join(sections), b''.join(reversed(sections)), b''.join(sections+sections[:1]),
            packets(sections), packets(sections)[:188]+packets(sections), b'noise'+b''.join(sections)]
    expected = json.loads(json.dumps(reference.decode(sections)))
    for index, data in enumerate(good):
        path = work/('good-%d.bin' % index)
        path.write_bytes(data)
        for mode in ([], ['--stream']):
            actual = subprocess.run([str(executable), str(path), *mode], capture_output=True, check=True)
            assert json.loads(actual.stdout) == expected, ('Native/reference mismatch', index, mode, actual.stdout)
    corrupt = bytearray(sections[0]); corrupt[-1] ^= 1
    embedded = bytearray(payload); embedded[payload.index(b'\x42\xb0')+8] ^= 1
    bad = [sections[0], bytes(corrupt)+sections[1], section(0xa7, 1, bytes(embedded)),
           section(0xa7, 1, payload[:-1]), section(0xa7, 1, payload+b'BAD'), section(0xa7, 1, b'\xff\xff'),
           sections[0]+section(0xa7, 1, b'other', 0, 1)+sections[1]]
    for index, data in enumerate(bad):
        path = work/('bad-%d.bin' % index); path.write_bytes(data)
        for mode in ([], ['--stream']):
            result = subprocess.run([str(executable), str(path), *mode], capture_output=True)
            assert result.returncode == 1, ('Unsafe acceptance', index, mode)
    # A large TS capture is streamed in 64 KiB blocks on the 128 MiB receiver.
    large = work/'large.ts'
    with large.open('wb') as capture:
        capture.write(packets(sections))
        for _ in range(512):
            capture.write(b'\xff'*65536)
    memory = work/'peak-rss-kib'
    actual = subprocess.run(['/usr/bin/time', '-f', '%M', '-o', str(memory), str(executable), str(large), '--stream'], capture_output=True, check=True)
    assert json.loads(actual.stdout) == expected
    assert int(memory.read_text()) < 32768, 'Streaming capture retained the full TS file'
    print('streaming_capture_peak_rss_kib='+memory.read_text().strip())
print('PASS native TKGS: buffered/streaming complete-table equivalence, damaged/incomplete/conflicting-table rejection, bounded large-capture memory')
