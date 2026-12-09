require magicbox-fba.inc
LICENSE = "FBAlpha & FBNeo"
PR = "r0.magicbox41"
FBA_CORE = "cps1"
FBA_ASYNC_HEADER = "cps2-async-display.h"
SRC_URI = "git://github.com/libretro/fbalpha2012_cps1.git;protocol=https;branch=master"
SRCREV = "5542c1848ef81e92db311193b01dc349bc29d7cc"
LIC_FILES_CHKSUM = "file://src/license.txt;md5=fb136c22aaaf9c6b9e72228ee036eac6 \
    file://${WORKDIR}/magicbox-fbneo-license.txt;md5=0a2fabb6de0de2dfa1b85e0ac18f192d"
SRC_URI_append = " file://cps1-c68k.gcda file://cps2-async-display.h \
    file://cps1-rom-revisions.patch file://cps1-direct-rgb.patch \
    file://cps1-empty-priority.patch file://cps1-sprite-bounds.patch \
    file://magicbox-fbneo-license.txt"
do_compile_prepend() {
    test "$(${CC} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the CPS1 CPU profile for this compiler"
    install -m 0644 ${WORKDIR}/cps1-c68k.gcda ${S}/src/cpu/c68k/c68k.gcda
}

SRC_URI_append = " file://cps1-knights-indexed-pairs.patch"
SRC_URI_append = " file://cps1-cworld-frame-pipeline.patch"
SRC_URI_append = " file://cps1-render-canvas.patch"

SRC_URI_append = " file://cps1-action-buttons.patch"
