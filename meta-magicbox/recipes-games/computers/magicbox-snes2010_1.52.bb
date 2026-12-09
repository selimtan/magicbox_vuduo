SUMMARY = "Snes9x 2010 compatibility core for Magic Box"
LICENSE = "Snes9x"
LIC_FILES_CHKSUM = "file://LICENSE.txt;md5=82f2245ecff2ebb94c72bbce5002e25c"
NO_GENERIC_LICENSE[Snes9x] = "LICENSE.txt"
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox1"

SRC_URI = "https://codeload.github.com/libretro/snes9x2010/tar.gz/82904a95e9bab2c3e63395e4b9ece8fdca8b785d;downloadfilename=magicbox-snes2010-82904a95e9bab2c3e63395e4b9ece8fdca8b785d.tar.gz"
SRC_URI[sha256sum] = "bf41252ffe1cada7d83134da78ce3ed35729da5d266bf9f891ab423992dd2c00"
S = "${WORKDIR}/snes9x2010-82904a95e9bab2c3e63395e4b9ece8fdca8b785d"
B = "${S}"

do_compile() {
    oe_runmake -f Makefile.libretro platform=unix CC="${CC}" CXX="${CXX}" GIT_VERSION=-82904a9
}

do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 snes9x2010_libretro.so ${D}${libdir}/magicbox/games/snes2010_libretro.so
}

FILES_${PN} = "${libdir}/magicbox/games/snes2010_libretro.so"
