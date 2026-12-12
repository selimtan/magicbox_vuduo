SUMMARY = "Magic Box native WHDLoad runtime for Amiga"
LICENSE = "GPLv2"
LIC_FILES_CHKSUM = "file://COPYING;md5=0636e73ff0215e8d672dc4c32c317bb3"
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox12"

PUAE_REVISION = "80a612b323d55d68fac818a5e147606585ea942a"
A500_REVISION = "49c7d1bf88fb75ed13da598d835ebf90e3e4f116"
A500_SOURCE = "${WORKDIR}/sf2000-uae-amiga-emulator-${A500_REVISION}"
A500_CHIPSET = "audio blitter custom drawing"
SRC_URI = "https://codeload.github.com/libretro/libretro-uae/tar.gz/${PUAE_REVISION};downloadfilename=magicbox-puae-${PUAE_REVISION}.tar.gz;name=puae \
    https://codeload.github.com/angree/sf2000-uae-amiga-emulator/tar.gz/${A500_REVISION};downloadfilename=magicbox-amiga-${A500_REVISION}.tar.gz;name=a500 \
    file://frontend.cpp file://quickstart.h file://audioclock.h file://magicbox_audioclock.h \
    file://libretro.h file://gameprotocol.h file://presentprotocol.h file://gamepad.h file://gamepaddetect.h \
    file://core-video.h file://magicbox_async_display.h file://magicbox_direct_display.h \
    file://magicbox_resample.h file://magicbox_schedule.h \
    file://amiga-prepared-runtime.patch;apply=no \
    file://amiga-native.patch;apply=no file://amiga-prepared-banks.patch;apply=no file://amiga-batman-famec.gcda \
    ${@' '.join('file://amiga-batman-%s.gcda' % unit for unit in d.getVar('A500_CHIPSET').split())} \
"
SRC_URI[puae.sha256sum] = "3654f6f04d8a84bf37915632f7e74093a877df904f47bccf6edbe438d0327b2d"
SRC_URI[a500.sha256sum] = "e3d07c5ce36823e47ebd49682a22f867a43395c5cba75bca01eef64eada5aa43"
S = "${WORKDIR}/libretro-uae-${PUAE_REVISION}"
B = "${S}"
DEPENDS = "openssl zlib magicbox-amiga"
RDEPENDS_${PN} = "alsa-lib magicbox-present magicbox-gamepads"

do_configure() {
    # The libretro input mapper exposes no more than four Amiga ports.
    sed -i 's/^#define MAX_INPUT_DEVICES 16$/#define MAX_INPUT_DEVICES 4/' sources/src/include/options.h
    grep -qx '#define MAX_INPUT_DEVICES 4' sources/src/include/options.h
}

patch_prepared_a500() {
    patch --fuzz=0 -d ${A500_SOURCE} -p1 < ${WORKDIR}/amiga-native.patch
    patch --fuzz=0 -d ${A500_SOURCE} -p1 < ${WORKDIR}/amiga-prepared-banks.patch
}

python do_patch_append() {
    bb.build.exec_func('patch_prepared_a500', d)
}

do_compile() {
    oe_runmake platform=unix PLATFLAGS=-DUAE_MINI CC="${CC}" CXX="${CXX}"
    test "$(${CXX} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the Batman Returns CPU profile for this compiler"
    # The tuned objects are private to the prepared Batman runner's archive.
    install -m 0644 ${WORKDIR}/amiga-batman-famec.gcda ${A500_SOURCE}/src/m68k/fame/famec.gcda
    set -- src/m68k/fame/famec.o
    for unit in ${A500_CHIPSET}; do
        install -m 0644 ${WORKDIR}/amiga-batman-$unit.gcda ${A500_SOURCE}/src/$unit.gcda
        set -- "$@" "src/$unit.o"
    done
    (cd ${A500_SOURCE} && rm -f "$@")
    a500_cxx="${CXX} -mno-shared -fno-pic -fno-PIE -mplt -DNO_MAIN_IN_MAIN_C -DNO_THREADS -DFAME_GOTOS -include ${A500_SOURCE}/magicbox-port.h"
    oe_runmake -C ${A500_SOURCE} -f Makefile.libretro platform=unix STATIC_LINKING=1 \
        CXX="$a500_cxx -fprofile-use -Werror=missing-profile -Werror=coverage-mismatch" \
        "$@"
    oe_runmake -C ${A500_SOURCE} -f Makefile.libretro platform=unix STATIC_LINKING=1 \
        CXX="$a500_cxx" src/retrogfx.o libretro/core/libretro-core.o
    cp ${STAGING_LIBDIR}/libmagicbox-amiga.a ${B}/libmagicbox-amiga-prepared.a
    (cd ${A500_SOURCE} && ${AR} r ${B}/libmagicbox-amiga-prepared.a "$@" \
        src/retrogfx.o libretro/core/libretro-core.o)
    install -d ${B}/magicbox-runner
    install -m 0644 ${WORKDIR}/frontend.cpp ${WORKDIR}/magicbox_async_display.h ${B}/magicbox-runner/
    patch --fuzz=0 -d ${B}/magicbox-runner -p1 < ${WORKDIR}/amiga-prepared-runtime.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread \
        -DMAGICBOX_AMIGA_WHDLOAD -I${WORKDIR} ${B}/magicbox-runner/frontend.cpp -ldl -lcrypto -lz \
        -o magicbox-game-amiga-whdload
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_STATIC_AMIGA -O3 -std=gnu++17 -pthread -I${WORKDIR} ${B}/magicbox-runner/frontend.cpp \
        ${B}/libmagicbox-amiga-prepared.a -ldl -lcrypto -lz -o magicbox-game-amiga-prepared
}

do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 magicbox-game-amiga-whdload magicbox-game-amiga-prepared puae2021_libretro.so ${D}${libdir}/magicbox/games/
}

FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-amiga-whdload ${libdir}/magicbox/games/magicbox-game-amiga-prepared ${libdir}/magicbox/games/puae2021_libretro.so"
