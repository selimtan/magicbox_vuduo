SUMMARY = "OpenBOR libretro engines for Magic Box OS"
HOMEPAGE = "https://github.com/zanac/openbor-6391-libretro"
PR = "r1.magicbox2"
LICENSE = "BSD-3-Clause & Zlib & Libpng & MIT & PD"
LIC_FILES_CHKSUM = "file://LICENSE;md5=0033c46534686d23c5f0d02bbe2f512d \
                    file://../lns-source/engine/LICENSE;md5=6484b5e971312f4712d909c5bc9ed23a"
COMPATIBLE_MACHINE = "vuduo"
SRC_URI = "git://github.com/zanac/openbor-6391-libretro.git;protocol=https;branch=main;name=core \
           git://github.com/gonzalomvp/openbor.git;protocol=https;branch=v6330-fflns;name=lns;destsuffix=lns-source \
           file://legacy-video-paths.patch file://sorx-pak-signature.patch file://disk-backed-startup-timeout.patch \
           file://weapon-list-capacity.patch \
           file://lns-libretro.patch;apply=no file://startup-cache.patch;apply=no"
SRCREV_core = "0492c549ddeedfa35c61d415af739220bb580b11"
SRCREV_lns = "4c8677c2a747b13dbf0e2f9162509ac14a138c9c"
SRCREV_FORMAT = "core_lns"
S = "${WORKDIR}/git"
B = "${S}"

do_compile() {
    # Link the sole engine directly. MIPS binutils 2.36 cannot localize the
    # combined relocatable object. The final export map still hides internals.
    sed -i 's@^ENGINE_OBJECTS += .*@ENGINE_OBJECTS += $$(ENGINE_$(1)_OBJECTS)@' Makefile
    lns="${WORKDIR}/lns-libretro"
    install -d "$lns"
    cp -a ${S}/. "$lns/"
    cp -a ${WORKDIR}/lns-source/engine/. "$lns/engines/6391/"
    patch --batch -d "$lns" -p1 < ${WORKDIR}/lns-libretro.patch
    sed -i '\@/source/openborscript/collision_entity\.c@d' "$lns/engines/6391/libretro/engine.mk"
    startup="${WORKDIR}/startup-cache-libretro"
    install -d "$startup"
    cp -a ${S}/. "$startup/"
    patch --batch -d "$startup" -p1 < ${WORKDIR}/startup-cache.patch
    oe_runmake -C "$lns" platform=unix ENGINES=6391 OBJDIR=obj/lns TARGET=openbor_lns_libretro.so CC="${CC} ${CPPFLAGS} ${CFLAGS}" OBJCOPY="${OBJCOPY}" LDFLAGS="${LDFLAGS}"
    oe_runmake -C "$startup" platform=unix ENGINES=6391 OBJDIR=obj/startup-cache TARGET=openbor_startup_cache_libretro.so CC="${CC} ${CPPFLAGS} ${CFLAGS}" OBJCOPY="${OBJCOPY}" LDFLAGS="${LDFLAGS}"
    oe_runmake platform=unix ENGINES=6391 OBJDIR=obj/6391 TARGET=openbor_libretro.so CC="${CC} ${CPPFLAGS} ${CFLAGS}" OBJCOPY="${OBJCOPY}" LDFLAGS="${LDFLAGS}"
    oe_runmake platform=unix ENGINES=3711 OBJDIR=obj/3711 TARGET=openbor_3711_libretro.so CC="${CC} ${CPPFLAGS} ${CFLAGS}" OBJCOPY="${OBJCOPY}" LDFLAGS="${LDFLAGS}"
    oe_runmake platform=unix ENGINES=8025_webm OBJDIR=obj/8025_webm TARGET=openbor_8025_webm_libretro.so CC="${CC} ${CPPFLAGS} ${CFLAGS}" OBJCOPY="${OBJCOPY}" LDFLAGS="${LDFLAGS}"
}

do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 openbor_libretro.so ${D}${libdir}/magicbox/games/openbor_libretro.so
    install -m 0755 openbor_3711_libretro.so ${D}${libdir}/magicbox/games/openbor_3711_libretro.so
    install -m 0755 openbor_8025_webm_libretro.so ${D}${libdir}/magicbox/games/openbor_8025_webm_libretro.so
    install -m 0755 ${WORKDIR}/lns-libretro/openbor_lns_libretro.so ${D}${libdir}/magicbox/games/openbor_lns_libretro.so
    install -m 0755 ${WORKDIR}/startup-cache-libretro/openbor_startup_cache_libretro.so ${D}${libdir}/magicbox/games/openbor_startup_cache_libretro.so
}

PACKAGES =+ "${PN}-startup-cache"
FILES_${PN}-startup-cache = "${libdir}/magicbox/games/openbor_startup_cache_libretro.so"
RDEPENDS_${PN}-startup-cache = "${PN}"
FILES_${PN} = "${libdir}/magicbox/games/openbor*_libretro.so"
