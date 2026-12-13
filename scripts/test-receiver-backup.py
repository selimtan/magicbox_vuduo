"""Exercise the read-only backup transport with temporary regular-file data.

No receiver connection, flash operation, remount or GUI restart is performed.
"""
import hashlib
from http.server import HTTPServer
import importlib.util
import json
from pathlib import Path
import tempfile
import threading
import time
import urllib.error
import urllib.request


spec = importlib.util.spec_from_file_location('backup_agent', Path(__file__).with_name('receiver-backup-agent.py'))
agent = importlib.util.module_from_spec(spec)
spec.loader.exec_module(agent)


class Fixture:
    def __init__(self, path):
        self.path = path
        self.safe = False
        self.exports = {'rootfs': {'bytes': path.stat().st_size}, 'kernel': {'bytes': 128}}
        self.truncate = False
        self.overrun = False
        self.reads = 0

    def state(self):
        return {'root_readonly': self.safe, 'enigma_stopped': self.safe}

    def info(self):
        return dict(fixture=True, **self.state())

    def chunks(self, name):
        self.reads += 1
        with self.path.open('rb') as source:
            if name == 'kernel':
                yield source.read(32 if self.truncate else 128)
            else:
                while block := source.read(32768):
                    yield block
        if self.overrun:
            yield b'unexpected trailing data'


with tempfile.TemporaryDirectory(prefix='magicbox-backup-transport-') as temporary:
    path = Path(temporary)/'private-fixture.bin'
    payload = bytes(range(256))*4096
    path.write_bytes(payload)
    backend = Fixture(path)
    token = 'ab'*32
    server = HTTPServer(('127.0.0.1', 0), agent.handler_for(backend, token, '127.0.0.1'))
    server.results = {}
    server.stopping = False
    server.deadline = time.monotonic()+30
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()

    def request(endpoint, credential=token):
        target = urllib.request.Request('http://127.0.0.1:%d%s' % (server.server_port, endpoint),
                                        headers={'Authorization': 'Bearer '+credential})
        return urllib.request.urlopen(target, timeout=3)

    def denied(endpoint, code, credential=token):
        try:
            request(endpoint, credential)
            raise AssertionError('Request was unexpectedly accepted')
        except urllib.error.HTTPError as error:
            assert error.code == code, (error.code, code)

    try:
        denied('/info', 403, 'wrong-token')
        denied('/export/rootfs', 409)
        assert backend.reads == 0
        for endpoint in ('/export/../../etc/shadow', '/export/rootfs?path=/etc/shadow',
                         '/export/bootloader', '/etc/shadow'):
            denied(endpoint, 404)
        backend.safe = True
        with request('/export/rootfs') as response:
            assert response.read() == payload
        result = json.load(request('/result/rootfs'))
        assert result == {'complete': True, 'bytes': len(payload), 'sha256': hashlib.sha256(payload).hexdigest()}
        backend.truncate = True
        try:
            with request('/export/kernel') as response:
                response.read()
            raise AssertionError('Short export was accepted')
        except __import__('http.client', fromlist=['IncompleteRead']).IncompleteRead:
            pass
        assert json.load(request('/result/kernel'))['complete'] is False
        backend.truncate = False
        backend.overrun = True
        with request('/export/rootfs') as response:
            assert response.read() == payload
        # Content-Length alone cannot prove completion; the explicit result must agree.
        assert json.load(request('/result/rootfs'))['complete'] is False
        backend.overrun = False
        server.deadline = time.monotonic()-1
        try:
            with request('/export/rootfs') as response:
                response.read()
            raise AssertionError('Expired agent exported data')
        except __import__('http.client', fromlist=['IncompleteRead']).IncompleteRead:
            pass
        assert json.load(request('/result/rootfs'))['complete'] is False
        assert agent.mips_ioctl(4, 11, 8) == 0x80084d0b
        assert agent.mips_ioctl(2, 18, 16) == 0x40104d12
        print('PASS: authentication, fixed exports, read-only state, digest, truncated/oversize transfer and expiry')
    finally:
        server.shutdown()
        server.server_close()
        worker.join(timeout=3)
