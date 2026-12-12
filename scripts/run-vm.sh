#!/bin/bash
set -euo pipefail
vm=/mnt/h/vuduo/magicbox-os/build-vm
exec qemu-system-x86_64 -name magicbox-build -machine q35 -accel tcg,thread=multi \
    -cpu max -smp 2 -m 2560 -display none -monitor none \
    -serial file:"$vm/console.log" \
    -drive file="$vm/system.qcow2",format=qcow2,if=virtio \
    -drive file="$vm/seed.iso",format=raw,if=virtio,readonly=on \
    -netdev user,id=network,hostfwd=tcp:127.0.0.1:22022-:22 \
    -device virtio-net-pci,netdev=network \
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
    -virtfs local,path=/mnt/h/vuduo/magicbox-os,mount_tag=magicbox_source,security_model=none,id=source,readonly=on
