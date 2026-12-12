#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
tools=/opt/magicbox-native-build
phase=${1:-status}

ensure_fast_work() {
    if test -f "$root/home/builder/.magicbox-fast-tmp"; then
        fast="$root/home/builder/openpli-oe-core/build/tmp"
        if mountpoint -q "$fast"; then
            test "$(findmnt -n -o SOURCE --target "$fast")" = /dev/nbd2
            volume_bytes=$(blockdev --getsize64 /dev/nbd2)
            case "$volume_bytes" in 12884901888|42949672960) ;; *) exit 1 ;; esac
            test "$(cat "$root/home/builder/.magicbox-fast-tmp")" = "$volume_bytes /dev/nbd2"
            test "$(blkid -s LABEL -o value /dev/nbd2)" = magicbox-tmp
        else
            bash "$tools/mount-fast-build-work.sh"
        fi
    fi
}
test "$(readlink -m "$root")" = /mnt/magicbox-build
test ! -L "$root"
if test "$phase" = mount; then
    if mountpoint -q "$root"; then
        ensure_fast_work
        echo 'Task build disk is already mounted'
        exit 0
    fi
    mkdir -p "$tools" "$root"
    test -z "$(find "$root" -mindepth 1 -maxdepth 1 -print -quit)"
    if ! command -v nbd-client >/dev/null && ! test -x "$tools/nbd/sbin/nbd-client"; then
        cd "$tools"
        apt-get download nbd-client
        for package in nbd-client_*.deb; do dpkg-deb -x "$package" "$tools/nbd"; done
    fi
    client=$(command -v nbd-client || echo "$tools/nbd/sbin/nbd-client")
    ldd "$client"
    modprobe nbd max_part=16 nbds_max=4
    device=/dev/nbd3
    test "$(blockdev --getsize64 "$device")" = 0
    "$client" -N magicbox -timeout 600 127.0.0.1 "${MAGICBOX_NBD_PORT:-22026}" "$device"
    udevadm settle
    for count in $(seq 1 30); do test -b "${device}p1" && break; sleep 1; done
    test "$(blkid -s TYPE -o value "${device}p1")" = ext4
    mount -o nodev,nosuid "${device}p1" "$root"
    echo "$device" > "$tools/device"
    test -f "$root/home/builder/vm-setup-build.sh"
    mkdir -p "$root/proc" "$root/sys" "$root/dev" "$root/run"
    mount -t proc -o hidepid=2 proc "$root/proc"
    mount -t sysfs -o ro,nosuid,nodev,noexec sysfs "$root/sys"
    mount -t tmpfs -o nosuid,mode=0755 tmpfs "$root/dev"
    for spec in 'null 1 3' 'zero 1 5' 'random 1 8' 'urandom 1 9' 'tty 5 0' 'full 1 7'; do
        read -r name major minor <<<"$spec"
        mknod -m 0666 "$root/dev/$name" c "$major" "$minor"
    done
    mkdir -p "$root/dev/pts" "$root/dev/shm"
    mount -t devpts -o newinstance,ptmxmode=0666,mode=0620,gid=5 devpts "$root/dev/pts"
    mount -t tmpfs -o nosuid,nodev,mode=1777 tmpfs "$root/dev/shm"
    ln -s pts/ptmx "$root/dev/ptmx"
    ln -s /proc/self/fd "$root/dev/fd"
    ln -s /proc/self/fd/0 "$root/dev/stdin"
    ln -s /proc/self/fd/1 "$root/dev/stdout"
    ln -s /proc/self/fd/2 "$root/dev/stderr"
    mount -t tmpfs -o nosuid,nodev,mode=0755 tmpfs "$root/run"
    test ! -L "$root/etc"
    # Replace the guest resolver symlink itself; never follow it into host /run.
    test ! -L "$root/etc/resolv.conf" || unlink "$root/etc/resolv.conf"
    cp -L /etc/resolv.conf "$root/etc/resolv.conf"
    printf '#!/bin/sh\nexit 101\n' > "$root/usr/sbin/policy-rc.d"
    chmod 0755 "$root/usr/sbin/policy-rc.d"
    ensure_fast_work
    df -h "$root"
elif test "$phase" = start; then
    mountpoint -q "$root"
    test -f "$root/home/builder/magicbox-layer.tar.gz"
    cat > "$tools/execute.sh" <<'EOF'
#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
chroot "$root" /usr/bin/env DEBIAN_FRONTEND=noninteractive /bin/bash -lc 'dpkg --configure -a; apt-get install -y --no-install-recommends build-essential gawk wget git diffstat unzip texinfo chrpath cpio python3 python3-distutils python3-setuptools python3-pexpect python3-git python3-jinja2 xz-utils debianutils iputils-ping file locales gettext rsync bison flex swig subversion openjdk-11-jre-headless socat; locale-gen en_US.UTF-8'
chroot "$root" /usr/sbin/runuser -u builder -- /bin/bash -c 'mkdir -p /home/builder/magicbox-source; tar --no-same-owner -xzf /home/builder/magicbox-layer.tar.gz -C /home/builder/magicbox-source; LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 MAGICBOX_DEPS_READY=1 bash /home/builder/vm-setup-build.sh'
EOF
    chmod 0700 "$tools/execute.sh"
    systemd-run --unit=magicbox-native-build --property=MemoryMax=3G --property=MemorySwapMax=512M --property=CPUQuota=300% --property=Nice=10 --property=IOWeight=50 "$tools/execute.sh"
else
    systemctl show magicbox-native-build -p ActiveState -p SubState -p Result -p ExecMainStatus
    journalctl -u magicbox-native-build -n 12 --no-pager
fi
