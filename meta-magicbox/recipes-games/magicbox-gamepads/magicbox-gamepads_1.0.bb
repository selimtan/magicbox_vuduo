SUMMARY = "Native USB XInput gamepad driver for original Vu Duo"
LICENSE = "GPLv2+"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6"
inherit module
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox1"
SRC_URI = "file://Makefile file://magicbox-gamepads.conf"
S = "${WORKDIR}"
EXTRA_OEMAKE += "KERNEL_SRC=${STAGING_KERNEL_DIR} KERNEL_PATH=${STAGING_KERNEL_DIR}"
RDEPENDS_${PN} += "kernel-module-magicbox-xpad"
FILES_${PN} += "${sysconfdir}/modules-load.d/magicbox-gamepads.conf"

do_compile_prepend() {
    # Build the pinned receiver kernel's driver, never a module from another box.
    install -m 0644 ${STAGING_KERNEL_DIR}/drivers/input/joystick/xpad.c ${S}/xpad.c
    # Linux 3.9 xpad used the pre-specification X/Y labels. Correct its event
    # geometry so physical west/east/north/south agrees with generic HID pads.
    sed -i -e 's/BTN_X/MB_OLD_BTN_X/g' -e 's/BTN_Y/BTN_X/g' -e 's/MB_OLD_BTN_X/BTN_Y/g' ${S}/xpad.c
}
do_install_append() {
    install -d ${D}${sysconfdir}/modules-load.d
    install -m 0644 ${WORKDIR}/magicbox-gamepads.conf ${D}${sysconfdir}/modules-load.d/
}
