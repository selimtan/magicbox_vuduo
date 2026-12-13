#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
umask 077

if [[ $# != 4 ]]; then
    echo "Usage: $0 UPSTREAM_CHECKOUT GAMES_SDK PRIVATE_ROM_DIRECTORY PRIVATE_OUTPUT_DIRECTORY" >&2
    exit 2
fi
adapter=$(cd "$(dirname "$0")" && pwd)
upstream=$(cd "$1" && pwd)
sdk=$(cd "$2" && pwd)
roms=$(cd "$3" && pwd)
mkdir -p "$4"
output=$(cd "$4" && pwd)
revision=504e19bed6947e63bf13ea407357bd689179c632
if [[ $(git -C "$upstream" rev-parse HEAD) != "$revision" ]]; then
    echo "Expected cps2recomp $revision" >&2
    exit 1
fi
if ! git -C "$upstream" apply --reverse --check "$adapter/upstream.patch" 2>/dev/null; then
    git -C "$upstream" apply "$adapter/upstream.patch"
fi

sysroot="$sdk/recipe-sysroot"
tool="$sdk/recipe-sysroot-native/usr/bin/mipsel-oe-linux/mipsel-oe-linux"
flags=(--sysroot="$sysroot" -march=mips32 -mabi=32 -mhard-float -EL)

cd "$upstream"
for game in sf2 gigawing; do
    work="$upstream/work/$game"
    mkdir -p "$work/gen"
    python3 tools/gamecfg.py --header "$work/gen/game_info.h" "$game"
    "$tool-g++" "${flags[@]}" -std=c++17 -O2 -I. -I"$work/gen" "$adapter/dump-program.cpp" \
        machine/romset.cpp machine/cps2crypt.cpp machine/kabuki.cpp -lz -o "$work/dump-program"
    qemu-mipsel -L "$sysroot" "$work/dump-program" "$roms/$game.zip" "$work/program.bin"
    make --no-print-directory gen GAME="$game"
    make -C "$adapter" -j "${MAGICBOX_RECOMPILE_JOBS:-8}" GAME="$game" UPSTREAM="$upstream" \
        OUT="$output/build/$game" CXX="$tool-g++ ${flags[*]}"
    name="magicbox-game-recompile-$game"
    "$tool-strip" --strip-unneeded -o "$output/$name" "$output/build/$game/launch"
    "$tool-strip" --strip-unneeded -o "$output/$name.elf" "$output/build/$game/$name"
    gzip -n -9 -c "$output/$name.elf" > "$output/$name.gz"
done
