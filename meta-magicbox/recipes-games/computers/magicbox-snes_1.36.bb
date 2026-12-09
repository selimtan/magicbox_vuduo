SUMMARY = "Magic Box SNES cartridge emulator"
LICENSE = "MIT & GPLv2+ & Snes9x"
LIC_FILES_CHKSUM = "file://copyright;md5=027b5432fc7d5926db6b4514c8d49658"
NO_GENERIC_LICENSE[Snes9x] = "copyright"
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox57"

SRC_URI = "https://codeload.github.com/libretro/snes9x2005/tar.gz/a79dfe9047e7fec58808aefe48ad2bf499c7af11;downloadfilename=magicbox-snes-a79dfe9047e7fec58808aefe48ad2bf499c7af11.tar.gz"
SRC_URI += "file://snes-profile-flags.patch file://snes-pgo-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-pgo-static-profile.tar.gz;unpack=0 file://snes-reuse-raster.patch;apply=no"
SRC_URI += "file://snes-pgo-static-spc-timed-profile.tar.gz;unpack=0 file://snes-static-spc-core.patch;apply=no"
SRC_URI += "file://snes-pgo-static-sa1-profile.tar.gz;unpack=0 file://snes-static-sa1-core.patch;apply=no"
SRC_URI += "file://snes-pgo-packed-profile.tar.gz;unpack=0 file://snes-packed-palette.patch;apply=no"
SRC_URI += "file://snes-pgo-raster-profile.tar.gz;unpack=0 file://snes-raster-queued.patch;apply=no"
SRC_URI += "file://snes-pgo-raster-frames-profile.tar.gz;unpack=0 file://snes-raster-frames.patch;apply=no"
SRC_URI += "file://snes-pgo-raster-spc-profile.tar.gz;unpack=0 file://snes-raster-spc.patch;apply=no"
SRC_URI += "file://snes-pgo-raster-sa1-profile.tar.gz;unpack=0 file://snes-raster-sa1-core.patch;apply=no"
SRC_URI += "file://snes-pgo-static-sa1-pga-profile.tar.gz;unpack=0 file://snes-sa1-reset.patch;apply=no"
SRC_URI += "file://snes-pgo-static-spc-arcade-profile.tar.gz;unpack=0 file://snes-raster-mode2-four.patch;apply=no"
SRC_URI += "file://snes-castlevania-main-dispatch.patch;apply=no file://snes-arcade-main-poll-dispatch.patch;apply=no file://snes-arcade-spc-polls.patch;apply=no"
SRC_URI += "file://snes-pgo-static-fifa-profile.tar.gz;unpack=0 file://snes-fifa-main-poll-dispatch.patch;apply=no"
SRC_URI += "file://snes-pgo-static-wai-profile.tar.gz;unpack=0 file://snes-main-wai-cycle-dispatch.patch;apply=no"
SRC_URI += "file://snes-pgo-static-madden-profile.tar.gz;unpack=0 file://snes-madden-main-polls.patch;apply=no"
SRC_URI += "file://snes-pgo-static-pal-bounded-profile.tar.gz;unpack=0 file://snes-pal-bounded-raster.patch;apply=no"
SRC_URI += "file://snes-pgo-static-mystery-profile.tar.gz;unpack=0 file://snes-mystery-colour-window-lines.patch;apply=no"
SRC_URI += "file://snes-raster-canonical.patch;apply=no file://snes-peace-fixed-colour.patch;apply=no file://snes-pgo-peace-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-pgo-static-f1roc-profile.tar.gz;unpack=0 file://snes-mode7-horizontal-texture.patch;apply=no"
SRC_URI += "file://snes-pgo-static-madden96-field-profile.tar.gz;unpack=0 file://snes-madden96-field.patch;apply=no"
SRC_URI += "file://snes-pgo-static-mode7-flight-profile.tar.gz;unpack=0 file://snes-mode7-flight.patch;apply=no"
SRC_URI += "file://snes-pgo-static-mode7-stadium-profile.tar.gz;unpack=0 file://snes-mode7-stadium-polls.patch;apply=no"
SRC_URI += "file://snes-pgo-static-mode7-turrican-profile.tar.gz;unpack=0 file://snes-mode7-turrican-bands.patch;apply=no"
SRC_URI += "file://snes-xmen-spc-wait.patch;apply=no file://snes-pgo-static-xmen-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-great-battle-v-colour-cpu.patch;apply=no file://snes-pgo-static-great-battle-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-wizardry-bowling-cpu.patch;apply=no file://snes-pgo-static-bowling-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-pal-theme-unoffset.patch;apply=no file://snes-pgo-static-pal-theme-unoffset-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-pal-prime-goal.patch;apply=no file://snes-pgo-static-pal-prime-goal-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-on-the-ball-backdrop.patch;apply=no file://snes-pgo-static-on-the-ball-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-gt-mode2-groups.patch;apply=no file://snes-pgo-static-gt-mode2-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-crystal-beans-wram.patch;apply=no file://snes-pgo-static-crystal-beans-wram-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-toride-wram.patch;apply=no file://snes-pgo-static-toride-wram-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-sunset-bands.patch;apply=no file://snes-pgo-static-sunset-bands-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-scooby-sprite-window.patch;apply=no file://snes-pgo-static-scooby-sprite-window-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-mech-fixed-colour.patch;apply=no file://snes-pgo-static-mech-fixed-colour-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-pal-dany.patch;apply=no file://snes-pgo-static-pal-dany-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-power-rangers-sa1.patch;apply=no file://snes-pgo-static-power-rangers-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-jim-power-mode2-local.patch;apply=no file://snes-pgo-static-jim-power-mode2-local-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-flight-local-raster.patch;apply=no file://snes-pgo-static-flight-local-profile.tar.gz;unpack=0"
SRC_URI += "file://snes-f1gp-idle.patch;apply=no file://snes-pgo-static-f1gp-idle-profile.tar.gz;unpack=0"
SRC_URI[sha256sum] = "ed988a94a83ac67c2f8afa89dd7d444e61dc2f47ab9e4c75d8c90a46ce779975"
S = "${WORKDIR}/snes9x2005-a79dfe9047e7fec58808aefe48ad2bf499c7af11"
B = "${S}"

do_compile() {
    test "$(${CC} -dumpfullversion)" = "10.3.0" || bbfatal "Retrain the SNES core profile for this compiler"
    oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 clean
    oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9
    oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snespgo_libretro.so clean
    tar -xzf ${WORKDIR}/snes-pgo-profile.tar.gz
    oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snespgo_libretro.so \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"

    oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-profile.tar.gz
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt" \
        oe_runmake platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static.a \
        MAGICBOX_SNES_OPT="-O3 -fbuiltin -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"

    snes_spc="${WORKDIR}/snes-static-spc"
    install -d "$snes_spc"
    cp -a "${S}/." "$snes_spc/"
    patch --fuzz=0 -d "$snes_spc" -p1 < ${WORKDIR}/snes-static-spc-core.patch
    oe_runmake -C "$snes_spc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-spc.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-spc-timed-profile.tar.gz -C "$snes_spc"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt" \
        oe_runmake -C "$snes_spc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-spc.a \
        MAGICBOX_SNES_OPT="-O3 -fbuiltin -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_spc/libmagicbox-snes-static-spc.a" "${B}/"

    snes_static_sa1="${WORKDIR}/snes-static-sa1"
    install -d "$snes_static_sa1"
    cp -a "${S}/." "$snes_static_sa1/"
    patch --fuzz=0 -d "$snes_static_sa1" -p1 < ${WORKDIR}/snes-static-sa1-core.patch
    oe_runmake -C "$snes_static_sa1" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-sa1.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-sa1-profile.tar.gz -C "$snes_static_sa1"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt" \
        oe_runmake -C "$snes_static_sa1" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-sa1.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_sa1/libmagicbox-snes-static-sa1.a" "${B}/"

    snes_reuse="${WORKDIR}/snes-reuse-raster"
    install -d "$snes_reuse"
    cp -a "${S}/." "$snes_reuse/"
    patch --fuzz=0 -d "$snes_reuse" -p1 < ${WORKDIR}/snes-reuse-raster.patch
    oe_runmake -C "$snes_reuse" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snesreuse_libretro.so clean
    oe_runmake -C "$snes_reuse" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snesreuse_libretro.so
    cp "$snes_reuse/snesreuse_libretro.so" "${B}/"

    snes_packed="${WORKDIR}/snes-packed-palette"
    install -d "$snes_packed"
    cp -a "${S}/." "$snes_packed/"
    patch --fuzz=0 -d "$snes_packed" -p1 < ${WORKDIR}/snes-packed-palette.patch
    oe_runmake -C "$snes_packed" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snespacked_libretro.so clean
    tar -xzf ${WORKDIR}/snes-pgo-packed-profile.tar.gz -C "$snes_packed"
    oe_runmake -C "$snes_packed" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 TARGET=snespacked_libretro.so \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_packed/snespacked_libretro.so" "${B}/"

    snes_raster="${WORKDIR}/snes-raster"
    install -d "$snes_raster"
    cp -a "${S}/." "$snes_raster/"
    patch --fuzz=0 -d "$snes_raster" -p1 < ${WORKDIR}/snes-raster-queued.patch
    oe_runmake -C "$snes_raster" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 clean
    tar -xzf ${WORKDIR}/snes-pgo-raster-profile.tar.gz -C "$snes_raster"
    CFLAGS="${CFLAGS} -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
    LDFLAGS="${LDFLAGS} -pthread" \
        oe_runmake -C "$snes_raster" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_raster/snes9x2005_libretro.so" "${B}/snesraster_libretro.so"

    snes_peace="${WORKDIR}/snes-raster-peace"
    install -d "$snes_peace"
    cp -a "${S}/." "$snes_peace/"
    patch --fuzz=0 -d "$snes_peace" -p1 < ${WORKDIR}/snes-raster-canonical.patch
    patch --fuzz=0 -d "$snes_peace" -p1 < ${WORKDIR}/snes-peace-fixed-colour.patch
    oe_runmake -C "$snes_peace" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 clean
    tar -xzf ${WORKDIR}/snes-pgo-peace-profile.tar.gz -C "$snes_peace"
    CFLAGS="${CFLAGS} -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
    LDFLAGS="${LDFLAGS} -pthread" \
        oe_runmake -C "$snes_peace" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_peace/snes9x2005_libretro.so" "${B}/snespeace_libretro.so"

    snes_frames="${WORKDIR}/snes-raster-frames"
    install -d "$snes_frames"
    cp -a "${S}/." "$snes_frames/"
    patch --fuzz=0 -d "$snes_frames" -p1 < ${WORKDIR}/snes-raster-frames.patch
    oe_runmake -C "$snes_frames" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 clean
    tar -xzf ${WORKDIR}/snes-pgo-raster-frames-profile.tar.gz -C "$snes_frames"
    CFLAGS="${CFLAGS} -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
    LDFLAGS="${LDFLAGS} -pthread" \
        oe_runmake -C "$snes_frames" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_frames/snes9x2005_libretro.so" "${B}/snesframes_libretro.so"

    snes_raster_spc="${WORKDIR}/snes-raster-spc"
    install -d "$snes_raster_spc"
    cp -a "${S}/." "$snes_raster_spc/"
    patch --fuzz=0 -d "$snes_raster_spc" -p1 < ${WORKDIR}/snes-raster-spc.patch
    oe_runmake -C "$snes_raster_spc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 clean
    tar -xzf ${WORKDIR}/snes-pgo-raster-spc-profile.tar.gz -C "$snes_raster_spc"
    CFLAGS="${CFLAGS} -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
    LDFLAGS="${LDFLAGS} -pthread" \
        oe_runmake -C "$snes_raster_spc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_raster_spc/snes9x2005_libretro.so" "${B}/snesrasterspc_libretro.so"

    snes_static_sa1_parallel="${WORKDIR}/snes-static-sa1-parallel"
    install -d "$snes_static_sa1_parallel"
    cp -a "${S}/." "$snes_static_sa1_parallel/"
    patch --fuzz=0 -d "$snes_static_sa1_parallel" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_sa1_parallel" -p1 < ${WORKDIR}/snes-raster-sa1-core.patch
    oe_runmake -C "$snes_static_sa1_parallel" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-sa1-parallel.a clean
    tar -xzf ${WORKDIR}/snes-pgo-raster-sa1-profile.tar.gz -C "$snes_static_sa1_parallel"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
        oe_runmake -C "$snes_static_sa1_parallel" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-sa1-parallel.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_sa1_parallel/libmagicbox-snes-static-sa1-parallel.a" "${B}/"

    snes_static_power_rangers="${WORKDIR}/snes-static-power-rangers"
    install -d "$snes_static_power_rangers"
    cp -a "${S}/." "$snes_static_power_rangers/"
    patch --fuzz=0 -d "$snes_static_power_rangers" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_power_rangers" -p1 < ${WORKDIR}/snes-power-rangers-sa1.patch
    oe_runmake -C "$snes_static_power_rangers" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-power-rangers.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-power-rangers-profile.tar.gz -C "$snes_static_power_rangers"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
        oe_runmake -C "$snes_static_power_rangers" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-power-rangers.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_power_rangers/libmagicbox-snes-static-power-rangers.a" "${B}/"

    snes_static_sa1_pga="${WORKDIR}/snes-static-sa1-pga"
    install -d "$snes_static_sa1_pga"
    cp -a "${S}/." "$snes_static_sa1_pga/"
    patch --fuzz=0 -d "$snes_static_sa1_pga" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_sa1_pga" -p1 < ${WORKDIR}/snes-raster-sa1-core.patch
    patch --fuzz=0 -d "$snes_static_sa1_pga" -p1 < ${WORKDIR}/snes-sa1-reset.patch
    oe_runmake -C "$snes_static_sa1_pga" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-sa1-pga.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-sa1-pga-profile.tar.gz -C "$snes_static_sa1_pga"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -pthread" \
        oe_runmake -C "$snes_static_sa1_pga" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-sa1-pga.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_sa1_pga/libmagicbox-snes-static-sa1-pga.a" "${B}/"

    snes_static_spc_arcade="${WORKDIR}/snes-static-spc-arcade"
    install -d "$snes_static_spc_arcade"
    cp -a "${S}/." "$snes_static_spc_arcade/"
    patch --fuzz=0 -d "$snes_static_spc_arcade" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_spc_arcade" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_spc_arcade" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_spc_arcade" -p1 < ${WORKDIR}/snes-arcade-spc-polls.patch
    patch --fuzz=0 -d "$snes_static_spc_arcade" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    oe_runmake -C "$snes_static_spc_arcade" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-spc-arcade.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-spc-arcade-profile.tar.gz -C "$snes_static_spc_arcade"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_spc_arcade" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-spc-arcade.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_spc_arcade/libmagicbox-snes-static-spc-arcade.a" "${B}/"

    snes_static_fifa="${WORKDIR}/snes-static-fifa"
    install -d "$snes_static_fifa"
    cp -a "${S}/." "$snes_static_fifa/"
    patch --fuzz=0 -d "$snes_static_fifa" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_fifa" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_fifa" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_fifa" -p1 < ${WORKDIR}/snes-fifa-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_fifa" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    oe_runmake -C "$snes_static_fifa" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-fifa.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-fifa-profile.tar.gz -C "$snes_static_fifa"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_fifa" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-fifa.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_fifa/libmagicbox-snes-static-fifa.a" "${B}/"

    snes_static_wai="${WORKDIR}/snes-static-wai"
    install -d "$snes_static_wai"
    cp -a "${S}/." "$snes_static_wai/"
    patch --fuzz=0 -d "$snes_static_wai" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_wai" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_wai" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_wai" -p1 < ${WORKDIR}/snes-main-wai-cycle-dispatch.patch
    patch --fuzz=0 -d "$snes_static_wai" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    oe_runmake -C "$snes_static_wai" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-wai.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-wai-profile.tar.gz -C "$snes_static_wai"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_wai" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-wai.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_wai/libmagicbox-snes-static-wai.a" "${B}/"

    snes_static_madden="${WORKDIR}/snes-static-madden"
    install -d "$snes_static_madden"
    cp -a "${S}/." "$snes_static_madden/"
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-main-wai-cycle-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-madden-main-polls.patch
    patch --fuzz=0 -d "$snes_static_madden" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    oe_runmake -C "$snes_static_madden" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-madden.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-madden-profile.tar.gz -C "$snes_static_madden"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_madden" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-madden.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_madden/libmagicbox-snes-static-madden.a" "${B}/"

    snes_static_pal_bounded="${WORKDIR}/snes-static-pal-bounded"
    install -d "$snes_static_pal_bounded"
    cp -a "${S}/." "$snes_static_pal_bounded/"
    patch --fuzz=0 -d "$snes_static_pal_bounded" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_pal_bounded" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_bounded" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_bounded" -p1 < ${WORKDIR}/snes-pal-bounded-raster.patch
    oe_runmake -C "$snes_static_pal_bounded" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-pal-bounded.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-pal-bounded-profile.tar.gz -C "$snes_static_pal_bounded"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_pal_bounded" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-pal-bounded.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_pal_bounded/libmagicbox-snes-static-pal-bounded.a" "${B}/"

    snes_static_pal_theme_unoffset="${WORKDIR}/snes-static-pal-theme-unoffset"
    install -d "$snes_static_pal_theme_unoffset"
    cp -a "${S}/." "$snes_static_pal_theme_unoffset/"
    patch --fuzz=0 -d "$snes_static_pal_theme_unoffset" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_pal_theme_unoffset" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_theme_unoffset" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_theme_unoffset" -p1 < ${WORKDIR}/snes-pal-bounded-raster.patch
    patch --fuzz=0 -d "$snes_static_pal_theme_unoffset" -p1 < ${WORKDIR}/snes-pal-theme-unoffset.patch
    oe_runmake -C "$snes_static_pal_theme_unoffset" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-pal-theme-unoffset.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-pal-theme-unoffset-profile.tar.gz -C "$snes_static_pal_theme_unoffset"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_pal_theme_unoffset" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-pal-theme-unoffset.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_pal_theme_unoffset/libmagicbox-snes-static-pal-theme-unoffset.a" "${B}/"

    snes_static_pal_prime_goal="${WORKDIR}/snes-static-pal-prime-goal"
    install -d "$snes_static_pal_prime_goal"
    cp -a "${S}/." "$snes_static_pal_prime_goal/"
    patch --fuzz=0 -d "$snes_static_pal_prime_goal" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_pal_prime_goal" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_prime_goal" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_prime_goal" -p1 < ${WORKDIR}/snes-pal-bounded-raster.patch
    patch --fuzz=0 -d "$snes_static_pal_prime_goal" -p1 < ${WORKDIR}/snes-pal-prime-goal.patch
    oe_runmake -C "$snes_static_pal_prime_goal" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-pal-prime-goal.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-pal-prime-goal-profile.tar.gz -C "$snes_static_pal_prime_goal"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_pal_prime_goal" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-pal-prime-goal.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_pal_prime_goal/libmagicbox-snes-static-pal-prime-goal.a" "${B}/"

    snes_static_pal_dany="${WORKDIR}/snes-static-pal-dany"
    install -d "$snes_static_pal_dany"
    cp -a "${S}/." "$snes_static_pal_dany/"
    patch --fuzz=0 -d "$snes_static_pal_dany" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_pal_dany" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_dany" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_pal_dany" -p1 < ${WORKDIR}/snes-pal-bounded-raster.patch
    patch --fuzz=0 -d "$snes_static_pal_dany" -p1 < ${WORKDIR}/snes-pal-dany.patch
    oe_runmake -C "$snes_static_pal_dany" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-pal-dany.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-pal-dany-profile.tar.gz -C "$snes_static_pal_dany"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_pal_dany" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-pal-dany.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_pal_dany/libmagicbox-snes-static-pal-dany.a" "${B}/"

    snes_static_mystery="${WORKDIR}/snes-static-mystery"
    install -d "$snes_static_mystery"
    cp -a "${S}/." "$snes_static_mystery/"
    patch --fuzz=0 -d "$snes_static_mystery" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_mystery" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mystery" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mystery" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_mystery" -p1 < ${WORKDIR}/snes-mystery-colour-window-lines.patch
    oe_runmake -C "$snes_static_mystery" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-mystery.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-mystery-profile.tar.gz -C "$snes_static_mystery"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_mystery" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-mystery.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_mystery/libmagicbox-snes-static-mystery.a" "${B}/"

    snes_static_mode7_flight="${WORKDIR}/snes-static-mode7-flight"
    install -d "$snes_static_mode7_flight"
    cp -a "${S}/." "$snes_static_mode7_flight/"
    patch --fuzz=0 -d "$snes_static_mode7_flight" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_mode7_flight" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_flight" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_flight" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_mode7_flight" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    oe_runmake -C "$snes_static_mode7_flight" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-mode7-flight.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-mode7-flight-profile.tar.gz -C "$snes_static_mode7_flight"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_mode7_flight" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-mode7-flight.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_mode7_flight/libmagicbox-snes-static-mode7-flight.a" "${B}/"

    snes_static_f1gp_idle="${WORKDIR}/snes-static-f1gp-idle"
    install -d "$snes_static_f1gp_idle"
    cp -a "${S}/." "$snes_static_f1gp_idle/"
    patch --fuzz=0 -d "$snes_static_f1gp_idle" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_f1gp_idle" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_f1gp_idle" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_f1gp_idle" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_f1gp_idle" -p1 < ${WORKDIR}/snes-f1gp-idle.patch
    oe_runmake -C "$snes_static_f1gp_idle" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-f1gp-idle.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-f1gp-idle-profile.tar.gz -C "$snes_static_f1gp_idle"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_f1gp_idle" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-f1gp-idle.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_f1gp_idle/libmagicbox-snes-static-f1gp-idle.a" "${B}/"

    snes_static_flight_local="${WORKDIR}/snes-static-flight-local"
    install -d "$snes_static_flight_local"
    cp -a "${S}/." "$snes_static_flight_local/"
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    patch --fuzz=0 -d "$snes_static_flight_local" -p1 < ${WORKDIR}/snes-flight-local-raster.patch
    oe_runmake -C "$snes_static_flight_local" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-flight-local.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-flight-local-profile.tar.gz -C "$snes_static_flight_local"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_flight_local" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-flight-local.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_flight_local/libmagicbox-snes-static-flight-local.a" "${B}/"

    snes_static_jim_power_mode2_local="${WORKDIR}/snes-static-jim-power-mode2-local"
    install -d "$snes_static_jim_power_mode2_local"
    cp -a "${S}/." "$snes_static_jim_power_mode2_local/"
    patch --fuzz=0 -d "$snes_static_jim_power_mode2_local" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_jim_power_mode2_local" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_jim_power_mode2_local" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_jim_power_mode2_local" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_jim_power_mode2_local" -p1 < ${WORKDIR}/snes-jim-power-mode2-local.patch
    oe_runmake -C "$snes_static_jim_power_mode2_local" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-jim-power-mode2-local.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-jim-power-mode2-local-profile.tar.gz -C "$snes_static_jim_power_mode2_local"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_jim_power_mode2_local" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-jim-power-mode2-local.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_jim_power_mode2_local/libmagicbox-snes-static-jim-power-mode2-local.a" "${B}/"

    snes_static_mech_fixed_colour="${WORKDIR}/snes-static-mech-fixed-colour"
    install -d "$snes_static_mech_fixed_colour"
    cp -a "${S}/." "$snes_static_mech_fixed_colour/"
    patch --fuzz=0 -d "$snes_static_mech_fixed_colour" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_mech_fixed_colour" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mech_fixed_colour" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mech_fixed_colour" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_mech_fixed_colour" -p1 < ${WORKDIR}/snes-mech-fixed-colour.patch
    oe_runmake -C "$snes_static_mech_fixed_colour" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-mech-fixed-colour.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-mech-fixed-colour-profile.tar.gz -C "$snes_static_mech_fixed_colour"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_mech_fixed_colour" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-mech-fixed-colour.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_mech_fixed_colour/libmagicbox-snes-static-mech-fixed-colour.a" "${B}/"

    snes_static_scooby_sprite_window="${WORKDIR}/snes-static-scooby-sprite-window"
    install -d "$snes_static_scooby_sprite_window"
    cp -a "${S}/." "$snes_static_scooby_sprite_window/"
    patch --fuzz=0 -d "$snes_static_scooby_sprite_window" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_scooby_sprite_window" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_scooby_sprite_window" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_scooby_sprite_window" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_scooby_sprite_window" -p1 < ${WORKDIR}/snes-scooby-sprite-window.patch
    oe_runmake -C "$snes_static_scooby_sprite_window" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-scooby-sprite-window.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-scooby-sprite-window-profile.tar.gz -C "$snes_static_scooby_sprite_window"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_scooby_sprite_window" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-scooby-sprite-window.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_scooby_sprite_window/libmagicbox-snes-static-scooby-sprite-window.a" "${B}/"

    snes_static_sunset_bands="${WORKDIR}/snes-static-sunset-bands"
    install -d "$snes_static_sunset_bands"
    cp -a "${S}/." "$snes_static_sunset_bands/"
    patch --fuzz=0 -d "$snes_static_sunset_bands" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_sunset_bands" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_sunset_bands" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_sunset_bands" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_sunset_bands" -p1 < ${WORKDIR}/snes-sunset-bands.patch
    oe_runmake -C "$snes_static_sunset_bands" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-sunset-bands.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-sunset-bands-profile.tar.gz -C "$snes_static_sunset_bands"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_sunset_bands" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-sunset-bands.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_sunset_bands/libmagicbox-snes-static-sunset-bands.a" "${B}/"

    snes_static_toride_wram="${WORKDIR}/snes-static-toride-wram"
    install -d "$snes_static_toride_wram"
    cp -a "${S}/." "$snes_static_toride_wram/"
    patch --fuzz=0 -d "$snes_static_toride_wram" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_toride_wram" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_toride_wram" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_toride_wram" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_toride_wram" -p1 < ${WORKDIR}/snes-toride-wram.patch
    oe_runmake -C "$snes_static_toride_wram" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-toride-wram.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-toride-wram-profile.tar.gz -C "$snes_static_toride_wram"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_toride_wram" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-toride-wram.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_toride_wram/libmagicbox-snes-static-toride-wram.a" "${B}/"

    snes_static_crystal_beans_wram="${WORKDIR}/snes-static-crystal-beans-wram"
    install -d "$snes_static_crystal_beans_wram"
    cp -a "${S}/." "$snes_static_crystal_beans_wram/"
    patch --fuzz=0 -d "$snes_static_crystal_beans_wram" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_crystal_beans_wram" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_crystal_beans_wram" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_crystal_beans_wram" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_crystal_beans_wram" -p1 < ${WORKDIR}/snes-crystal-beans-wram.patch
    oe_runmake -C "$snes_static_crystal_beans_wram" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-crystal-beans-wram.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-crystal-beans-wram-profile.tar.gz -C "$snes_static_crystal_beans_wram"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_crystal_beans_wram" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-crystal-beans-wram.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_crystal_beans_wram/libmagicbox-snes-static-crystal-beans-wram.a" "${B}/"

    snes_static_gt_mode2="${WORKDIR}/snes-static-gt-mode2"
    install -d "$snes_static_gt_mode2"
    cp -a "${S}/." "$snes_static_gt_mode2/"
    patch --fuzz=0 -d "$snes_static_gt_mode2" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_gt_mode2" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_gt_mode2" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_gt_mode2" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_gt_mode2" -p1 < ${WORKDIR}/snes-gt-mode2-groups.patch
    oe_runmake -C "$snes_static_gt_mode2" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-gt-mode2.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-gt-mode2-profile.tar.gz -C "$snes_static_gt_mode2"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_gt_mode2" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-gt-mode2.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_gt_mode2/libmagicbox-snes-static-gt-mode2.a" "${B}/"

    snes_static_on_the_ball="${WORKDIR}/snes-static-on-the-ball"
    install -d "$snes_static_on_the_ball"
    cp -a "${S}/." "$snes_static_on_the_ball/"
    patch --fuzz=0 -d "$snes_static_on_the_ball" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_on_the_ball" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_on_the_ball" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_on_the_ball" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_on_the_ball" -p1 < ${WORKDIR}/snes-on-the-ball-backdrop.patch
    oe_runmake -C "$snes_static_on_the_ball" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-on-the-ball.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-on-the-ball-profile.tar.gz -C "$snes_static_on_the_ball"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_on_the_ball" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-on-the-ball.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_on_the_ball/libmagicbox-snes-static-on-the-ball.a" "${B}/"

    snes_static_bowling="${WORKDIR}/snes-static-bowling"
    install -d "$snes_static_bowling"
    cp -a "${S}/." "$snes_static_bowling/"
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    patch --fuzz=0 -d "$snes_static_bowling" -p1 < ${WORKDIR}/snes-wizardry-bowling-cpu.patch
    oe_runmake -C "$snes_static_bowling" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-bowling.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-bowling-profile.tar.gz -C "$snes_static_bowling"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_bowling" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-bowling.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_bowling/libmagicbox-snes-static-bowling.a" "${B}/"

    snes_static_great_battle="${WORKDIR}/snes-static-great-battle"
    install -d "$snes_static_great_battle"
    cp -a "${S}/." "$snes_static_great_battle/"
    patch --fuzz=0 -d "$snes_static_great_battle" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_great_battle" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_great_battle" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_great_battle" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_great_battle" -p1 < ${WORKDIR}/snes-great-battle-v-colour-cpu.patch
    oe_runmake -C "$snes_static_great_battle" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-great-battle.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-great-battle-profile.tar.gz -C "$snes_static_great_battle"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_great_battle" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-great-battle.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_great_battle/libmagicbox-snes-static-great-battle.a" "${B}/"

    snes_static_xmen="${WORKDIR}/snes-static-xmen"
    install -d "$snes_static_xmen"
    cp -a "${S}/." "$snes_static_xmen/"
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    patch --fuzz=0 -d "$snes_static_xmen" -p1 < ${WORKDIR}/snes-xmen-spc-wait.patch
    oe_runmake -C "$snes_static_xmen" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-xmen.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-xmen-profile.tar.gz -C "$snes_static_xmen"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_xmen" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-xmen.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_xmen/libmagicbox-snes-static-xmen.a" "${B}/"

    snes_static_mode7_turrican="${WORKDIR}/snes-static-mode7-turrican"
    install -d "$snes_static_mode7_turrican"
    cp -a "${S}/." "$snes_static_mode7_turrican/"
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    patch --fuzz=0 -d "$snes_static_mode7_turrican" -p1 < ${WORKDIR}/snes-mode7-turrican-bands.patch
    oe_runmake -C "$snes_static_mode7_turrican" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-mode7-turrican.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-mode7-turrican-profile.tar.gz -C "$snes_static_mode7_turrican"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_mode7_turrican" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-mode7-turrican.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_mode7_turrican/libmagicbox-snes-static-mode7-turrican.a" "${B}/"

    snes_static_mode7_stadium="${WORKDIR}/snes-static-mode7-stadium"
    install -d "$snes_static_mode7_stadium"
    cp -a "${S}/." "$snes_static_mode7_stadium/"
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-mode7-flight.patch
    patch --fuzz=0 -d "$snes_static_mode7_stadium" -p1 < ${WORKDIR}/snes-mode7-stadium-polls.patch
    oe_runmake -C "$snes_static_mode7_stadium" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-mode7-stadium.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-mode7-stadium-profile.tar.gz -C "$snes_static_mode7_stadium"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_mode7_stadium" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-mode7-stadium.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_mode7_stadium/libmagicbox-snes-static-mode7-stadium.a" "${B}/"

    snes_static_madden96_field="${WORKDIR}/snes-static-madden96-field"
    install -d "$snes_static_madden96_field"
    cp -a "${S}/." "$snes_static_madden96_field/"
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-main-wai-cycle-dispatch.patch
    patch --fuzz=0 -d "$snes_static_madden96_field" -p1 < ${WORKDIR}/snes-madden96-field.patch
    oe_runmake -C "$snes_static_madden96_field" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-madden96-field.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-madden96-field-profile.tar.gz -C "$snes_static_madden96_field"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_madden96_field" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-madden96-field.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_madden96_field/libmagicbox-snes-static-madden96-field.a" "${B}/"

    snes_static_f1roc="${WORKDIR}/snes-static-f1roc"
    install -d "$snes_static_f1roc"
    cp -a "${S}/." "$snes_static_f1roc/"
    patch --fuzz=0 -d "$snes_static_f1roc" -p1 < ${WORKDIR}/snes-raster-spc.patch
    patch --fuzz=0 -d "$snes_static_f1roc" -p1 < ${WORKDIR}/snes-castlevania-main-dispatch.patch
    patch --fuzz=0 -d "$snes_static_f1roc" -p1 < ${WORKDIR}/snes-arcade-main-poll-dispatch.patch
    patch --fuzz=0 -d "$snes_static_f1roc" -p1 < ${WORKDIR}/snes-raster-mode2-four.patch
    patch --fuzz=0 -d "$snes_static_f1roc" -p1 < ${WORKDIR}/snes-mode7-horizontal-texture.patch
    oe_runmake -C "$snes_static_f1roc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 TARGET=libmagicbox-snes-static-f1roc.a clean
    tar -xzf ${WORKDIR}/snes-pgo-static-f1roc-profile.tar.gz -C "$snes_static_f1roc"
    CFLAGS="${CFLAGS} -mno-shared -fno-pic -fno-PIE -mplt -D_GNU_SOURCE -DMB_RASTER_TRACK_VRAM -DMB_RASTER_DEFER_FINAL -DMB_RASTER_PIN_WORKER -DMB_RASTER_REUSE_OBJECTS -DMB_RASTER_REUSE_FRAME -pthread" \
        oe_runmake -C "$snes_static_f1roc" platform=unix LOAD_FROM_MEMORY=1 CC="${CC}" AR="${AR}" GIT_VERSION=-a79dfe9 \
        STATIC_LINKING=1 fpic= TARGET=libmagicbox-snes-static-f1roc.a \
        MAGICBOX_SNES_OPT="-O3 -fno-semantic-interposition -fprofile-use -fprofile-correction -Werror=missing-profile -Werror=coverage-mismatch"
    cp "$snes_static_f1roc/libmagicbox-snes-static-f1roc.a" "${B}/"
}

do_install() {
    install -d ${D}${libdir}/magicbox/games
    install -m 0755 snes9x2005_libretro.so ${D}${libdir}/magicbox/games/snes_libretro.so
    install -m 0755 snespgo_libretro.so ${D}${libdir}/magicbox/games/snespgo_libretro.so
    install -m 0755 snesreuse_libretro.so ${D}${libdir}/magicbox/games/snesreuse_libretro.so
    install -m 0755 snespacked_libretro.so ${D}${libdir}/magicbox/games/snespacked_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-52
    install -m 0755 snesraster_libretro.so ${D}${libdir}/magicbox/games/snes-raster-52/snes_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster
    install -m 0755 snesraster_libretro.so ${D}${libdir}/magicbox/games/snes-raster/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster/snespgo_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-startup
    ln -s ../snes-raster/snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-startup/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-startup/snespgo_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-reserve
    ln -s ../snes-raster/snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-reserve/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-reserve/snespgo_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-frames
    install -m 0755 snesframes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-frames/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-frames/snespgo_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-spc
    install -m 0755 snesrasterspc_libretro.so ${D}${libdir}/magicbox/games/snes-raster-spc/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-spc/snespgo_libretro.so
    install -d ${D}${libdir}/magicbox/games/snes-raster-spc-reserve
    install -d ${D}${libdir}/magicbox/games/snes-raster-peace
    install -m 0755 snespeace_libretro.so ${D}${libdir}/magicbox/games/snes-raster-peace/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-peace/snespgo_libretro.so
    ln -s ../snes-raster-spc/snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-spc-reserve/snes_libretro.so
    ln -s snes_libretro.so ${D}${libdir}/magicbox/games/snes-raster-spc-reserve/snespgo_libretro.so
    install -m 0644 libmagicbox-snes-static.a ${D}${libdir}/libmagicbox-snes-static.a
    install -m 0644 libmagicbox-snes-static-spc.a ${D}${libdir}/libmagicbox-snes-static-spc.a
    install -m 0644 libmagicbox-snes-static-sa1.a ${D}${libdir}/libmagicbox-snes-static-sa1.a
    install -m 0644 libmagicbox-snes-static-sa1-parallel.a ${D}${libdir}/libmagicbox-snes-static-sa1-parallel.a
    install -m 0644 libmagicbox-snes-static-power-rangers.a ${D}${libdir}/libmagicbox-snes-static-power-rangers.a
    install -m 0644 libmagicbox-snes-static-sa1-pga.a ${D}${libdir}/libmagicbox-snes-static-sa1-pga.a
    install -m 0644 libmagicbox-snes-static-spc-arcade.a ${D}${libdir}/libmagicbox-snes-static-spc-arcade.a
    install -m 0644 libmagicbox-snes-static-fifa.a ${D}${libdir}/libmagicbox-snes-static-fifa.a
    install -m 0644 libmagicbox-snes-static-wai.a ${D}${libdir}/libmagicbox-snes-static-wai.a
    install -m 0644 libmagicbox-snes-static-madden.a ${D}${libdir}/libmagicbox-snes-static-madden.a
    install -m 0644 libmagicbox-snes-static-pal-bounded.a ${D}${libdir}/libmagicbox-snes-static-pal-bounded.a
    install -m 0644 libmagicbox-snes-static-pal-dany.a ${D}${libdir}/libmagicbox-snes-static-pal-dany.a
    install -m 0644 libmagicbox-snes-static-pal-prime-goal.a ${D}${libdir}/libmagicbox-snes-static-pal-prime-goal.a
    install -m 0644 libmagicbox-snes-static-pal-theme-unoffset.a ${D}${libdir}/libmagicbox-snes-static-pal-theme-unoffset.a
    install -m 0644 libmagicbox-snes-static-mystery.a ${D}${libdir}/libmagicbox-snes-static-mystery.a
    install -m 0644 libmagicbox-snes-static-mode7-flight.a ${D}${libdir}/libmagicbox-snes-static-mode7-flight.a
    install -m 0644 libmagicbox-snes-static-f1gp-idle.a ${D}${libdir}/libmagicbox-snes-static-f1gp-idle.a
    install -m 0644 libmagicbox-snes-static-flight-local.a ${D}${libdir}/libmagicbox-snes-static-flight-local.a
    install -m 0644 libmagicbox-snes-static-jim-power-mode2-local.a ${D}${libdir}/libmagicbox-snes-static-jim-power-mode2-local.a
    install -m 0644 libmagicbox-snes-static-mech-fixed-colour.a ${D}${libdir}/libmagicbox-snes-static-mech-fixed-colour.a
    install -m 0644 libmagicbox-snes-static-scooby-sprite-window.a ${D}${libdir}/libmagicbox-snes-static-scooby-sprite-window.a
    install -m 0644 libmagicbox-snes-static-sunset-bands.a ${D}${libdir}/libmagicbox-snes-static-sunset-bands.a
    install -m 0644 libmagicbox-snes-static-toride-wram.a ${D}${libdir}/libmagicbox-snes-static-toride-wram.a
    install -m 0644 libmagicbox-snes-static-crystal-beans-wram.a ${D}${libdir}/libmagicbox-snes-static-crystal-beans-wram.a
    install -m 0644 libmagicbox-snes-static-gt-mode2.a ${D}${libdir}/libmagicbox-snes-static-gt-mode2.a
    install -m 0644 libmagicbox-snes-static-on-the-ball.a ${D}${libdir}/libmagicbox-snes-static-on-the-ball.a
    install -m 0644 libmagicbox-snes-static-bowling.a ${D}${libdir}/libmagicbox-snes-static-bowling.a
    install -m 0644 libmagicbox-snes-static-great-battle.a ${D}${libdir}/libmagicbox-snes-static-great-battle.a
    install -m 0644 libmagicbox-snes-static-xmen.a ${D}${libdir}/libmagicbox-snes-static-xmen.a
    install -m 0644 libmagicbox-snes-static-mode7-turrican.a ${D}${libdir}/libmagicbox-snes-static-mode7-turrican.a
    install -m 0644 libmagicbox-snes-static-mode7-stadium.a ${D}${libdir}/libmagicbox-snes-static-mode7-stadium.a
    install -m 0644 libmagicbox-snes-static-madden96-field.a ${D}${libdir}/libmagicbox-snes-static-madden96-field.a
    install -m 0644 libmagicbox-snes-static-f1roc.a ${D}${libdir}/libmagicbox-snes-static-f1roc.a
}

FILES_${PN} = "${libdir}/magicbox/games/snes_libretro.so ${libdir}/magicbox/games/snespgo_libretro.so ${libdir}/magicbox/games/snesreuse_libretro.so ${libdir}/magicbox/games/snespacked_libretro.so ${libdir}/magicbox/games/snes-raster-52/snes_libretro.so ${libdir}/magicbox/games/snes-raster/snes_libretro.so ${libdir}/magicbox/games/snes-raster/snespgo_libretro.so ${libdir}/magicbox/games/snes-raster-startup/snes_libretro.so ${libdir}/magicbox/games/snes-raster-startup/snespgo_libretro.so ${libdir}/magicbox/games/snes-raster-reserve/snes_libretro.so ${libdir}/magicbox/games/snes-raster-reserve/snespgo_libretro.so ${libdir}/magicbox/games/snes-raster-frames/snes_libretro.so ${libdir}/magicbox/games/snes-raster-frames/snespgo_libretro.so"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-spc/snes_libretro.so ${libdir}/magicbox/games/snes-raster-spc/snespgo_libretro.so"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-spc-reserve/snes_libretro.so ${libdir}/magicbox/games/snes-raster-spc-reserve/snespgo_libretro.so"
FILES_${PN} += "${libdir}/magicbox/games/snes-raster-peace/snes_libretro.so ${libdir}/magicbox/games/snes-raster-peace/snespgo_libretro.so"

# These .so symlinks are runtime libretro loader aliases for the packaged cores.
INSANE_SKIP_${PN}_append = " dev-so"
