#!/bin/bash
# Generate Autotools from the readable snapshot in a disposable Linux directory.
set -euo pipefail
test "$(uname -s)" = Linux
source_root=${MAGICBOX_SOURCE_ROOT:-$(cd "$(dirname "$0")/.." && pwd)/enigma2}
temporary=$(mktemp -d /tmp/magicbox-autotools.XXXXXXXX)
trap 'rm -rf -- "$temporary"' EXIT
cp -a "$source_root/." "$temporary/"
cd "$temporary"
autoreconf -fi
echo 'PASS native snapshot Autotools generation (MIPS build still required)'
