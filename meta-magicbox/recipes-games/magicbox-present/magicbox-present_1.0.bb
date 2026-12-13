SUMMARY = "Original Vu Duo hardware-acknowledged native game presenter"
LICENSE = "GPLv2"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6"
inherit module
COMPATIBLE_MACHINE = "vuduo"
PR = "r0.magicbox28"
SRC_URI = "file://magicbox_present.c file://present_protocol.h file://present_sequence.h file://present-ack-history.h file://scanlines.h file://scart-240p.h file://scart-240p-profile.h file://Makefile"
S = "${WORKDIR}"
EXTRA_OEMAKE += "KERNEL_SRC=${STAGING_KERNEL_DIR} KERNEL_PATH=${STAGING_KERNEL_DIR}"
