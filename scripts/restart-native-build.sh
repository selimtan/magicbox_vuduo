#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
test "$(readlink -f "$root")" = /mnt/magicbox-build
state=$(systemctl show magicbox-native-build -p ActiveState --value)
test "$state" = failed || test "$state" = inactive
if ! chroot "$root" /bin/sh -c 'command -v msgfmt' >/dev/null; then
    chroot "$root" /usr/bin/env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends gettext
fi
if ! chroot "$root" perl -MProc::ProcessTable -e 1 >/dev/null 2>&1; then
    chroot "$root" /usr/bin/env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libproc-processtable-perl
fi
cat > /opt/magicbox-native-build/rebuild.sh <<'EOF'
#!/bin/bash
set -euo pipefail
chroot /mnt/magicbox-build /usr/sbin/runuser -u builder -- /bin/bash -c 'mkdir -p /home/builder/magicbox-source; tar --no-same-owner -xzf /home/builder/magicbox-layer.tar.gz -C /home/builder/magicbox-source; LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 MAGICBOX_DEPS_READY=1 bash /home/builder/vm-setup-build.sh'
EOF
chmod 0700 /opt/magicbox-native-build/rebuild.sh
systemctl reset-failed magicbox-native-build || true
systemd-run --unit=magicbox-native-build --property=MemoryMax=3G --property=MemorySwapMax=512M --property=CPUQuota=300% --property=Nice=10 --property=IOWeight=50 /opt/magicbox-native-build/rebuild.sh
