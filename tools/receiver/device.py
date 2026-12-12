"""Small, task-local transport for the user's Vu+ Duo (Python 3.11)."""
import argparse
import ast
import io
import json
import shlex
import time
import os
import re
import telnetlib
import urllib.request
import uuid
from ftplib import FTP, error_perm, error_temp
from pathlib import Path

def _local_receiver():
    path = Path(__file__).resolve().parents[2] / ".local" / "receiver.json"
    try:
        return json.loads(path.read_text())
    except FileNotFoundError:
        return {}


_receiver = _local_receiver()
HOST = os.environ.get("MAGICBOX_VU_HOST", _receiver.get("host", "vuduo.local"))


def identity_source():
    """Check the configured receiver before changing live state."""
    mac = os.environ.get("MAGICBOX_VU_MAC", _receiver.get("mac", "")).lower()
    if not re.fullmatch(r"(?:[0-9a-f]{2}:){5}[0-9a-f]{2}", mac):
        raise ValueError("Set MAGICBOX_VU_MAC or configure .local/receiver.json")
    return (
        "from pathlib import Path\n"
        f"assert Path('/sys/class/net/eth0/address').read_text().strip() == {mac!r}\n"
        "assert Path('/proc/stb/info/vumodel').read_text().strip() == 'duo'\n"
        "assert Path('/proc/stb/info/chipset').read_text().strip() == '7335'\n"
    )


def ftp():
    client = FTP(HOST, timeout=20)
    client.login("root", "")
    return client


def get(remote):
    # RETR is read-only: a dropped data connection can restart from byte zero.
    # Close directly so a failed QUIT cannot hide the original transfer error.
    for attempt in range(3):
        client = None
        try:
            client = ftp()
            output = io.BytesIO()
            client.retrbinary("RETR " + remote, output.write, blocksize=65536)
            return output.getvalue()
        except (OSError, EOFError, error_temp):
            if attempt == 2:
                raise
            time.sleep(0.25)
        finally:
            if client is not None:
                client.close()


def put(remote, payload):
    with ftp() as client:
        client.storbinary("STOR " + remote, io.BytesIO(payload))


def shell(command, timeout=25):
    marker = "__MAGICBOX_TRANSPORT_DONE__"
    with telnetlib.Telnet(HOST, 23, timeout=5) as connection:
        connection.read_until(b"login:", timeout=5)
        connection.write(b"root\n")
        connection.expect([br"root@vuduo:.*# "], timeout=5)
        connection.write((command + "; echo; echo " + marker + "\n").encode())
        index, _, output = connection.expect(
            [rb"(?m)^" + marker.encode() + rb"\r*$"], timeout=timeout
        )
        connection.write(b"exit\n")
    text = output.decode("utf-8", "replace").replace("\r", "")
    if index < 0:
        raise RuntimeError("Device command timed out: " + text)
    return re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", text)


def checked_source(source):
    """Keep control-script assertions effective on OpenPLi's optimized Python."""
    tree = ast.parse(source)
    if not any(isinstance(node, ast.Assert) for node in ast.walk(tree)):
        return source
    class RequiredAssertions(ast.NodeTransformer):
        def visit_Assert(self, node):
            error = ast.Call(func=ast.Name(id='AssertionError', ctx=ast.Load()),
                             args=[] if node.msg is None else [node.msg], keywords=[])
            replacement = ast.If(test=ast.UnaryOp(op=ast.Not(), operand=node.test),
                                 body=[ast.Raise(exc=error, cause=None)], orelse=[])
            return ast.copy_location(replacement, node)
    return ast.unparse(ast.fix_missing_locations(RequiredAssertions().visit(tree)))+'\n'


def script(source, timeout=25):
    path = '/tmp/magicbox-control-' + uuid.uuid4().hex + '.py'
    put(path, checked_source(source).encode('utf-8'))
    try:
        return shell('python3 ' + path, timeout=timeout)
    finally:
        try:
            with ftp() as client:
                client.delete(path)
        except Exception:
            pass


def native_available():
    try:
        value=json.loads(get('/tmp/magicbox-native-control/runtime.json'))
        return value.get('runtime')=='cpp' and value.get('python_bridge') is False
    except error_perm as error:
        if not str(error).startswith('550'):raise
        return False


def native_request(action='snapshot',timeout=5,**fields):
    nonce=uuid.uuid4().hex
    put('/tmp/magicbox-native-control/request.json',json.dumps(dict(request_id=nonce,action=action,**fields)).encode())
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        try:
            value=json.loads(get('/tmp/magicbox-native-control/result.json'))
            if value.get('request_id')==nonce:
                if value.get('error'):raise RuntimeError(value['error'])
                if value.get('runtime')!='cpp' or value.get('python_bridge') is not False or value.get('python_initialized') is not False:
                    raise RuntimeError('Receiver is not running the native C++ application without a Python interpreter')
                return value
        except error_perm as error:
            if not str(error).startswith('550'):raise
        except json.JSONDecodeError:
            # FTP can observe the result file while the C++ writer updates it.
            # Keep the nonce requirement and retry this incomplete observation.
            pass
        time.sleep(.05)
    raise TimeoutError('Native C++ control did not reply')


def screenshot(destination,mode="all"):
    if native_available():
        path='/tmp/magicbox-shot-'+uuid.uuid4().hex+'.png'
        try:
            arguments=['/usr/bin/grab','-p','-r','1280']
            if mode=='osd':arguments.append('-o')
            elif mode=='video':arguments.append('-v')
            elif mode!='all':raise ValueError('Unknown screenshot mode')
            shell(' '.join(shlex.quote(value) for value in arguments+[path]),timeout=40)
            data=get(path)
        finally:
            try:
                with ftp() as client:client.delete(path)
            except error_perm as error:
                if not str(error).startswith('550'):raise
    else:
        url="http://%s/grab?format=png&mode=%s&r=1280"%(HOST,mode)
        data=urllib.request.urlopen(url,timeout=30).read()
    if not data.startswith(b"\x89PNG"):raise RuntimeError("Screenshot did not return PNG")
    Path(destination).write_bytes(data)
    return str(destination)


def key(code):
    if native_available():return native_request('key',code=int(code))
    return urllib.request.urlopen("http://%s/web/remotecontrol?command=%d"%(HOST,int(code)),timeout=10).read().decode()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["shell", "script", "get", "put", "shot", "key"])
    parser.add_argument("arguments", nargs="+")
    args = parser.parse_args()
    if args.action == "shell":
        print(shell(args.arguments[0]))
    elif args.action == "script":
        print(script(Path(args.arguments[0]).read_text(encoding="utf-8")))
    elif args.action == "get":
        Path(args.arguments[1]).write_bytes(get(args.arguments[0]))
    elif args.action == "put":
        put(args.arguments[1], Path(args.arguments[0]).read_bytes())
    elif args.action == "shot":
        print(screenshot(args.arguments[0]))
    elif args.action == "key":
        print(key(args.arguments[0]))
