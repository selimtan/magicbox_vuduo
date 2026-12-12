SUMMARY = "Magic Box native computer game runtime"
LICENSE = "GPLv2+"
PR = "r0.magicbox84"
LIC_FILES_CHKSUM = "file://COPYING;md5=eb723b61539feef013de476e68b5c50a"
DEPENDS += "openssl zlib magicbox-amiga magicbox-snes"
COMPATIBLE_MACHINE = "vuduo"
SRC_URI = "file://startpoints.tsv file://quickstart.h file://audioclock.h file://magicbox_audioclock.h file://frontend.cpp file://openbor_launch.h file://COPYING file://libretro.h file://gameprotocol.h file://presentprotocol.h file://gamepad.h file://gamepaddetect.h file://core-video.h file://magicbox_async_display.h file://magicbox_direct_display.h file://magicbox_resample.h file://magicbox_schedule.h"
SRC_URI += "file://snes-static-frontend.patch;apply=no file://snes-static-display.patch;apply=no"
SRC_URI += "file://snes-packed-frontend.patch;apply=no"
SRC_URI += "file://snes-startup-frontend.patch;apply=no file://snes-startup-display.patch;apply=no"
SRC_URI += "file://snes-static-spc-frontend.patch;apply=no file://snes-static-spc-display.patch;apply=no"
SRC_URI += "file://snes-static-sa1-reserve.patch;apply=no file://snes-static-sa1-parallel-frontend.patch;apply=no"
SRC_URI += "file://snes-static-sa1-pga-frontend.patch;apply=no"
SRC_URI += "file://snes-raster-frontend.patch;apply=no file://snes-raster-display.patch;apply=no"
SRC_URI += "file://snes-raster-direct-display.patch;apply=no file://snes-raster-core-video.patch;apply=no"
SRC_URI += "file://snes-raster-cohort-frontend.patch;apply=no"
SRC_URI += "file://snes-raster-startup-frontend.patch;apply=no file://snes-raster-startup-display.patch;apply=no"
SRC_URI += "file://snes-raster-reserve-frontend.patch;apply=no file://snes-raster-reserve-display.patch;apply=no"
SRC_URI += "file://snes-raster-pcm-frontend.patch;apply=no"
SRC_URI += "file://snes-raster-spc-frontend.patch;apply=no file://snes-raster-spc-display.patch;apply=no"
SRC_URI += "file://snes-raster-frames-display.patch;apply=no file://snes-raster-sa1-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-pal-bounded-dispatcher.patch;apply=no file://snes-static-pal-bounded-display.patch;apply=no"
SRC_URI += "file://snes-static-mystery-dispatcher.patch;apply=no file://snes-static-mystery-display.patch;apply=no"
SRC_URI += "file://snes-raster-peace-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-f1roc-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-madden96-field-dispatcher.patch;apply=no"
SRC_URI += "file://snes-existing-runner-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-mode7-flight-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-mode7-stadium-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-mode7-turrican-dispatcher.patch;apply=no"
SRC_URI += "file://snes-static-cartridge-dispatcher.patch;apply=no file://snes-xmen-queues.patch;apply=no"
SRC_URI += "file://snes-static-pal-theme-unoffset-dispatcher.patch;apply=no file://snes-static-pal-theme-unoffset-display.patch;apply=no file://snes-static-pal-53-pace.patch;apply=no"
SRC_URI += "file://snes-static-pal-prime-goal-dispatcher.patch;apply=no file://snes-static-pal-prime-goal-display.patch;apply=no"
SRC_URI += "file://snes-gt-mode2-queues.patch;apply=no"
SRC_URI += "file://snes-toride-wram-queues.patch;apply=no"
SRC_URI += "file://snes-sunset-bands-queues.patch;apply=no"
SRC_URI += "file://snes-head-on-reserve-queues.patch;apply=no"
SRC_URI += "file://snes-scooby-sprite-window-queues.patch;apply=no"
SRC_URI += "file://snes-mech-fixed-colour-queues.patch;apply=no"
SRC_URI += "file://snes-static-pal-dany-dispatcher.patch;apply=no file://snes-static-pal-dany-display.patch;apply=no"
SRC_URI += "file://snes-power-rangers-pcm.patch;apply=no"
SRC_URI += "file://snes-flight-local-frontend.patch;apply=no"
SRC_URI += "file://snes-battle-cars-reserve-queues.patch;apply=no"
S = "${WORKDIR}"
B = "${S}"
RDEPENDS_${PN} += "alsa-lib magicbox-amiga magicbox-c64 magicbox-openbor magicbox-snes magicbox-snes2010 magicbox-present magicbox-gamepads"
do_compile() {
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_C64 -I${S} frontend.cpp -ldl -lcrypto -lz -o magicbox-computer-c64
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_OPENBOR -I${S} frontend.cpp -ldl -lcrypto -lz -o magicbox-game-openbor
    install -d ${B}/dispatch-snes
    cp ${S}/frontend.cpp ${B}/dispatch-snes/
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-raster-sa1-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-pal-bounded-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-mystery-dispatcher.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES -I${S} ${B}/dispatch-snes/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-base
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-raster-peace-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-f1roc-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-madden96-field-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-existing-runner-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-mode7-flight-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-mode7-stadium-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-mode7-turrican-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-cartridge-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-pal-theme-unoffset-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-pal-prime-goal-dispatcher.patch
    patch --fuzz=0 -d ${B}/dispatch-snes -p1 < ${WORKDIR}/snes-static-pal-dany-dispatcher.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES -I${S} ${B}/dispatch-snes/frontend.cpp -ldl -lcrypto -o magicbox-game-snes
    install -d ${B}/static-snes
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${B}/static-snes/
    patch --fuzz=0 -d ${B}/static-snes -p1 < ${WORKDIR}/snes-static-frontend.patch
    patch --fuzz=0 -d ${B}/static-snes -p1 < ${WORKDIR}/snes-static-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-snes -I${S} ${B}/static-snes/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static.a -ldl -lcrypto -lm -o magicbox-game-snes-static
    install -d ${B}/packed-snes
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${B}/packed-snes/
    patch --fuzz=0 -d ${B}/packed-snes -p1 < ${WORKDIR}/snes-packed-frontend.patch
    patch --fuzz=0 -d ${B}/packed-snes -p1 < ${WORKDIR}/snes-static-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/packed-snes -I${S} ${B}/packed-snes/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-packed
    install -d ${B}/startup-snes
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${B}/startup-snes/
    patch --fuzz=0 -d ${B}/startup-snes -p1 < ${WORKDIR}/snes-startup-frontend.patch
    patch --fuzz=0 -d ${B}/startup-snes -p1 < ${WORKDIR}/snes-startup-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/startup-snes -I${S} ${B}/startup-snes/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static.a -ldl -lcrypto -lm -o magicbox-game-snes-static-startup
    install -d ${B}/static-spc
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${B}/static-spc/
    patch --fuzz=0 -d ${B}/static-spc -p1 < ${WORKDIR}/snes-static-spc-frontend.patch
    patch --fuzz=0 -d ${B}/static-spc -p1 < ${WORKDIR}/snes-static-spc-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-spc -I${S} ${B}/static-spc/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-spc.a -ldl -lcrypto -lm -o magicbox-game-snes-static-spc
    install -d ${B}/static-sa1
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${B}/static-sa1/
    patch --fuzz=0 -d ${B}/static-sa1 -p1 < ${WORKDIR}/snes-static-spc-frontend.patch
    patch --fuzz=0 -d ${B}/static-sa1 -p1 < ${WORKDIR}/snes-static-spc-display.patch
    patch --fuzz=0 -d ${B}/static-sa1 -p1 < ${WORKDIR}/snes-static-sa1-reserve.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-sa1 -I${S} ${B}/static-sa1/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-sa1.a -ldl -lcrypto -lm -o magicbox-game-snes-static-sa1
    install -d ${B}/raster-snes
    cp ${S}/frontend.cpp ${S}/magicbox_async_display.h ${S}/magicbox_direct_display.h ${S}/core-video.h ${B}/raster-snes/
    patch --fuzz=0 -d ${B}/raster-snes -p1 < ${WORKDIR}/snes-raster-frontend.patch
    patch --fuzz=0 -d ${B}/raster-snes -p1 < ${WORKDIR}/snes-raster-display.patch
    patch --fuzz=0 -d ${B}/raster-snes -p1 < ${WORKDIR}/snes-raster-direct-display.patch
    patch --fuzz=0 -d ${B}/raster-snes -p1 < ${WORKDIR}/snes-raster-core-video.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-snes -I${S} ${B}/raster-snes/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-52
    install -d ${B}/raster-cohort
    cp ${S}/frontend.cpp ${B}/raster-snes/core-video.h ${B}/raster-snes/magicbox_async_display.h \
       ${B}/raster-snes/magicbox_direct_display.h ${B}/raster-cohort/
    patch --fuzz=0 -d ${B}/raster-cohort -p1 < ${WORKDIR}/snes-raster-cohort-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-cohort -I${S} ${B}/raster-cohort/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster
    install -d ${B}/raster-startup
    cp ${S}/frontend.cpp ${B}/raster-snes/core-video.h ${B}/raster-snes/magicbox_async_display.h \
       ${B}/raster-snes/magicbox_direct_display.h ${B}/raster-startup/
    patch --fuzz=0 -d ${B}/raster-startup -p1 < ${WORKDIR}/snes-raster-startup-frontend.patch
    patch --fuzz=0 -d ${B}/raster-startup -p1 < ${WORKDIR}/snes-raster-startup-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-startup -I${S} ${B}/raster-startup/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-startup
    install -d ${B}/raster-reserve
    cp ${S}/frontend.cpp ${B}/raster-snes/core-video.h ${B}/raster-snes/magicbox_async_display.h \
       ${B}/raster-snes/magicbox_direct_display.h ${B}/raster-reserve/
    patch --fuzz=0 -d ${B}/raster-reserve -p1 < ${WORKDIR}/snes-raster-reserve-frontend.patch
    patch --fuzz=0 -d ${B}/raster-reserve -p1 < ${WORKDIR}/snes-raster-reserve-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-reserve -I${S} ${B}/raster-reserve/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-reserve
    install -d ${B}/raster-pcm
    cp ${S}/frontend.cpp ${B}/raster-reserve/core-video.h ${B}/raster-reserve/magicbox_async_display.h \
       ${B}/raster-reserve/magicbox_direct_display.h ${B}/raster-pcm/
    patch --fuzz=0 -d ${B}/raster-pcm -p1 < ${WORKDIR}/snes-raster-pcm-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-pcm -I${S} ${B}/raster-pcm/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-pcm
    install -d ${B}/raster-spc
    cp ${S}/frontend.cpp ${B}/raster-reserve/core-video.h ${B}/raster-reserve/magicbox_async_display.h \
       ${B}/raster-reserve/magicbox_direct_display.h ${B}/raster-spc/
    patch --fuzz=0 -d ${B}/raster-spc -p1 < ${WORKDIR}/snes-raster-spc-frontend.patch
    patch --fuzz=0 -d ${B}/raster-spc -p1 < ${WORKDIR}/snes-raster-spc-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-spc -I${S} ${B}/raster-spc/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-spc
    install -d ${B}/raster-frames
    cp ${S}/frontend.cpp ${B}/raster-reserve/core-video.h ${B}/raster-reserve/magicbox_async_display.h \
       ${B}/raster-reserve/magicbox_direct_display.h ${B}/raster-frames/
    patch --fuzz=0 -d ${B}/raster-frames -p1 < ${WORKDIR}/snes-raster-spc-frontend.patch
    patch --fuzz=0 -d ${B}/raster-frames -p1 < ${WORKDIR}/snes-raster-frames-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -O3 -std=gnu++17 -pthread -DMAGICBOX_SNES \
        -I${B}/raster-frames -I${S} ${B}/raster-frames/frontend.cpp -ldl -lcrypto -o magicbox-game-snes-raster-frames
    install -d ${B}/static-sa1-parallel
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-sa1-parallel/
    patch --fuzz=0 -d ${B}/static-sa1-parallel -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-sa1-parallel -I${S} ${B}/static-sa1-parallel/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-sa1-parallel.a -ldl -lcrypto -lm -o magicbox-game-snes-static-sa1-parallel

    install -d ${B}/static-power-rangers
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-power-rangers/
    patch --fuzz=0 -d ${B}/static-power-rangers -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-power-rangers -p1 < ${WORKDIR}/snes-power-rangers-pcm.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-power-rangers -I${S} ${B}/static-power-rangers/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-power-rangers.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-2e2a8c0da7f6def617077a25b222062f6988ef14b36b2edfe10d47c6a942d023
    install -d ${B}/static-sa1-pga
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-sa1-pga/
    patch --fuzz=0 -d ${B}/static-sa1-pga -p1 < ${WORKDIR}/snes-static-sa1-pga-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-sa1-pga -I${S} ${B}/static-sa1-pga/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-sa1-pga.a -ldl -lcrypto -lm -o magicbox-game-snes-static-sa1-pga
    install -d ${B}/static-spc-arcade
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-spc-arcade/
    patch --fuzz=0 -d ${B}/static-spc-arcade -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-spc-arcade -I${S} ${B}/static-spc-arcade/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-spc-arcade.a -ldl -lcrypto -lm -o magicbox-game-snes-static-spc-arcade
    install -d ${B}/static-fifa
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-fifa/
    patch --fuzz=0 -d ${B}/static-fifa -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-fifa -I${S} ${B}/static-fifa/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-fifa.a -ldl -lcrypto -lm -o magicbox-game-snes-static-fifa

    install -d ${B}/static-wai
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-wai/
    patch --fuzz=0 -d ${B}/static-wai -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-wai -I${S} ${B}/static-wai/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-wai.a -ldl -lcrypto -lm -o magicbox-game-snes-static-wai

    install -d ${B}/static-madden
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-madden/
    patch --fuzz=0 -d ${B}/static-madden -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-madden -I${S} ${B}/static-madden/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-madden.a -ldl -lcrypto -lm -o magicbox-game-snes-static-madden

    install -d ${B}/static-pal-bounded
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-pal-bounded/
    patch --fuzz=0 -d ${B}/static-pal-bounded -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-pal-bounded -p1 < ${WORKDIR}/snes-static-pal-bounded-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-pal-bounded -I${S} ${B}/static-pal-bounded/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-pal-bounded.a -ldl -lcrypto -lm -o magicbox-game-snes-static-pal-bounded

    install -d ${B}/static-pal-dany
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-pal-dany/
    patch --fuzz=0 -d ${B}/static-pal-dany -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-pal-dany -p1 < ${WORKDIR}/snes-static-pal-dany-display.patch
    patch --fuzz=0 -d ${B}/static-pal-dany -p1 < ${WORKDIR}/snes-static-pal-53-pace.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-pal-dany -I${S} ${B}/static-pal-dany/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-pal-dany.a -ldl -lcrypto -lm -o magicbox-game-snes-static-pal-dany

    install -d ${B}/static-pal-prime-goal
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-pal-prime-goal/
    patch --fuzz=0 -d ${B}/static-pal-prime-goal -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-pal-prime-goal -p1 < ${WORKDIR}/snes-static-pal-prime-goal-display.patch
    patch --fuzz=0 -d ${B}/static-pal-prime-goal -p1 < ${WORKDIR}/snes-static-pal-53-pace.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-pal-prime-goal -I${S} ${B}/static-pal-prime-goal/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-pal-prime-goal.a -ldl -lcrypto -lm -o magicbox-game-snes-static-pal-prime-goal

    install -d ${B}/static-pal-theme-unoffset
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-pal-theme-unoffset/
    patch --fuzz=0 -d ${B}/static-pal-theme-unoffset -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-pal-theme-unoffset -p1 < ${WORKDIR}/snes-static-pal-theme-unoffset-display.patch
    patch --fuzz=0 -d ${B}/static-pal-theme-unoffset -p1 < ${WORKDIR}/snes-static-pal-53-pace.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-pal-theme-unoffset -I${S} ${B}/static-pal-theme-unoffset/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-pal-theme-unoffset.a -ldl -lcrypto -lm -o magicbox-game-snes-static-pal-theme-unoffset

    install -d ${B}/static-mystery
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-mystery/
    patch --fuzz=0 -d ${B}/static-mystery -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-mystery -p1 < ${WORKDIR}/snes-static-mystery-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-mystery -I${S} ${B}/static-mystery/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mystery.a -ldl -lcrypto -lm -o magicbox-game-snes-static-mystery

    install -d ${B}/static-mode7-flight
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-mode7-flight/
    patch --fuzz=0 -d ${B}/static-mode7-flight -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-mode7-flight -I${S} ${B}/static-mode7-flight/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mode7-flight.a -ldl -lcrypto -lm -o magicbox-game-snes-static-mode7-flight

    install -d ${B}/static-f1gp-idle
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-f1gp-idle/
    patch --fuzz=0 -d ${B}/static-f1gp-idle -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-f1gp-idle -I${S} ${B}/static-f1gp-idle/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-f1gp-idle.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-d873c63182bac5d4c6ba744c9a561e1a6d1ad9e6ecfcbe589f9051dd5f9671ba

    install -d ${B}/static-battle-cars-reserve
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-battle-cars-reserve/
    patch --fuzz=0 -d ${B}/static-battle-cars-reserve -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-battle-cars-reserve -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-battle-cars-reserve -p1 < ${WORKDIR}/snes-battle-cars-reserve-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-battle-cars-reserve -I${S} ${B}/static-battle-cars-reserve/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mode7-flight.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-d19113964c4d268e986018e256e9358cde9a23a05e6053b54c0f2d950dcdf395

    install -d ${B}/static-flight-local
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-flight-local/
    patch --fuzz=0 -d ${B}/static-flight-local -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-flight-local -p1 < ${WORKDIR}/snes-flight-local-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-flight-local -I${S} ${B}/static-flight-local/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-flight-local.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4

    install -d ${B}/static-jim-power-mode2-local
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-jim-power-mode2-local/
    patch --fuzz=0 -d ${B}/static-jim-power-mode2-local -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-jim-power-mode2-local -p1 < ${WORKDIR}/snes-xmen-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-jim-power-mode2-local -I${S} ${B}/static-jim-power-mode2-local/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-jim-power-mode2-local.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-6f0bec87ece503b0fbe108cd159ed6f5fa7711b1c4fe31e982af41ad5c638093

    install -d ${B}/static-mech-fixed-colour
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-mech-fixed-colour/
    patch --fuzz=0 -d ${B}/static-mech-fixed-colour -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-mech-fixed-colour -p1 < ${WORKDIR}/snes-mech-fixed-colour-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-mech-fixed-colour -I${S} ${B}/static-mech-fixed-colour/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mech-fixed-colour.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-2a08704748f5ef6488348c4099729feca600412d331bda3756e51efd8b94e113

    install -d ${B}/static-scooby-sprite-window
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-scooby-sprite-window/
    patch --fuzz=0 -d ${B}/static-scooby-sprite-window -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-scooby-sprite-window -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-scooby-sprite-window -p1 < ${WORKDIR}/snes-scooby-sprite-window-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-scooby-sprite-window -I${S} ${B}/static-scooby-sprite-window/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-scooby-sprite-window.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-7fb5236d10852125f0f37c2188b907d636647400a57bccbdb2f63098ffae8b2d

    install -d ${B}/static-head-on-reserve
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-head-on-reserve/
    patch --fuzz=0 -d ${B}/static-head-on-reserve -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-head-on-reserve -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-head-on-reserve -p1 < ${WORKDIR}/snes-head-on-reserve-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-head-on-reserve -I${S} ${B}/static-head-on-reserve/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mode7-flight.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea

    install -d ${B}/static-sunset-bands
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-sunset-bands/
    patch --fuzz=0 -d ${B}/static-sunset-bands -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-sunset-bands -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-sunset-bands -p1 < ${WORKDIR}/snes-sunset-bands-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-sunset-bands -I${S} ${B}/static-sunset-bands/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-sunset-bands.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-e9c406d4f773697b9b671e7ddf2207c9d0ab242d7f23e502cdd453fbb264d392

    install -d ${B}/static-toride-wram
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-toride-wram/
    patch --fuzz=0 -d ${B}/static-toride-wram -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-toride-wram -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-toride-wram -p1 < ${WORKDIR}/snes-toride-wram-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-toride-wram -I${S} ${B}/static-toride-wram/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-toride-wram.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-66dfc2b0ab8f04fc7272b30205b44da94b8e886a36f5d01b9f9e6bbe8b84e24a

    install -d ${B}/static-crystal-beans-wram
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-crystal-beans-wram/
    patch --fuzz=0 -d ${B}/static-crystal-beans-wram -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-crystal-beans-wram -p1 < ${WORKDIR}/snes-xmen-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-crystal-beans-wram -I${S} ${B}/static-crystal-beans-wram/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-crystal-beans-wram.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-154d9a9bcf5316af11d819c00fb4b1cfa496d4058aee2d1de1486bdaa46ef924

    install -d ${B}/static-gt-mode2
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-gt-mode2/
    patch --fuzz=0 -d ${B}/static-gt-mode2 -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-gt-mode2 -p1 < ${WORKDIR}/snes-xmen-queues.patch
    patch --fuzz=0 -d ${B}/static-gt-mode2 -p1 < ${WORKDIR}/snes-gt-mode2-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-gt-mode2 -I${S} ${B}/static-gt-mode2/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-gt-mode2.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-3232e9ccf6849aa3333e35f5e4e8c3f43b313629d94333b5b9f7c8bcdb268179

    install -d ${B}/static-on-the-ball
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-on-the-ball/
    patch --fuzz=0 -d ${B}/static-on-the-ball -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-on-the-ball -p1 < ${WORKDIR}/snes-xmen-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-on-the-ball -I${S} ${B}/static-on-the-ball/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-on-the-ball.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-e153195de7b59dd5b9854952cccca6bb93164e5fdff8292124bee6bbe5dbf16f

    install -d ${B}/static-bowling
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-bowling/
    patch --fuzz=0 -d ${B}/static-bowling -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-bowling -p1 < ${WORKDIR}/snes-xmen-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-bowling -I${S} ${B}/static-bowling/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-bowling.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-946de556b4f877e54e16b5c828db89c038e50349cfd0ddf8ea96b6541f9d70fa

    install -d ${B}/static-great-battle
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-great-battle/
    patch --fuzz=0 -d ${B}/static-great-battle -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-great-battle -I${S} ${B}/static-great-battle/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-great-battle.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-4a910531609abb6e0a8bab15c1c6269b608eb72cb2fbf227c0e706d0d6f6fe5b

    install -d ${B}/static-xmen
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-xmen/
    patch --fuzz=0 -d ${B}/static-xmen -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-xmen -p1 < ${WORKDIR}/snes-xmen-queues.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-xmen -I${S} ${B}/static-xmen/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-xmen.a -ldl -lcrypto -lm -o magicbox-game-snes-cartridge-63210a91573fa8e19592f2e6c746a400831d804c00453739447d2df32e731df7

    install -d ${B}/static-mode7-turrican
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-mode7-turrican/
    patch --fuzz=0 -d ${B}/static-mode7-turrican -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-mode7-turrican -I${S} ${B}/static-mode7-turrican/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mode7-turrican.a -ldl -lcrypto -lm -o magicbox-game-snes-static-mode7-turrican

    install -d ${B}/static-mode7-stadium
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-mode7-stadium/
    patch --fuzz=0 -d ${B}/static-mode7-stadium -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-mode7-stadium -I${S} ${B}/static-mode7-stadium/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-mode7-stadium.a -ldl -lcrypto -lm -o magicbox-game-snes-static-mode7-stadium

    install -d ${B}/static-madden96-field
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-madden96-field/
    patch --fuzz=0 -d ${B}/static-madden96-field -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    patch --fuzz=0 -d ${B}/static-madden96-field -p1 < ${WORKDIR}/snes-static-mystery-display.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-madden96-field -I${S} ${B}/static-madden96-field/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-madden96-field.a -ldl -lcrypto -lm -o magicbox-game-snes-static-madden96-field

    install -d ${B}/static-f1roc
    cp ${B}/raster-frames/frontend.cpp ${B}/raster-frames/core-video.h \
       ${B}/raster-frames/magicbox_async_display.h ${B}/raster-frames/magicbox_direct_display.h ${B}/static-f1roc/
    patch --fuzz=0 -d ${B}/static-f1roc -p1 < ${WORKDIR}/snes-static-sa1-parallel-frontend.patch
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_SNES -DMAGICBOX_STATIC_SNES -O3 -std=gnu++17 -pthread -Wl,--exclude-libs,ALL \
        -I${B}/static-f1roc -I${S} ${B}/static-f1roc/frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-snes-static-f1roc.a -ldl -lcrypto -lm -o magicbox-game-snes-static-f1roc
    ${CXX} ${CPPFLAGS} ${CXXFLAGS} ${LDFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -no-pie \
        -DMAGICBOX_STATIC_AMIGA -O3 -std=gnu++17 -pthread -I${S} frontend.cpp \
        ${STAGING_LIBDIR}/libmagicbox-amiga.a -ldl -lcrypto -lz -o magicbox-computer-amiga
}
do_install() {
    install -d ${D}${datadir}/magicbox/games
    install -m 0644 ${WORKDIR}/startpoints.tsv ${D}${datadir}/magicbox/games/startpoints.tsv
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 magicbox-computer-amiga ${D}${libdir}/magicbox/games/magicbox-game-amiga
    install -m 0755 magicbox-computer-c64 ${D}${libdir}/magicbox/games/magicbox-game-c64
    install -m 0755 magicbox-game-openbor ${D}${libdir}/magicbox/games/magicbox-game-openbor
    install -m 0755 magicbox-game-snes ${D}${libdir}/magicbox/games/magicbox-game-snes
    install -m 0755 magicbox-game-snes-base ${D}${libdir}/magicbox/games/magicbox-game-snes-base
    install -m 0755 magicbox-game-snes-static ${D}${libdir}/magicbox/games/magicbox-game-snes-static
    install -m 0755 magicbox-game-snes-packed ${D}${libdir}/magicbox/games/magicbox-game-snes-packed
    install -m 0755 magicbox-game-snes-static-startup ${D}${libdir}/magicbox/games/magicbox-game-snes-static-startup
    install -m 0755 magicbox-game-snes-static-spc ${D}${libdir}/magicbox/games/magicbox-game-snes-static-spc
    install -m 0755 magicbox-game-snes-static-sa1 ${D}${libdir}/magicbox/games/magicbox-game-snes-static-sa1
    install -d ${D}${libdir}/magicbox/games/snes-raster-52
    install -m 0755 magicbox-game-snes-raster-52 ${D}${libdir}/magicbox/games/snes-raster-52/magicbox-game-snes
    install -d ${D}${libdir}/magicbox/games/snes-raster
    install -m 0755 magicbox-game-snes-raster ${D}${libdir}/magicbox/games/snes-raster/magicbox-game-snes
    install -d ${D}${libdir}/magicbox/games/snes-raster-startup
    install -m 0755 magicbox-game-snes-raster-startup ${D}${libdir}/magicbox/games/snes-raster-startup/magicbox-game-snes
    install -d ${D}${libdir}/magicbox/games/snes-raster-reserve
    install -m 0755 magicbox-game-snes-raster-reserve ${D}${libdir}/magicbox/games/snes-raster-reserve/magicbox-game-snes
    install -m 0755 magicbox-game-snes-raster-pcm ${D}${libdir}/magicbox/games/snes-raster-reserve/magicbox-game-snes-pcm
    install -d ${D}${libdir}/magicbox/games/snes-raster-spc
    install -m 0755 magicbox-game-snes-raster-spc ${D}${libdir}/magicbox/games/snes-raster-spc/magicbox-game-snes
    install -d ${D}${libdir}/magicbox/games/snes-raster-frames
    install -m 0755 magicbox-game-snes-raster-frames ${D}${libdir}/magicbox/games/snes-raster-frames/magicbox-game-snes
    install -d ${D}${libdir}/magicbox/games/snes-raster-spc-reserve
    install -d ${D}${libdir}/magicbox/games/snes-raster-peace
    ln -s ../snes-raster-spc/magicbox-game-snes ${D}${libdir}/magicbox/games/snes-raster-peace/magicbox-game-snes
    ln -s ../snes-raster-frames/magicbox-game-snes ${D}${libdir}/magicbox/games/snes-raster-spc-reserve/magicbox-game-snes
    install -m 0755 magicbox-game-snes-static-sa1-parallel ${D}${libdir}/magicbox/games/magicbox-game-snes-static-sa1-parallel
    install -m 0755 magicbox-game-snes-cartridge-2e2a8c0da7f6def617077a25b222062f6988ef14b36b2edfe10d47c6a942d023 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-2e2a8c0da7f6def617077a25b222062f6988ef14b36b2edfe10d47c6a942d023
    install -m 0755 magicbox-game-snes-static-sa1-pga ${D}${libdir}/magicbox/games/magicbox-game-snes-static-sa1-pga
    install -m 0755 magicbox-game-snes-static-spc-arcade ${D}${libdir}/magicbox/games/magicbox-game-snes-static-spc-arcade
    install -m 0755 magicbox-game-snes-static-fifa ${D}${libdir}/magicbox/games/magicbox-game-snes-static-fifa
    install -m 0755 magicbox-game-snes-static-wai ${D}${libdir}/magicbox/games/magicbox-game-snes-static-wai
    install -m 0755 magicbox-game-snes-static-madden ${D}${libdir}/magicbox/games/magicbox-game-snes-static-madden
    install -m 0755 magicbox-game-snes-static-pal-bounded ${D}${libdir}/magicbox/games/magicbox-game-snes-static-pal-bounded
    install -m 0755 magicbox-game-snes-static-pal-dany ${D}${libdir}/magicbox/games/magicbox-game-snes-static-pal-dany
    install -m 0755 magicbox-game-snes-static-pal-prime-goal ${D}${libdir}/magicbox/games/magicbox-game-snes-static-pal-prime-goal
    install -m 0755 magicbox-game-snes-static-pal-theme-unoffset ${D}${libdir}/magicbox/games/magicbox-game-snes-static-pal-theme-unoffset
    install -m 0755 magicbox-game-snes-static-mystery ${D}${libdir}/magicbox/games/magicbox-game-snes-static-mystery
    install -m 0755 magicbox-game-snes-static-mode7-flight ${D}${libdir}/magicbox/games/magicbox-game-snes-static-mode7-flight
    install -m 0755 magicbox-game-snes-cartridge-d873c63182bac5d4c6ba744c9a561e1a6d1ad9e6ecfcbe589f9051dd5f9671ba ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-d873c63182bac5d4c6ba744c9a561e1a6d1ad9e6ecfcbe589f9051dd5f9671ba
    install -m 0755 magicbox-game-snes-cartridge-d19113964c4d268e986018e256e9358cde9a23a05e6053b54c0f2d950dcdf395 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-d19113964c4d268e986018e256e9358cde9a23a05e6053b54c0f2d950dcdf395
    install -m 0755 magicbox-game-snes-cartridge-d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4
    install -m 0755 magicbox-game-snes-cartridge-d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-d84fc1db46e1824336ed2ea3e78b71c86e8e7755607aa63b939bc65c0ad0f595
    install -m 0755 magicbox-game-snes-cartridge-6f0bec87ece503b0fbe108cd159ed6f5fa7711b1c4fe31e982af41ad5c638093 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-6f0bec87ece503b0fbe108cd159ed6f5fa7711b1c4fe31e982af41ad5c638093
    install -m 0755 magicbox-game-snes-cartridge-2a08704748f5ef6488348c4099729feca600412d331bda3756e51efd8b94e113 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-2a08704748f5ef6488348c4099729feca600412d331bda3756e51efd8b94e113
    install -m 0755 magicbox-game-snes-cartridge-7fb5236d10852125f0f37c2188b907d636647400a57bccbdb2f63098ffae8b2d ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-7fb5236d10852125f0f37c2188b907d636647400a57bccbdb2f63098ffae8b2d
    install -m 0755 magicbox-game-snes-cartridge-9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea
    install -m 0755 magicbox-game-snes-cartridge-e9c406d4f773697b9b671e7ddf2207c9d0ab242d7f23e502cdd453fbb264d392 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-e9c406d4f773697b9b671e7ddf2207c9d0ab242d7f23e502cdd453fbb264d392
    install -m 0755 magicbox-game-snes-cartridge-66dfc2b0ab8f04fc7272b30205b44da94b8e886a36f5d01b9f9e6bbe8b84e24a ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-66dfc2b0ab8f04fc7272b30205b44da94b8e886a36f5d01b9f9e6bbe8b84e24a
    install -m 0755 magicbox-game-snes-cartridge-154d9a9bcf5316af11d819c00fb4b1cfa496d4058aee2d1de1486bdaa46ef924 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-154d9a9bcf5316af11d819c00fb4b1cfa496d4058aee2d1de1486bdaa46ef924
    install -m 0755 magicbox-game-snes-cartridge-3232e9ccf6849aa3333e35f5e4e8c3f43b313629d94333b5b9f7c8bcdb268179 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-3232e9ccf6849aa3333e35f5e4e8c3f43b313629d94333b5b9f7c8bcdb268179
    install -m 0755 magicbox-game-snes-cartridge-e153195de7b59dd5b9854952cccca6bb93164e5fdff8292124bee6bbe5dbf16f ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-e153195de7b59dd5b9854952cccca6bb93164e5fdff8292124bee6bbe5dbf16f
    install -m 0755 magicbox-game-snes-cartridge-946de556b4f877e54e16b5c828db89c038e50349cfd0ddf8ea96b6541f9d70fa ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-946de556b4f877e54e16b5c828db89c038e50349cfd0ddf8ea96b6541f9d70fa
    install -m 0755 magicbox-game-snes-cartridge-4a910531609abb6e0a8bab15c1c6269b608eb72cb2fbf227c0e706d0d6f6fe5b ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-4a910531609abb6e0a8bab15c1c6269b608eb72cb2fbf227c0e706d0d6f6fe5b
    install -m 0755 magicbox-game-snes-cartridge-63210a91573fa8e19592f2e6c746a400831d804c00453739447d2df32e731df7 ${D}${libdir}/magicbox/games/magicbox-game-snes-cartridge-63210a91573fa8e19592f2e6c746a400831d804c00453739447d2df32e731df7
    install -m 0755 magicbox-game-snes-static-mode7-turrican ${D}${libdir}/magicbox/games/magicbox-game-snes-static-mode7-turrican
    install -m 0755 magicbox-game-snes-static-mode7-stadium ${D}${libdir}/magicbox/games/magicbox-game-snes-static-mode7-stadium
    install -m 0755 magicbox-game-snes-static-madden96-field ${D}${libdir}/magicbox/games/magicbox-game-snes-static-madden96-field
    install -m 0755 magicbox-game-snes-static-f1roc ${D}${libdir}/magicbox/games/magicbox-game-snes-static-f1roc
}
FILES_${PN} = "${datadir}/magicbox/games/startpoints.tsv ${libdir}/magicbox/games/magicbox-game-amiga ${libdir}/magicbox/games/magicbox-game-c64 ${libdir}/magicbox/games/magicbox-game-openbor ${libdir}/magicbox/games/magicbox-game-snes ${libdir}/magicbox/games/magicbox-game-snes-static ${libdir}/magicbox/games/magicbox-game-snes-packed"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-startup ${libdir}/magicbox/games/magicbox-game-snes-static-spc ${libdir}/magicbox/games/snes-raster-52/magicbox-game-snes ${libdir}/magicbox/games/snes-raster/magicbox-game-snes ${libdir}/magicbox/games/snes-raster-startup/magicbox-game-snes ${libdir}/magicbox/games/snes-raster-reserve/magicbox-game-snes ${libdir}/magicbox/games/snes-raster-frames/magicbox-game-snes ${libdir}/magicbox/games/snes-raster-reserve/magicbox-game-snes-pcm"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-spc/magicbox-game-snes"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-spc-reserve/magicbox-game-snes"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-sa1-parallel"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-2e2a8c0da7f6def617077a25b222062f6988ef14b36b2edfe10d47c6a942d023"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-sa1-pga"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-spc-arcade"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-fifa"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-wai"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-madden"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-pal-bounded"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-pal-dany"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-pal-prime-goal"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-pal-theme-unoffset"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-mystery"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-mode7-flight"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-d873c63182bac5d4c6ba744c9a561e1a6d1ad9e6ecfcbe589f9051dd5f9671ba"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-d19113964c4d268e986018e256e9358cde9a23a05e6053b54c0f2d950dcdf395"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-d84fc1db46e1824336ed2ea3e78b71c86e8e7755607aa63b939bc65c0ad0f595"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-6f0bec87ece503b0fbe108cd159ed6f5fa7711b1c4fe31e982af41ad5c638093"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-2a08704748f5ef6488348c4099729feca600412d331bda3756e51efd8b94e113"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-7fb5236d10852125f0f37c2188b907d636647400a57bccbdb2f63098ffae8b2d"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-e9c406d4f773697b9b671e7ddf2207c9d0ab242d7f23e502cdd453fbb264d392"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-66dfc2b0ab8f04fc7272b30205b44da94b8e886a36f5d01b9f9e6bbe8b84e24a"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-154d9a9bcf5316af11d819c00fb4b1cfa496d4058aee2d1de1486bdaa46ef924"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-3232e9ccf6849aa3333e35f5e4e8c3f43b313629d94333b5b9f7c8bcdb268179"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-e153195de7b59dd5b9854952cccca6bb93164e5fdff8292124bee6bbe5dbf16f"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-946de556b4f877e54e16b5c828db89c038e50349cfd0ddf8ea96b6541f9d70fa"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-4a910531609abb6e0a8bab15c1c6269b608eb72cb2fbf227c0e706d0d6f6fe5b"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-cartridge-63210a91573fa8e19592f2e6c746a400831d804c00453739447d2df32e731df7"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-mode7-turrican"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-mode7-stadium"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-madden96-field"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-f1roc"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-static-sa1"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-peace/magicbox-game-snes"
FILES_${PN} += "${libdir}/magicbox/games/magicbox-game-snes-base"
