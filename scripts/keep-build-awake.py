"""Keep Windows awake only while this task's exported build disk is open."""
import argparse
import ctypes
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
kernel = ctypes.WinDLL('kernel32', use_last_error=True)
kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel.OpenProcess.restype = wintypes.HANDLE
kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
kernel.QueryFullProcessImageNameW.restype = wintypes.BOOL
kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel.WaitForSingleObject.restype = wintypes.DWORD
kernel.CloseHandle.argtypes = [wintypes.HANDLE]
kernel.SetThreadExecutionState.argtypes = [wintypes.DWORD]
kernel.SetThreadExecutionState.restype = wintypes.DWORD

parser = argparse.ArgumentParser()
parser.add_argument('--ssh', action='store_true', help='Follow the task native OpenSSH tunnel instead of qemu-nbd')
args = parser.parse_args()
process_id = int((ROOT/('build-vm/native-ssh.pid' if args.ssh else 'build-vm/nbd.pid')).read_text().strip())
handle = kernel.OpenProcess(0x00100000 | 0x1000, False, process_id)
if not handle:
    raise ctypes.WinError(ctypes.get_last_error())
try:
    name = ctypes.create_unicode_buffer(32768)
    size = wintypes.DWORD(len(name))
    if not kernel.QueryFullProcessImageNameW(handle, 0, name, ctypes.byref(size)):
        raise ctypes.WinError(ctypes.get_last_error())
    expected = Path('C:/Windows/System32/OpenSSH/ssh.exe') if args.ssh else ROOT.parent/'tools/qemu-native/qemu-nbd.exe'
    if Path(name.value).resolve() != expected.resolve():
        raise RuntimeError('The PID no longer identifies the task build-disk process')
    if not kernel.SetThreadExecutionState(0x80000001):
        raise ctypes.WinError(ctypes.get_last_error())
    print('Task-only system sleep prevention active; display power settings are unchanged.', flush=True)
    try:
        while True:
            status = kernel.WaitForSingleObject(handle, 30000)
            if status == 0:
                break
            if status != 0x102:
                raise ctypes.WinError(ctypes.get_last_error())
    finally:
        kernel.SetThreadExecutionState(0x80000000)
        print('Task build disk closed; sleep prevention released.', flush=True)
finally:
    kernel.CloseHandle(handle)
