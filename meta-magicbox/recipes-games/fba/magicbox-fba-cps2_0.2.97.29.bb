require magicbox-fba.inc
FBA_CORE = "cps2"
PR = "r0.magicbox50"
FBA_ASYNC_HEADER = "cps2-async-display.h"
SRC_URI = "git://github.com/libretro/fbalpha2012_cps2.git;protocol=https;branch=master"
SRCREV = "e3f3ae46f120228b74d41e2b2862f1fbf1d7eb5b"
LIC_FILES_CHKSUM = "file://src/license.txt;md5=fb136c22aaaf9c6b9e72228ee036eac6"
SRC_URI_append = " file://cps2-c68k.gcda file://cps2-async-display.h file://cps2-vsync-queue.patch file://cps2-rom-revisions.patch file://cps2-mshvsf-performance.patch"
do_compile_prepend() {
    test "$(${CC} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the CPS2 CPU profile for this compiler"
    install -m 0644 ${WORKDIR}/cps2-c68k.gcda ${S}/src/cpu/c68k/c68k.gcda
}
SRC_URI_append = " file://cps2-paint-worker-predecoded.patch file://cps2-vblank-render-scope.patch file://cps2-palette-word-reuse.patch"
SRC_URI_append = " file://cps2-xmen-one-frame-pipeline.patch"
SRC_URI_append = " file://cps2-scanlines-pipeline-scope.patch"

SRC_URI_append = " file://cps2-action-buttons.patch"
