"""Prepare/start the local Ubuntu 20.04 amd64 VM; never run BitBake on macOS."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess

ROOT = Path(__file__).resolve().parents[2]
VM = ROOT / "build-vm/macos"
IMAGE = ROOT / "downloads/ubuntu-20.04-minimal-cloudimg-amd64.img"
PORT = 22022


def run(*args):
    subprocess.run([str(arg) for arg in args], check=True)


def prepare():
    os.umask(0o077)
    VM.mkdir(parents=True, exist_ok=True)
    sums = (ROOT / "downloads/ubuntu-focal-SHA256SUMS").read_text()
    expected = next(line.split()[0] for line in sums.splitlines()
                    if line.split()[-1].lstrip("*") == IMAGE.name)
    if hashlib.sha256(IMAGE.read_bytes()).hexdigest() != expected:
        raise RuntimeError("Ubuntu image checksum differs")
    disk = VM / "system.qcow2"
    if not disk.exists():
        if shutil.disk_usage(VM).free < 90 * 1024**3:
            raise RuntimeError("At least 90 GiB free space is required for a fresh build VM")
        run("qemu-img", "create", "-f", "qcow2", "-F", "qcow2", "-b", IMAGE, disk, "110G")
    for name in ("builder_ed25519", "ssh_host_ed25519_key"):
        key = VM / name
        if not key.exists():
            run("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "magicbox-local-build", "-f", key)
    seed = VM / "cloud-init"
    seed.mkdir(exist_ok=True)
    builder_key = (VM / "builder_ed25519.pub").read_text().strip()
    host_key = (VM / "ssh_host_ed25519_key.pub").read_text().strip()
    host_private = (VM / "ssh_host_ed25519_key").read_text().strip()
    (seed / "user-data").write_text(
        "#cloud-config\n"
        "users:\n  - name: builder\n    groups: [sudo]\n    shell: /bin/bash\n"
        "    sudo: ALL=(ALL) NOPASSWD:ALL\n    lock_passwd: true\n"
        "    ssh_authorized_keys:\n      - " + builder_key + "\n"
        "ssh_pwauth: false\ndisable_root: true\n"
        "hostname: magicbox-build-mac\nmanage_etc_hosts: true\n"
        "locale: en_US.UTF-8\ntimezone: UTC\n"
        "ssh_keys:\n  ed25519_private: |\n" +
        "".join("    " + line + "\n" for line in host_private.splitlines()) +
        "  ed25519_public: " + host_key + "\n"
    )
    (seed / "meta-data").write_text(
        "instance-id: magicbox-mac-amd64-focal-v1\nlocal-hostname: magicbox-build-mac\n"
    )
    (VM / "known_hosts").write_text("[127.0.0.1]:" + str(PORT) + " " + host_key + "\n")
    (VM / "ssh_config").write_text(
        "Host magicbox-build-mac\n  HostName 127.0.0.1\n  Port " + str(PORT) +
        "\n  User builder\n  BatchMode yes\n  StrictHostKeyChecking yes\n"
        '  IdentityFile "' + str(VM / "builder_ed25519") + '"\n'
        '  UserKnownHostsFile "' + str(VM / "known_hosts") + '"\n'
        "  ConnectTimeout 10\n  LogLevel ERROR\n"
    )
    if not (VM / "seed.iso").exists():
        run("hdiutil", "makehybrid", "-o", VM / "seed.iso", "-iso", "-joliet",
            "-default-volume-name", "cidata", seed)
    (VM / "inputs.json").write_text(json.dumps({
        "guest_os": "Ubuntu 20.04", "architecture": "x86_64",
        "base_image_sha256": expected, "disk_virtual_gib": 110,
        "cpus": 4, "ram_mib": 8192, "ssh_port": PORT,
        "source": "https://cloud-images.ubuntu.com/minimal/releases/focal/release/",
    }, indent=2) + "\n")
    print("LOCAL_UBUNTU_20_04_AMD64_VM_PREPARED")


def start():
    if not (VM / "system.qcow2").exists() or not (VM / "seed.iso").exists():
        raise RuntimeError("Prepare this VM first")
    with socket.socket() as probe:
        if probe.connect_ex(("127.0.0.1", PORT)) == 0:
            raise RuntimeError("SSH port is already occupied; inspect the existing VM")
    run("qemu-system-x86_64", "-name", "magicbox-build-mac",
        "-machine", "q35", "-accel", "tcg,thread=multi", "-cpu", "max",
        "-smp", "4", "-m", "8192", "-display", "none",
        "-monitor", "unix:" + str(VM / "monitor.sock") + ",server=on,wait=off",
        "-serial", "file:" + str(VM / "console.log"),
        "-drive", "file=" + str(VM / "system.qcow2") + ",format=qcow2,if=virtio",
        "-drive", "file=" + str(VM / "seed.iso") + ",format=raw,if=virtio,readonly=on",
        "-netdev", "user,id=network,hostfwd=tcp:127.0.0.1:" + str(PORT) + "-:22",
        "-device", "virtio-net-pci,netdev=network",
        "-object", "rng-random,filename=/dev/urandom,id=rng0",
        "-device", "virtio-rng-pci,rng=rng0",
        "-daemonize", "-pidfile", VM / "qemu.pid")
    pid = int((VM / "qemu.pid").read_text())
    awake = subprocess.Popen(["caffeinate", "-i", "-w", str(pid)],
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, start_new_session=True)
    (VM / "caffeinate.pid").write_text(str(awake.pid) + "\n")
    print("LOCAL_UBUNTU_20_04_AMD64_VM_STARTED")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "start"))
    action = parser.parse_args().action
    if os.uname().sysname != "Darwin":
        raise SystemExit("This launcher is for the local Mac only")
    {"prepare": prepare, "start": start}[action]()
