#!/bin/bash
set -euo pipefail
systemctl status magicbox-native-build --no-pager -l || true
for file in /mnt/magicbox-build/home/builder/openpli-oe-core/build/tmp/work/x86_64-linux/gnu-config-native/*/temp/log.do_fetch; do
    if test -f "$file"; then tail -n 80 "$file"; fi
done
timeout 25 git -c credential.helper= -c core.askpass=/bin/false ls-remote https://git.savannah.gnu.org/git/config.git HEAD || true
