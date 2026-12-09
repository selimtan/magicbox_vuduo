SUMMARY = "Magic Box native FBA game engine with lossless VSync presentation"
LICENSE = "FBAlpha"
S = "${WORKDIR}/git"
B = "${S}"
PR = "r0.magicbox9"
COMPATIBLE_MACHINE = "vuduo"
PARALLEL_MAKE = "-j 1"
FBA_ASYNC_HEADER ?= "magicbox_async_display.h"
FILESEXTRAPATHS_prepend := "${THISDIR}/files:"
RDEPENDS_${PN} += "alsa-lib kernel-module-magicbox-present"
SRC_URI_append = " file://${FBA_CORE}-optimized.patch file://${FBA_CORE}-frontend.cpp \
    file://libretro.h file://core-video.h file://gameprotocol.h file://presentprotocol.h \
    file://magicbox_async_display.h file://magicbox_direct_display.h \
    file://magicbox_audioclock.h file://magicbox_resample.h file://magicbox_schedule.h file://gamepad.h file://gamepaddetect.h file://arcade-buttons.h"
do_compile() {
    install -m 0644 ${WORKDIR}/${FBA_CORE}-frontend.cpp ${S}/native-frontend.cpp
    for header in libretro.h core-video.h gameprotocol.h presentprotocol.h magicbox_direct_display.h magicbox_audioclock.h magicbox_resample.h magicbox_schedule.h gamepad.h gamepaddetect.h arcade-buttons.h; do
        install -m 0644 ${WORKDIR}/$header ${S}/$header
    done
    install -m 0644 ${WORKDIR}/${FBA_ASYNC_HEADER} ${S}/magicbox_async_display.h
    cpu_flags=""
    if [ "${FBA_CORE}" != cps2 ]; then
        cpu_flags="-DBUILD_C68K -I${S}/src/cpu/c68k"
    fi
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} $cpu_flags -O3 -flto -fno-pic -mno-shared -std=gnu++17 -pthread -c native-frontend.cpp -o native-frontend.o
    oe_runmake -f makefile.libretro platform=unix EMU_C68K=1 \
        fpic="-fno-pic -mno-shared" SHARED="-no-pie" \
        CC="${CC} $cpu_flags" CXX="${CXX} $cpu_flags -std=gnu++11 -fpermissive" \
        AR="${TARGET_PREFIX}gcc-ar" LDFLAGS="${LDFLAGS} -O3 -flto=1 -fno-pic -mno-shared -ldl -pthread"
}

do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 fbalpha2012_${FBA_CORE}_libretro.so ${D}${libdir}/magicbox/games/magicbox-game-${FBA_CORE}
}
FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-${FBA_CORE}"
