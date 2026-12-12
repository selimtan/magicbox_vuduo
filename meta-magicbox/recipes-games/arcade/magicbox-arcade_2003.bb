SUMMARY = "Magic Box Arcade Classics launcher and Pac-Man/Wizard of Wor engine"
LICENSE = "MAME-0.78 & GPL-2.0-or-later"
LIC_FILES_CHKSUM = "file://LICENSE.md;md5=60e1e140c3210d8a8741631c9e77f091"
NO_GENERIC_LICENSE[MAME-0.78] = "LICENSE.md"
PR = "r0.magicbox3"
COMPATIBLE_MACHINE = "vuduo"
RDEPENDS_${PN} += "alsa-lib kernel-module-magicbox-present magicbox-arcade-gx"

MAME_REVISION = "cc209dad7fdb56bf66adde3f3cd93588a062d25c"
FILESEXTRAPATHS_prepend := "${THISDIR}/../fba/files:"
SRC_URI = "https://codeload.github.com/libretro/mame2003-plus-libretro/tar.gz/${MAME_REVISION};downloadfilename=mame2003-plus-${MAME_REVISION}.tar.gz \
    file://mame2003-plus-classic.patch file://arcade-dispatch.cpp file://atari-frontend.cpp \
    file://libretro.h file://core-video.h file://gameprotocol.h file://presentprotocol.h \
    file://magicbox_async_display.h file://magicbox_direct_display.h \
    file://magicbox_audioclock.h file://magicbox_resample.h file://magicbox_schedule.h \
    file://gamepad.h file://gamepaddetect.h"
SRC_URI[sha256sum] = "5265b282927a7718ee8aaf7f735149795abd498b41a87ab2d380cfbedd3e8a32"
S = "${WORKDIR}/mame2003-plus-libretro-${MAME_REVISION}"
B = "${S}"

do_compile() {
    oe_runmake MAGICBOX_CLASSIC_ARCADE=1 STATIC_LINKING=1 HAVE_THREADS=0 \
        TARGET=classic-arcade.a GIT_VERSION="${MAME_REVISION}" \
        CC="${CC}" AR="${AR}" fpic="-fno-pic -fno-PIE"
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} -O3 -std=gnu++17 -pthread \
        -mno-shared -mplt -fno-pic -fno-PIE -no-pie -DMAGICBOX_CLASSIC_ARCADE \
        -I${WORKDIR} ${WORKDIR}/atari-frontend.cpp classic-arcade.a \
        ${LDFLAGS} -Wl,--gc-sections -ldl -lm -o magicbox-game-mame
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -std=gnu++17 \
        ${WORKDIR}/arcade-dispatch.cpp -o magicbox-game-arcade
}

do_install() {
    install -Dm 0755 magicbox-game-arcade ${D}${libdir}/magicbox/games/magicbox-game-arcade
    install -Dm 0755 magicbox-game-mame ${D}${libdir}/magicbox/games/magicbox-game-mame
}

FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-arcade ${libdir}/magicbox/games/magicbox-game-mame"
