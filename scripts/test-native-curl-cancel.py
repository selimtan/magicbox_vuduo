"""Actual localhost stalled-body cancellation; PC test, not receiver timing."""
from datetime import datetime, timezone
import hashlib
import http.server
import json
from pathlib import Path
import subprocess
import tempfile
import threading

ROOT=Path(__file__).resolve().parents[1]
finish=threading.Event()
requests=[]


class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def do_GET(self):
        requests.append(self.path)
        self.send_response(200)
        self.send_header('Content-Length','1048576' if self.path=='/stall' else '10')
        self.end_headers()
        if self.path=='/stall':
            self.wfile.write(b'x')
            self.wfile.flush()
            finish.wait(4)
        else:
            assert self.path=='/ok','An already cancelled transfer reached the server'
            self.wfile.write(b'fixture-ok')


server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Fixture)
threading.Thread(target=server.serve_forever,daemon=True).start()
try:
    with tempfile.TemporaryDirectory(prefix='magicbox-curl-cancel-',dir='/tmp') as temporary:
        binary=Path(temporary)/'cancel'
        subprocess.run(['g++','-std=gnu++17','-O2','-Wall','-Wextra','-pthread','-I'+str(ROOT/'enigma2'),
                        str(ROOT/'scripts/native-curl-cancel-tests.cpp'),'-lcurl','-o',str(binary)],check=True)
        output=subprocess.check_output([str(binary),'http://127.0.0.1:'+str(server.server_port)],timeout=10,text=True)
        result=json.loads(output)
        assert requests==['/stall','/ok']
        result.update(scope='Host localhost fixture only; native receiver timing remains pending',
                      tested_at=datetime.now(timezone.utc).isoformat(),
                      transfer_header_sha256=hashlib.sha256((ROOT/'enigma2/lib/magicbox/curltransfer.h').read_bytes()).hexdigest())
        (ROOT/'private/curl-cancellation-host-20261104.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result))
finally:
    finish.set()
    server.shutdown()
    server.server_close()
