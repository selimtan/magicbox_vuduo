require magicbox-fba.inc
PR = "r0.magicbox60"
FBA_CORE = "neogeo"
LICENSE = "FBAlpha & BSD-2-Clause"
SRC_URI = "git://github.com/libretro/fbalpha2012_neogeo.git;protocol=https;branch=master;name=fba \
    git://github.com/lz4/lz4.git;protocol=https;branch=release;name=lz4;destsuffix=lz4"
SRCREV_fba = "e092097037d494c50d17c5144a2758d68538061b"
SRCREV_lz4 = "d44371841a2f1728a3f36839fd4b7e872d0927d3"
SRCREV_FORMAT = "fba_lz4"
LIC_FILES_CHKSUM = "file://src/license.txt;md5=fb136c22aaaf9c6b9e72228ee036eac6 \
    file://${WORKDIR}/lz4/lib/LICENSE;md5=ebc2ea4814a64de7708f1571904b32cc"
SRC_URI_append = " file://neogeo-rom-revisions.patch file://neogeo-rom-memory.patch file://neogeo-c68k-stop.patch file://neogeo-deferred-render.patch file://neogeo-svc-paced.patch file://neogeo-power-raster.patch"
SRC_URI_append = " file://neogeo-compressed-sprites.patch file://neo-compressed-sprites.h \
    file://neo-hot-pages.h file://neo-hot-pages-kof2003.h file://neo-hot-pages-samsh5sp.h file://lz4-CVE-2021-3520.patch;patchdir=../lz4"
CXXFLAGS_append = " -I${WORKDIR}/lz4/lib -DMB_NEO_COMPRESSED_BLOCK=4096 -DMB_NEO_COMPRESSED_PREFILL=1"
LDFLAGS_append = " ${S}/neo-lz4.o"

do_compile_prepend() {
    install -m 0644 ${WORKDIR}/neo-compressed-sprites.h ${WORKDIR}/neo-hot-pages.h ${WORKDIR}/neo-hot-pages-kof2003.h ${WORKDIR}/neo-hot-pages-samsh5sp.h ${S}/
    ${CC} ${CPPFLAGS} ${CFLAGS} -O3 -flto -fno-pic -mno-shared -c ${WORKDIR}/lz4/lib/lz4.c -o ${S}/neo-lz4.o
}
SRC_URI_append = " file://neogeo-raster-timeline.patch"
SRC_URI_append = " file://neogeo-raster-compact.patch"
SRC_URI_append = " file://neogeo-raster-visibility-cache.patch"

SRC_URI_append = " file://neogeo-action-buttons.patch file://neogeo-test240p.patch"
