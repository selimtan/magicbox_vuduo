"""Temporary, read-only backup transport for the original Vu+ Duo.

It never stops Enigma2, remounts filesystems or writes flash. Exports require
Enigma2 to be stopped and the UBIFS root to be mounted read-only by the caller.
Only the fixed root volume and kernel partition can be read. No credentials
or backup data are sent to the update/build server.

Linux v3.9 ABI references (MIPS ioctl encoding differs from x86):
https://github.com/torvalds/linux/blob/v3.9/arch/mips/include/uapi/asm/ioctl.h
https://github.com/torvalds/linux/blob/v3.9/include/uapi/mtd/mtd-abi.h
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import socket
import stat
import struct
import time


def read(path):
    return Path(path).read_text().strip()


def mips_ioctl(direction, number, size):
    return (direction << 29) | (size << 16) | (ord('M') << 8) | number


def ecc_stats(fd):
    import fcntl
    output = bytearray(16)
    fcntl.ioctl(fd, mips_ioctl(2, 18, 16), output, True)
    return dict(zip(('corrected', 'failed', 'badblocks', 'bbtblocks'), struct.unpack('=4I', output)))


def kernel_bad_blocks(fd, size, erase):
    import fcntl
    bad = []
    for offset in range(0, size, erase):
        position = bytearray(struct.pack('=q', offset))
        value = fcntl.ioctl(fd, mips_ioctl(4, 11, 8), position, True)
        if value not in (0, 1):
            raise RuntimeError('Unexpected MEMGETBADBLOCK result')
        if value:
            bad.append(offset)
    return bad


def backup_state():
    roots = [line.split() for line in read('/proc/mounts').splitlines()
             if line.split()[1:3] == ['/', 'ubifs']]
    stopped = True
    for path in Path('/proc').glob('[0-9]*/comm'):
        try:
            if read(path) == 'enigma2':
                stopped = False
                break
        except FileNotFoundError:
            pass  # A process can exit between directory enumeration and open().
    # The legacy "rootfs / rootfs rw" entry is not the actual UBIFS mount.
    readonly = len(roots) == 1 and roots[0][0] == 'ubi0:rootfs' and 'ro' in roots[0][3].split(',')
    return {'root_readonly': readonly, 'enigma_stopped': stopped}


class Receiver:
    def __init__(self):
        if read('/proc/stb/info/vumodel') != 'duo' or read('/proc/stb/info/chipset') != '7335':
            raise RuntimeError('Only the original BCM7335 Vu+ Duo is supported')
        if not os.uname().machine.startswith('mips'):
            raise RuntimeError('Unexpected ioctl architecture')
        volumes = sorted(path.name for path in Path('/sys/class/ubi').glob('ubi0_*'))
        if volumes != ['ubi0_0'] or read('/sys/class/ubi/ubi0_0/name') != 'rootfs':
            raise RuntimeError('Unexpected UBI volume layout')
        if read('/sys/class/ubi/ubi0_0/upd_marker') != '0':
            raise RuntimeError('The root volume has an incomplete update marker')
        geometry = {}
        for name, expected in (('mtd0', 0x7600000), ('mtd1', 0x400000)):
            entry = {key: int(read('/sys/class/mtd/'+name+'/'+key))
                     for key in ('size', 'erasesize', 'writesize')}
            if entry != {'size': expected, 'erasesize': 131072, 'writesize': 2048}:
                raise RuntimeError('Unexpected flash geometry: '+name)
            geometry[name] = entry
        size = int(read('/sys/class/ubi/ubi0_0/data_bytes'))
        leb = int(read('/sys/class/ubi/ubi0_0/usable_eb_size'))
        reserved = int(read('/sys/class/ubi/ubi0_0/reserved_ebs'))
        if leb != 126976 or not 0 < reserved <= 920 or size != leb * reserved:
            raise RuntimeError('Unexpected root volume size')
        for path in ('/dev/ubi0_0', '/dev/mtd0', '/dev/mtd1'):
            if not stat.S_ISCHR(os.stat(path).st_mode):
                raise RuntimeError('Expected a character device: '+path)
        with open('/dev/mtd1', 'rb', buffering=0) as source:
            bad = kernel_bad_blocks(source.fileno(), geometry['mtd1']['size'], 131072)
            kernel_ecc = ecc_stats(source.fileno())
        self.exports = {
            'rootfs': {'path': '/dev/ubi0_0', 'bytes': size, 'erase': leb, 'bad': [],
                       'ecc_path': '/dev/mtd0'},
            'kernel': {'path': '/dev/mtd1', 'bytes': 0x400000-len(bad)*131072,
                       'erase': 131072, 'bad': bad, 'ecc_path': '/dev/mtd1'},
        }
        self.facts = {'vumodel': 'duo', 'chipset': '7335', 'kernel': os.uname().release,
                      'geometry': geometry, 'root_bytes': size, 'root_lebs': reserved,
                      'leb_bytes': leb, 'kernel_bad_blocks': bad, 'kernel_ecc': kernel_ecc,
                      'scope': 'root UBIFS volume and ECC-corrected kernel; no OOB or bootloader'}

    def state(self):
        return backup_state()

    def info(self):
        return dict(self.facts, **self.state())

    def chunks(self, name):
        entry = self.exports[name]
        with open(entry['ecc_path'], 'rb', buffering=0) as ecc_source:
            before = ecc_stats(ecc_source.fileno())
            with open(entry['path'], 'rb', buffering=0) as source:
                remaining = entry['bytes']
                physical = 0
                while remaining:
                    state = self.state()
                    if not state['root_readonly'] or not state['enigma_stopped']:
                        raise RuntimeError('Receiver left the consistent backup state')
                    if physical in entry['bad']:
                        source.seek(entry['erase'], os.SEEK_CUR)
                        physical += entry['erase']
                        continue
                    amount = min(entry['erase'], remaining)
                    # FileIO may legally return a short read: collect exactly one LEB.
                    block = bytearray()
                    while len(block) < amount:
                        part = source.read(amount-len(block))
                        if not part:
                            raise RuntimeError('Unexpected end of flash volume')
                        block.extend(part)
                    yield block
                    remaining -= amount
                    physical += amount
            after = ecc_stats(ecc_source.fileno())
            if after['failed'] != before['failed']:
                raise RuntimeError('An uncorrectable ECC error occurred during backup')


def handler_for(backend, token, peer):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.0'

        def setup(self):
            self.request.settimeout(20)
            super().setup()

        def log_message(self, *unused):
            pass

        def json(self, value, status=200):
            payload = (json.dumps(value, sort_keys=True)+'\n').encode()
            self.send_response(status)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

        def do_GET(self):
            authorization = self.headers.get('Authorization', '')
            if self.client_address[0] != peer or not hmac.compare_digest(authorization, 'Bearer '+token):
                return self.json({'error': 'unauthorized'}, 403)
            self.connection.settimeout(20)
            if self.path == '/info':
                return self.json(backend.info())
            if self.path == '/stop':
                self.server.stopping = True
                return self.json({'stopped': True})
            if self.path.startswith('/result/'):
                name = self.path[len('/result/'):]
                return self.json(self.server.results.get(name, {'complete': False}))
            name = self.path[len('/export/'):] if self.path.startswith('/export/') else ''
            if name not in backend.exports:
                return self.json({'error': 'unknown export'}, 404)
            state = backend.state()
            if not state['root_readonly'] or not state['enigma_stopped']:
                return self.json({'error': 'consistent backup state required'}, 409)
            self.server.results[name] = {'complete': False}
            expected = backend.exports[name]['bytes']
            digest = hashlib.sha256()
            count = 0
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', str(expected))
            self.end_headers()
            try:
                for block in backend.chunks(name):
                    if time.monotonic() >= self.server.deadline:
                        raise RuntimeError('Temporary backup agent expired')
                    if count+len(block) > expected:
                        raise RuntimeError('Export exceeded its fixed size')
                    self.wfile.write(block)
                    digest.update(block)
                    count += len(block)
                self.wfile.flush()
                if count != expected:
                    raise RuntimeError('Incomplete export')
                self.server.results[name] = {'complete': True, 'bytes': count, 'sha256': digest.hexdigest()}
            except Exception as error:
                self.server.results[name] = {'complete': False, 'bytes': count, 'error': type(error).__name__}
                self.close_connection = True
    return Handler


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--config', type=Path, required=True)
    args = parser.parse_args()
    os.umask(0o077)
    config = json.loads(args.config.read_text())
    token, peer = config['token'], config['peer']
    socket.inet_aton(peer)
    if len(token) != 64 or any(char not in '0123456789abcdef' for char in token):
        raise ValueError('Invalid ephemeral token')
    backend = Receiver()
    server = HTTPServer(('0.0.0.0', 0), handler_for(backend, token, peer))
    server.timeout = 1
    server.results = {}
    server.stopping = False
    ready = args.config.parent/'ready.json'
    ready.write_text(json.dumps({'pid': os.getpid(), 'port': server.server_port}))
    deadline = server.deadline = time.monotonic()+1200
    try:
        while not server.stopping and time.monotonic() < deadline:
            server.handle_request()
    finally:
        server.server_close()
        ready.unlink(missing_ok=True)


if __name__ == '__main__':
    main()
