SUMMARY = "Built-in Magic Box amiga native emulator engine"
LICENSE = "GPLv2+"
PR = "r0.magicbox2"
COMPATIBLE_MACHINE = "vuduo"
SRC_URI = "https://codeload.github.com/angree/sf2000-uae-amiga-emulator/tar.gz/49c7d1bf88fb75ed13da598d835ebf90e3e4f116;downloadfilename=magicbox-amiga-49c7d1bf88fb75ed13da598d835ebf90e3e4f116.tar.gz file://amiga-native.patch file://amiga-famec.gcda"
SRC_URI[sha256sum] = "e3d07c5ce36823e47ebd49682a22f867a43395c5cba75bca01eef64eada5aa43"
LIC_FILES_CHKSUM = "file://LICENSE;md5=570a9b3749dd0463a1778803b12a6dce"
S = "${WORKDIR}/sf2000-uae-amiga-emulator-49c7d1bf88fb75ed13da598d835ebf90e3e4f116"
B = "${S}"
PARALLEL_MAKE = "-j 2"
DEPENDS += "zlib"
RDEPENDS_${PN} += "magicbox-amiga-firmware"
do_compile() {
    test "$(${CXX} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the Amiga CPU profile for this compiler"
    install -m 0644 ${WORKDIR}/amiga-famec.gcda ${S}/src/m68k/fame/famec.gcda
    oe_runmake -f Makefile.libretro platform=unix TARGET=libmagicbox-amiga.a STATIC_LINKING=1 AR="${AR}" \
        MAGICBOX_FAME_PROFILE="-fprofile-use -Werror=missing-profile -Werror=coverage-mismatch" \
        CC="${CC} -mno-shared -fno-pic -fno-PIE -mplt -DNO_MAIN_IN_MAIN_C -DNO_THREADS -DFAME_GOTOS -include ${S}/magicbox-port.h" \
        CXX="${CXX} -mno-shared -fno-pic -fno-PIE -mplt -DNO_MAIN_IN_MAIN_C -DNO_THREADS -DFAME_GOTOS -include ${S}/magicbox-port.h"
}
do_install() {
    install -d ${D}${libdir}
    install -m 0644 libmagicbox-amiga.a ${D}${libdir}/libmagicbox-amiga.a
}
# The archive is a build input, and is not installed on the receiver.
ALLOW_EMPTY_${PN} = "1"
FILES_${PN} = ""
FILES_${PN}-staticdev = "${libdir}/libmagicbox-amiga.a"
