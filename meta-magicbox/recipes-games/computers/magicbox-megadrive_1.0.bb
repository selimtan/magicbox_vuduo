SUMMARY = "PicoDrive Mega Drive core and Magic Box native cartridge runner"
LICENSE = "PicoDrive & GPLv2+ & MIT & Unlicense & Zlib"
NO_GENERIC_LICENSE[PicoDrive] = "COPYING"
LIC_FILES_CHKSUM = "file://COPYING;md5=4613340462793d879916d43aa44d4236 \
    file://${WORKDIR}/COPYING;md5=eb723b61539feef013de476e68b5c50a \
    file://${WORKDIR}/emu2413-${EMU2413_REV}/LICENSE;md5=70989f14879d253d6fbc4705c605202f \
    file://${WORKDIR}/dr_libs-${DR_LIBS_REV}/LICENSE;md5=e72738c34d7259ee6cf57771ec5e9dec \
    file://zlib/README;md5=dbe6a74f09223d96e81d13a117e45e0e"
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox12"
PARALLEL_MAKE = "-j 1"
DEPENDS = "openssl zlib"
RDEPENDS_${PN} += "alsa-lib magicbox-present magicbox-gamepads"

PICODRIVE_REV = "26ecb2b6358fefba24e3d68b9eb2efba7f10d5ee"
EMU2413_REV = "a2dfc20ff507e4fd075cd325620bcea655e2c1f7"
DR_LIBS_REV = "dd762b861ecadf5ddd5fb03e9ca1db6707b54fbb"
LIBPICOFE_REV = "c3031dbfda557f7058756583b329b59ea92a72dc"

SRC_URI = "https://codeload.github.com/notaz/picodrive/tar.gz/${PICODRIVE_REV};downloadfilename=picodrive-${PICODRIVE_REV}.tar.gz;name=picodrive \
    https://codeload.github.com/digital-sound-antiques/emu2413/tar.gz/${EMU2413_REV};downloadfilename=emu2413-${EMU2413_REV}.tar.gz;name=emu2413 \
    https://codeload.github.com/mackron/dr_libs/tar.gz/${DR_LIBS_REV};downloadfilename=dr_libs-${DR_LIBS_REV}.tar.gz;name=drlibs \
    https://codeload.github.com/irixxxx/libpicofe/tar.gz/${LIBPICOFE_REV};downloadfilename=libpicofe-${LIBPICOFE_REV}.tar.gz;name=libpicofe \
    file://megadrive-frontend.patch;apply=no file://megadrive-indexed.patch;apply=no \
    file://megadrive-frame-core.patch;apply=no file://megadrive-frame-frontend.patch;apply=no \
    file://megadrive-pete-pgo.tar.gz file://megadrive-skidmarks-pgo.tar.gz \
    file://megadrive-frame-lease.h file://megadrive-launch.cpp file://frontend.cpp file://COPYING \
    file://quickstart.h file://audioclock.h file://magicbox_audioclock.h file://libretro.h \
    file://gameprotocol.h file://presentprotocol.h file://gamepad.h file://gamepaddetect.h \
    file://core-video.h file://magicbox_async_display.h file://magicbox_direct_display.h \
    file://magicbox_resample.h file://magicbox_schedule.h"
SRC_URI[picodrive.sha256sum] = "ff6c2aca4c4e276ed9ac0866d4d1f828418587171ddbfa782ea9e1c327fb59f4"
SRC_URI[emu2413.sha256sum] = "bd816079cfbf13c56a260c095d6b8e260c2f877e5b13f50d4e570b96e8b92830"
SRC_URI[drlibs.sha256sum] = "8f0be8a4aa27cd4ddaba41acbb845b1641964f2cc2f5a5f7b4b72f73368c1c12"
SRC_URI[libpicofe.sha256sum] = "f9035150f99682bb2e3e876fb01284c375f1bd04c5cf9f4b52c3fcad076785ff"
S = "${WORKDIR}/picodrive-${PICODRIVE_REV}"
B = "${S}"
PACED_SOURCE = "${WORKDIR}/megadrive-paced-source"

LEASE_SOURCE = "${WORKDIR}/megadrive-frame-source"

PETE_SOURCE = "${WORKDIR}/megadrive-pete-source"
PETE_PROFILE = "${WORKDIR}/megadrive-pete-counters"
SKIDMARKS_SOURCE = "${WORKDIR}/megadrive-skidmarks-source"
SKIDMARKS_PROFILE = "${WORKDIR}/megadrive-skidmarks-counters"

do_configure[cleandirs] = "${PACED_SOURCE} ${LEASE_SOURCE} ${PETE_SOURCE} ${PETE_PROFILE} ${SKIDMARKS_SOURCE} ${SKIDMARKS_PROFILE}"
do_configure() {
    cp -a "${WORKDIR}/emu2413-${EMU2413_REV}/." pico/sound/emu2413/
    cp -a "${WORKDIR}/dr_libs-${DR_LIBS_REV}/." platform/common/dr_libs/
    cp -a "${WORKDIR}/libpicofe-${LIBPICOFE_REV}/." platform/libpicofe/
    cp -a "${S}/." "${PACED_SOURCE}/"
    patch --fuzz=0 -d "${PACED_SOURCE}" -p1 < "${WORKDIR}/megadrive-indexed.patch"
    cp -a "${PACED_SOURCE}/." "${LEASE_SOURCE}/"
    patch --fuzz=0 -d "${LEASE_SOURCE}" -p1 < "${WORKDIR}/megadrive-frame-core.patch"
    for game in pete skidmarks; do
        source="${WORKDIR}/megadrive-$game-source"
        profiles="${WORKDIR}/megadrive-$game-counters"
        cp -a "${LEASE_SOURCE}/." "$source/"
        sed -i 's/-DFAMEC_NO_GOTOS//g' "$source/Makefile.libretro"
        sed -i '/^#define FAMEC_NO_GOTOS$/d' "$source/cpu/fame/famec.c"
        profile_prefix=$(printf '%s' "$source" | tr '/' '#')
        for counter in "${WORKDIR}/megadrive-$game-pgo/"*.gcda; do
            cp "$counter" "$profiles/$profile_prefix#$(basename "$counter")"
        done
    done
}

do_compile() {
    install -d "${B}/magicbox-host"
    install -m 0644 "${WORKDIR}/frontend.cpp" "${B}/magicbox-host/"
    patch --fuzz=0 -d "${B}/magicbox-host" -p1 < "${WORKDIR}/megadrive-frontend.patch"
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE \
        -I"${WORKDIR}" "${B}/magicbox-host/frontend.cpp" -ldl -o magicbox-game-megadrive-default
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE -DMAGICBOX_MEGADRIVE_PACED \
        -I"${WORKDIR}" "${B}/magicbox-host/frontend.cpp" -ldl -o magicbox-game-megadrive-paced
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE -DMAGICBOX_MEGADRIVE_FLOOR \
        -I"${WORKDIR}" "${B}/magicbox-host/frontend.cpp" -ldl -o magicbox-game-megadrive-floor
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE -DMAGICBOX_MEGADRIVE_FLOOR -DMAGICBOX_MEGADRIVE_PACED \
        -I"${WORKDIR}" "${B}/magicbox-host/frontend.cpp" -ldl -o magicbox-game-megadrive-floor-indexed
    install -d "${B}/magicbox-host-frame"
    install -m 0644 "${B}/magicbox-host/frontend.cpp" "${WORKDIR}/magicbox_async_display.h" "${B}/magicbox-host-frame/"
    patch --fuzz=0 -d "${B}/magicbox-host-frame" -p1 < "${WORKDIR}/megadrive-frame-frontend.patch"
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE -DMAGICBOX_MEGADRIVE_FLOOR \
        -I"${WORKDIR}" "${B}/magicbox-host-frame/frontend.cpp" -ldl -o magicbox-game-megadrive-lease
    install -d "${B}/magicbox-host-frame-pcm22"
    cp "${B}/magicbox-host-frame/magicbox_async_display.h" "${B}/magicbox-host-frame-pcm22/"
    sed -e 's/variables\["picodrive_sound_rate"\] = "32000";/variables["picodrive_sound_rate"] = "22050";/' \
        -e 's/const double playbackFps = 52.0;/const double playbackFps = 51.0;/' \
        "${B}/magicbox-host-frame/frontend.cpp" > "${B}/magicbox-host-frame-pcm22/frontend.cpp"
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_MEGADRIVE -DMAGICBOX_MEGADRIVE_FLOOR \
        -I"${WORKDIR}" "${B}/magicbox-host-frame-pcm22/frontend.cpp" -ldl -o magicbox-game-megadrive-lease-pcm22
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O2 -std=gnu++17 \
        -I"${WORKDIR}" "${WORKDIR}/megadrive-launch.cpp" -lcrypto -o magicbox-game-megadrive
    export LDFLAGS="${LDFLAGS} -flto=1"
    oe_runmake -f Makefile.libretro platform=unix ARCH=mipsel CC="${CC}" AR="${AR}" \
        GIT_REVISION=-26ecb2b use_libchdr=0 use_sh2drc=0 TARGET=picodrive_libretro.so
    (
        export CFLAGS="${CFLAGS} -fipa-pta -fipa-ra -fno-unroll-loops -finline-limit=42"
        oe_runmake -C "${PACED_SOURCE}" -f Makefile.libretro platform=unix ARCH=mipsel CC="${CC}" AR="${AR}" \
            GIT_REVISION=-26ecb2b use_libchdr=0 use_sh2drc=0 TARGET=picodrive-paced_libretro.so
        export CFLAGS="${CFLAGS} -I${WORKDIR}"
        oe_runmake -C "${LEASE_SOURCE}" -f Makefile.libretro platform=unix ARCH=mipsel CC="${CC}" AR="${AR}" \
            GIT_REVISION=-26ecb2b use_libchdr=0 use_sh2drc=0 TARGET=picodrive-frame-lease_libretro.so
    )
    test "$(${CC} -dumpfullversion)" = 10.3.0 || bbfatal "Mega Drive PGO counters require GCC 10.3.0"
    for game in pete skidmarks; do
        (
            profile_flags="-fprofile-use=${WORKDIR}/megadrive-$game-counters -fprofile-correction"
            export CFLAGS="${CFLAGS} -I${WORKDIR} $profile_flags"
            export LDFLAGS="${LDFLAGS} $profile_flags"
            oe_runmake -C "${WORKDIR}/megadrive-$game-source" -f Makefile.libretro platform=unix ARCH=mipsel CC="${CC}" AR="${AR}" \
                GIT_REVISION=-26ecb2b use_libchdr=0 use_sh2drc=0 TARGET="picodrive-$game"_libretro.so
        )
    done
}

do_install() {
    install -d "${D}${libdir}/magicbox/games"
    install -m 0755 magicbox-game-megadrive "${D}${libdir}/magicbox/games/"
    install -m 0755 magicbox-game-megadrive-default magicbox-game-megadrive-paced \
        magicbox-game-megadrive-floor magicbox-game-megadrive-floor-indexed \
        magicbox-game-megadrive-lease magicbox-game-megadrive-lease-pcm22 "${D}${libdir}/magicbox/games/"
    install -m 0755 picodrive_libretro.so "${D}${libdir}/magicbox/games/megadrive_libretro.so"
    install -m 0755 "${PACED_SOURCE}/picodrive-paced_libretro.so" "${D}${libdir}/magicbox/games/megadrive-paced_libretro.so"
    install -m 0755 "${LEASE_SOURCE}/picodrive-frame-lease_libretro.so" "${D}${libdir}/magicbox/games/megadrive-frame-lease_libretro.so"
    install -m 0755 "${PETE_SOURCE}/picodrive-pete_libretro.so" "${D}${libdir}/magicbox/games/megadrive-pete_libretro.so"
    install -m 0755 "${SKIDMARKS_SOURCE}/picodrive-skidmarks_libretro.so" "${D}${libdir}/magicbox/games/megadrive-skidmarks_libretro.so"
}
FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-megadrive* ${libdir}/magicbox/games/megadrive*_libretro.so"
