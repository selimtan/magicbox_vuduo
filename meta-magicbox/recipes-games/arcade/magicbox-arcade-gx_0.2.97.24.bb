SUMMARY = "Magic Box arcade engines for Moonwalker and Teenage Mutant Ninja Turtles"
LICENSE = "FBAlpha"
LIC_FILES_CHKSUM = "file://src/license.txt;md5=fb136c22aaaf9c6b9e72228ee036eac6"
NO_GENERIC_LICENSE[FBAlpha] = "src/license.txt"
PR = "r0.magicbox1"
COMPATIBLE_MACHINE = "vuduo"
DEPENDS = "perl-native zlib"
RDEPENDS_${PN} += "alsa-lib kernel-module-magicbox-present"

FBA_REVISION = "0ce31536bef3162fe7e69ff5f555334ec4913cef"
FILESEXTRAPATHS_prepend := "${THISDIR}/../fba/files:"
SRC_URI = "https://codeload.github.com/libretro/fbalpha2012/tar.gz/${FBA_REVISION};downloadfilename=fbalpha2012-sega-${FBA_REVISION}.tar.gz \
    file://fbalpha-gx-runtime.patch file://fbalpha-gx-tmnt.patch;apply=no file://gx-native file://libretro.h"
SRC_URI[sha256sum] = "6825b86c65887fc92ba02c07059d8225113bcca7764dab84ce21da18954c33af"
S = "${WORKDIR}/fbalpha2012-${FBA_REVISION}/svn-current/trunk"
B = "${WORKDIR}/arcade-gx"

do_compile() {
    for game in mwalk tmnt; do
        install -d ${B}/$game
        cp -pR ${S}/. ${B}/$game/
        cd ${B}/$game
        if [ "$game" = tmnt ]; then
            patch --batch --fuzz=0 -p1 < ${WORKDIR}/fbalpha-gx-tmnt.patch
        fi
        for input in ${WORKDIR}/libretro.h ${WORKDIR}/gx-native/*.h ${WORKDIR}/gx-native/*.cpp \
                     ${WORKDIR}/gx-native/$game/*.h ${WORKDIR}/gx-native/$game/*.cpp; do
            install -m 0644 "$input" .
        done
        tar -xzf ${WORKDIR}/gx-native/arcade-gx-pgo.tar.gz
        oe_runmake -f ${WORKDIR}/gx-native/Makefile.arcade GAME="$game" \
            CC="${CC}" CXX="${CXX}" SYSROOT_FLAG=""
    done
}

do_install() {
    for game in mwalk tmnt; do
        install -Dm 0755 ${B}/$game/magicbox-game-$game ${D}${libdir}/magicbox/games/magicbox-game-$game
    done
}

FILES_${PN} = "${libdir}/magicbox/games/magicbox-game-mwalk ${libdir}/magicbox/games/magicbox-game-tmnt"
