SUMMARY = "Magic Box native arcade frontend"
LICENSE = "GPLv2+"
PR = "r0.magicbox13"
LIC_FILES_CHKSUM = "file://COPYING;md5=eb723b61539feef013de476e68b5c50a"
SRC_URI = "file://gamecatalog.h file://frontend.cpp file://libretro.h file://indexed.h file://core-video.h file://gameprotocol.h file://Makefile file://COPYING"
S = "${WORKDIR}"
B = "${S}"
RDEPENDS_${PN} += "magicbox-computers alsa-lib magicbox-fba-cps1 magicbox-fba-cps2 magicbox-fba-cps3 magicbox-fba-neogeo magicbox-fba-sega magicbox-fba-atari magicbox-present magicbox-gamepads magicbox-megadrive"
do_compile() {
    oe_runmake GAME_PROTOCOL=gameprotocol.h CPPFLAGS="${CPPFLAGS} -I${S}" CXX="${CXX}" CXXFLAGS="${CXXFLAGS} -std=gnu++17 -O2 -Wall -Wextra -pthread" LDFLAGS="${LDFLAGS}"
}
do_install() {
    install -d ${D}${bindir}
    install -m 0755 magicbox-game ${D}${bindir}/magicbox-game
}
