"""Check Windows QEMU NBD discard on a disposable non-OS disk only."""
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT/'tools/qemu-native'
CACHE = Path(os.environ['LOCALAPPDATA'])/'CodexBuildCache/magicbox-vuduo-01a1a15f'
PORT = 22029
FLAGS = subprocess.CREATE_NO_WINDOW


def run(executable, *arguments):
    output = subprocess.run([str(TOOLS/executable), *map(str, arguments)], check=True,
                            capture_output=True, text=True, timeout=45, creationflags=FLAGS).stdout
    if 'verification failed' in output.lower():
        raise AssertionError('The disposable disk pattern did not match')
    return output


def allocated(path):
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    function = kernel.GetCompressedFileSizeW
    function.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]
    function.restype = wintypes.DWORD
    high = wintypes.DWORD()
    ctypes.set_last_error(0)
    low = function(str(path), ctypes.byref(high))
    if low == 0xffffffff and ctypes.get_last_error():
        raise ctypes.WinError(ctypes.get_last_error())
    return high.value*2**32+low


if __name__ == '__main__':
    if os.name != 'nt' or not CACHE.is_dir() or shutil.disk_usage(CACHE).free < 8.5*1024**3:
        raise RuntimeError('The existing Windows task cache and SSD safety margin are required')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', PORT))
    with tempfile.TemporaryDirectory(prefix='discard-fixture-', dir=CACHE) as temporary:
        folder = Path(temporary).resolve()
        assert folder.parent == CACHE.resolve() and folder.name.startswith('discard-fixture-')
        disk = folder/'non-os-fixture.qcow2'
        run('qemu-img.exe', 'create', '-f', 'qcow2', disk, '64M')
        with (folder/'server.log').open('wb') as errors:
            server = subprocess.Popen([str(TOOLS/'qemu-nbd.exe'), '--persistent', '--bind=127.0.0.1',
                '--port='+str(PORT), '--export-name=magicbox-discard-fixture', '--discard=unmap',
                '--format=qcow2', str(disk)], stdout=subprocess.DEVNULL, stderr=errors, creationflags=FLAGS)
            try:
                deadline = time.monotonic()+15
                while time.monotonic() < deadline:
                    if server.poll() is not None:
                        raise RuntimeError('The disposable NBD server failed to start')
                    try:
                        with socket.create_connection(('127.0.0.1', PORT), timeout=1):
                            break
                    except OSError:
                        time.sleep(0.1)
                else:
                    raise TimeoutError('The disposable NBD server did not listen')
                uri = 'nbd://127.0.0.1:'+str(PORT)+'/magicbox-discard-fixture'
                run('qemu-io.exe', '-d', 'unmap', '-f', 'nbd', '-c', 'write -P 0xa5 0 16M',
                    '-c', 'flush', '-c', 'read -P 0xa5 0 16M', uri)
                before = allocated(disk)
                before_length = disk.stat().st_size
                run('qemu-io.exe', '-d', 'unmap', '-f', 'nbd', '-c', 'discard 0 16M',
                    '-c', 'flush', '-c', 'read -P 0 0 16M', uri)
                after = allocated(disk)
                run('qemu-io.exe', '-d', 'unmap', '-f', 'nbd', '-c', 'write -P 0x3c 32M 16M',
                    '-c', 'flush', '-c', 'read -P 0x3c 32M 16M', '-c', 'read -P 0 0 16M', uri)
                reused = allocated(disk)
                if (before < 16*1024**2 or reused > before+1024**2 or
                        disk.stat().st_size > before_length+1024**2):
                    raise AssertionError('Discarded clusters were not reused for new virtual offsets')
            finally:
                # Only this freshly created fixture server is terminated. The
                # running build servers and both SSH tunnels are untouched.
                server.terminate()
                server.wait(timeout=10)
        run('qemu-img.exe', 'check', '-f', 'qcow2', disk)
        report = {'passed': True, 'scope': 'disposable 64 MiB non-OS NBD disk only',
                  'write_and_zero_read_verified': True, 'qcow2_check_passed': True,
                  'host_allocated_before': before, 'host_allocated_after': after,
                  'host_space_reclaimed': after < before-8*1024**2,
                  'host_allocated_after_reuse': reused, 'qcow2_clusters_reused': True,
                  'running_build_changed': False}
        assert folder.parent == CACHE.resolve()  # Bound recursive temporary cleanup.
    print(json.dumps(report))
