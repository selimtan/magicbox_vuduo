#!/bin/bash
set -euo pipefail
root=/mnt/h/vuduo/magicbox-os
vm=$root/build-vm
mkdir -p "$vm"
chmod 700 "$vm"
if ! test -e "$vm/builder_ed25519"; then
    ssh-keygen -q -t ed25519 -N '' -C magicbox-build-only -f "$vm/builder_ed25519"
fi
python3 - "$vm" <<'PY'
import pathlib, sys
vm = pathlib.Path(sys.argv[1])
key = (vm/'builder_ed25519.pub').read_text().strip()
(vm/'user-data').write_text('''#cloud-config
users:
  - name: builder
    groups: [sudo]
    shell: /bin/bash
    sudo: ALL=(ALL) NOPASSWD:ALL
    lock_passwd: true
    ssh_authorized_keys:
      - '''+key+'''
ssh_pwauth: false
disable_root: true
hostname: magicbox-build
manage_etc_hosts: true
locale: en_US.UTF-8
timezone: UTC
''')
(vm/'meta-data').write_text('instance-id: magicbox-native-20261103\nlocal-hostname: magicbox-build\n')
PY
genisoimage -quiet -output "$vm/seed.iso" -volid cidata -joliet -rock "$vm/user-data" "$vm/meta-data"
qemu-img info "$root/downloads/ubuntu-20.04-minimal-cloudimg-amd64.img"
if ! test -e "$vm/system.qcow2"; then
    qemu-img create -f qcow2 -F qcow2 -b "$root/downloads/ubuntu-20.04-minimal-cloudimg-amd64.img" "$vm/system.qcow2" 140G
fi
echo 'Magic Box build VM prepared. SSH key is build-only and excluded from releases.'
