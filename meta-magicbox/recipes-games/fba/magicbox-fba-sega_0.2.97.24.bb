SUMMARY = "Built-in Magic Box Sega System 18 / Shadow Dancer engine"
LICENSE = "FBAlpha"
PR = "r0.magicbox11"
COMPATIBLE_MACHINE = "vuduo"
PARALLEL_MAKE = "-j 1"
FILESEXTRAPATHS_prepend := "${THISDIR}/files:"
DEPENDS += "zlib"
RDEPENDS_${PN} += "alsa-lib kernel-module-magicbox-present"
SRC_URI = "https://codeload.github.com/libretro/fbalpha2012/tar.gz/0ce31536bef3162fe7e69ff5f555334ec4913cef;downloadfilename=fbalpha2012-sega-0ce31536bef3162fe7e69ff5f555334ec4913cef.tar.gz \
    file://sega-optimized.patch file://sega-frontend.cpp file://Makefile.sega file://sega-c68k.gcda file://sega-cz80.gcda \
    file://libretro.h file://core-video.h file://gameprotocol.h file://presentprotocol.h \
    file://magicbox_async_display.h file://magicbox_direct_display.h \
    file://magicbox_resample.h file://magicbox_schedule.h file://gamepad.h file://gamepaddetect.h file://arcade-buttons.h file://fba2012-action-buttons.patch"
SRC_URI[sha256sum] = "6825b86c65887fc92ba02c07059d8225113bcca7764dab84ce21da18954c33af"
LIC_FILES_CHKSUM = "file://src/license.txt;md5=fb136c22aaaf9c6b9e72228ee036eac6"
S = "${WORKDIR}/fbalpha2012-0ce31536bef3162fe7e69ff5f555334ec4913cef/svn-current/trunk"
B = "${S}"
do_compile() {
    test "$(${CC} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the Sega CPU profiles for this compiler"
    install -m 0644 ${WORKDIR}/sega-c68k.gcda ${S}/src/cpu/c68k/c68k.gcda
    install -m 0644 ${WORKDIR}/sega-cz80.gcda ${S}/src/cpu/cz80/cz80.gcda
    install -m 0644 ${WORKDIR}/sega-frontend.cpp ${S}/native-frontend.cpp
    install -m 0644 ${WORKDIR}/Makefile.sega ${S}/Makefile.magicbox
    for header in libretro.h core-video.h gameprotocol.h presentprotocol.h magicbox_async_display.h magicbox_direct_display.h magicbox_resample.h magicbox_schedule.h gamepad.h gamepaddetect.h arcade-buttons.h; do
        install -m 0644 ${WORKDIR}/$header ${S}/$header
    done
    oe_runmake -f Makefile.magicbox CC="${CC}" CXX="${CXX}" CPPFLAGS="${CPPFLAGS}" \
        CFLAGS="${CFLAGS}" CXXFLAGS="${CXXFLAGS}" LDFLAGS="${LDFLAGS}"
}
do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 magicbox-game-sega ${D}${libdir}/magicbox/games/magicbox-game-sega
}
FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-sega"
