SUMMARY = "Built-in Amiga Kickstart firmware from private image inputs"
LICENSE = "CLOSED"
PR = "r0.magicbox1"
COMPATIBLE_MACHINE = "vuduo"

# Configure this absolute directory in the builder's local.conf. Firmware bytes
# must never be copied into this public layer or downloaded during game launch.
MAGICBOX_PRIVATE_FIRMWARE_DIR ?= "${TOPDIR}/private-firmware/amiga"
FILESEXTRAPATHS_prepend := "${MAGICBOX_PRIVATE_FIRMWARE_DIR}:"
SRC_URI = "file://kick13.rom file://kick20.rom"
S = "${WORKDIR}"
B = "${S}"

python do_compile() {
    import hashlib
    import os
    expected = {
        'kick13.rom': (262144, 'ee05862d8102a08436ac4056da7d549db31625c7d47b24dfb7b3c9a5c113ca53'),
        'kick20.rom': (524288, 'd0b70e8a1772614b897f92c33cb299bed3fc8e3de488fc12f67f97fc2486eb79'),
    }
    for name, (size, checksum) in expected.items():
        path = os.path.join(d.getVar('WORKDIR'), name)
        with open(path, 'rb') as source:
            data = source.read()
        if len(data) != size or hashlib.sha256(data).hexdigest() != checksum:
            bb.fatal('The private Kickstart image input differs: ' + name)
}

do_install() {
    install -d ${D}${datadir}/magicbox/games/bios/amiga
    install -m 0444 ${WORKDIR}/kick13.rom ${D}${datadir}/magicbox/games/bios/amiga/kick13.rom
    install -m 0444 ${WORKDIR}/kick20.rom ${D}${datadir}/magicbox/games/bios/amiga/kick20.rom
}
FILES_${PN} = "${datadir}/magicbox/games/bios/amiga"
# Local image component; public update feeds must exclude this recipe.
