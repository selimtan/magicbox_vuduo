SUMMARY = "Built-in Magic Box c64 native emulator engine"
LICENSE = "GPLv2+"
PR = "r0.magicbox2"
COMPATIBLE_MACHINE = "vuduo"
SRC_URI = "https://codeload.github.com/libretro/frodo-libretro/tar.gz/891d20102a8894dd4fce73fb8bd2f623483fd05f;downloadfilename=magicbox-c64-891d20102a8894dd4fce73fb8bd2f623483fd05f.tar.gz file://c64-native.patch file://c64-pal-frame-start.patch"
SRC_URI[sha256sum] = "20a21462dad933b905d54ef3e98b37cf2a4f0a9d1f96423578bebf5dfa0f67b1"
LIC_FILES_CHKSUM = "file://COPYING;md5=0636e73ff0215e8d672dc4c32c317bb3"
S = "${WORKDIR}/frodo-libretro-891d20102a8894dd4fce73fb8bd2f623483fd05f"
B = "${S}"
PARALLEL_MAKE = "-j 2"
do_compile() {
    oe_runmake platform=unix NOLIBCO=1 \
        CC="${CC} -flto -fno-semantic-interposition -fPIC" \
        CXX="${CXX} -flto -fno-semantic-interposition -fPIC" \
        AR="${TARGET_PREFIX}gcc-ar" \
        LDFLAGS="${LDFLAGS} -flto=1 -fPIC -shared -Wl,--no-undefined -lm"
}
do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 frodo_libretro.so ${D}${libdir}/magicbox/games/c64_libretro.so
}
FILES_${PN} = "${libdir}/magicbox/games/c64_libretro.so"
