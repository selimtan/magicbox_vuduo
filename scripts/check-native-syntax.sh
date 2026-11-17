#!/bin/bash
# Host header checking only; target firmware builds run in Ubuntu 20.04 x86_64.
set -euo pipefail
test "$(uname -s)" = Linux
root=${MAGICBOX_SOURCE_ROOT:-$(cd "$(dirname "$0")/.." && pwd)/enigma2}
dependencies=${MAGICBOX_LIBDVBSI_SOURCE:-/tmp/libdvbsi}
test "$(git -C "$dependencies" rev-parse HEAD)" = f3c40ea6daa94a3bfeeee1ef9381c68629a68b81
read -r -a python_flags <<<"$(python3-config --includes)"
read -r -a flags <<<"$(pkg-config --cflags sigc++-3.0 freetype2 fribidi glib-2.0 libpng json-c libcurl libxml-2.0)"
sources=("$root/main/enigma.cpp" "$root/lib/base/ebase.cpp" "$root/lib/base/estring.cpp" "$root/lib/python/python.cpp" "$root/lib/dvb/dvb.cpp" "$root/lib/dvb/db.cpp" "$root/lib/dvb_ci/dvbci.cpp" "$root/lib/mmi/mmi_ui.cpp" "$root/lib/dvb/magicboxtkgs.cpp" "$root/lib/gui/emagicbox.cpp" "$root/lib/gui/emagicboxframe.cpp" "$root/lib/gui/emagicboxpanel.cpp" "$root/lib/gui/emagicboximages.cpp" "$root"/lib/magicbox/*.cpp)
g++ -std=gnu++17 -fno-rtti -fexceptions -fsyntax-only -Wall -Wextra -Werror \
    -Wno-unused-parameter -Wno-deprecated-declarations -Wno-ignored-qualifiers -DBOXTYPE='"vuduo"' \
    -I"$root" -I"$root/include" -I"$dependencies/include" \
    "${python_flags[@]}" "${flags[@]}" -include Python.h "${sources[@]}"
echo 'PASS native application and core header integration (Linux host; MIPS build still required)'
