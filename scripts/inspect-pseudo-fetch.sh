#!/bin/bash
set -euo pipefail
root=/mnt/magicbox-build
mountpoint -q "$root"
systemctl show magicbox-native-build -p ActiveState -p MainPID -p CPUUsageNSec -p ControlGroup
for file in "$root"/home/builder/openpli-oe-core/build/tmp/work/x86_64-linux/pseudo-native/*/temp/log.do_fetch; do
    if test -f "$file"; then tail -n 45 "$file"; fi
done
group=$(systemctl show magicbox-native-build -p ControlGroup --value)
test "$group" = /system.slice/magicbox-native-build.service
if test -r "/sys/fs/cgroup$group/cgroup.procs"; then
    while read -r process; do
        if test -r "/proc/$process/comm"; then
            name=$(cat "/proc/$process/comm")
            case "$name" in git*|timeout|wget|curl)
                printf '%s ' "$process"
                tr '\0' ' ' <"/proc/$process/cmdline"
                printf '\n'
            esac
        fi
    done <"/sys/fs/cgroup$group/cgroup.procs"
fi
for url in https://git.yoctoproject.org/pseudo https://github.com/yoctoproject/pseudo.git; do
    printf 'READ_ONLY_REMOTE_PROBE %s\n' "$url"
    chroot "$root" /usr/sbin/runuser -u builder -- timeout 25 git -c credential.helper= -c core.askpass=/bin/false ls-remote "$url" refs/heads/oe-core || true
done
