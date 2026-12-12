"""Compile the real C++ model and exercise it against a localhost API fixture."""
import http.server
import json
import pathlib
import subprocess
import tempfile
import threading
import urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[1]


class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        parsed = urllib.parse.urlsplit(self.path)
        query = urllib.parse.parse_qs(parsed.query)
        if parsed.path.startswith('/live/'):
            # Reproduce the dedicated provider's playlist contract: the API ID
            # is a path segment, while the output type is a query parameter.
            valid = (parsed.path == '/live/nostalji-fixture/separate-secret/777'
                     and query.get('output_format') == ['ts'])
            normal = parsed.path == '/live/fixture-user/fixture-password/100.ts'
            body = b'fixture-stream' if valid or normal else b'route-not-found'
            self.send_response(200 if valid or normal else 404)
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        action = query.get('action', [''])[0]
        if not action:
            value = {'user_info': {'auth': 1, 'status': 'Active', 'allowed_output_formats': [None, 123, 'ts', 'm3u8']}}
        elif action == 'get_live_categories':
            value = [{'category_name': name, 'category_id': str(i)} for i, name in [(3, 'TR | HABER'), (2, 'TR ► SPOR'), (1, 'TR ➾ ULUSAL')]]
        elif action == 'get_live_streams':
            value = [{'name': 'Fixture TV '+str(i), 'stream_id': str(100+i)} for i in range(2)]
            user = query.get('username', [''])[0]
            if user.startswith('nostalji-'):
                value = [{'name': 'Other TV', 'stream_id': '776'}]
                if user != 'nostalji-missing':
                    value.append({'name': 'NOSTALJİ TV', 'stream_id': '777'})
                if user == 'nostalji-duplicate':
                    value.append({'name': 'Nostalji TV', 'stream_id': '778'})
        elif action == 'get_series':
            value = [{'name': 'Fixture Series', 'series_id': '500'}]
        elif action == 'get_series_info':
            value = {'episodes': {'2': [{'id': '702', 'title': 'Episode two'}], '1': [{'id': '701', 'title': 'Episode one'}]}}
        else:
            value = []
        body = json.dumps(value).encode()
        self.send_response(200)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Fixture)
threading.Thread(target=server.serve_forever, daemon=True).start()
try:
    with tempfile.TemporaryDirectory(prefix='magicbox-native-', dir='/tmp') as temporary:
        executable = pathlib.Path(temporary)/'native-model-tests'
        import sys
        sys.path.insert(0, str(ROOT/'tests/reference'))
        from legacy_tv_keys import tv_key
        catalog = json.loads((ROOT/'meta-magicbox/recipes-openpli/enigma2/files/magicbox/channels.json').read_text(encoding='utf-8'))
        keys = pathlib.Path(temporary)/'expected-keys'
        keys.write_text(''.join(tv_key(row)+'\n' for row in catalog['channels']))
        subprocess.run(['g++', '-std=c++17', '-O2', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-error=deprecated-declarations',
                        '-pthread', '-I'+str(ROOT/'enigma2'), '-I'+str(ROOT/'enigma2/lib/magicbox'), str(ROOT/'enigma2/lib/magicbox/model.cpp'),
                        str(ROOT/'scripts/native-model-tests.cpp'), '-ljson-c', '-lcurl', '-lcrypto', '-lz', '-o', str(executable)], check=True)
        subprocess.run([str(executable), str(pathlib.Path(temporary)/'receiver'), str(ROOT/'meta-magicbox/recipes-openpli/enigma2/files/magicbox'), str(server.server_port),str(keys)], check=True)
finally:
    server.shutdown()
