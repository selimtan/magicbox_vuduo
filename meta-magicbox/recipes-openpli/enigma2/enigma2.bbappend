FILESEXTRAPATHS_prepend := "${THISDIR}/files:"
ENIGMA2_BRANCH = "release-9.2"
SRCREV = "65dc39356b2863915745176a16a562ec1aa366b4"
# reporefs.conf defines a pn override; plain SRCREV alone does not override it.
SRCREV_pn-enigma2 = "65dc39356b2863915745176a16a562ec1aa366b4"
SRC_URI += "file://magicbox-native.patch file://magicbox"
# The readable snapshot now contains reviewed PNG/MPEG branding replacements.
# quilt/patch cannot apply Git binary diffs; git applies the complete snapshot.
PATCHTOOL = "git"
DEPENDS += "json-c curl zlib"
# Python is retained only as an upstream shared-library ABI dependency.
PYTHON_RDEPS = ""
RRECOMMENDS_${PN}_remove = "${PYTHON_PN}-sendfile hotplug-e2-helper enigma2-plugin-skins-pli-hd"
FULL_OPTIMIZATION = "${O2_OPT}"
PR_append = ".magicbox55"
CRASHADDR = "Magic Box OS support"
PKGV = "${PYTHON_BASEVERSION}+git${GITPKGV}+magicbox2.0.0"


do_install_append() {
    install -d ${D}${datadir}/enigma2/magicbox/assets/picons ${D}${datadir}/enigma2/MagicBox
    install -d ${D}${datadir}/enigma2/magicbox/assets/radio-logos
    install -m 0644 ${WORKDIR}/magicbox/channels.json ${WORKDIR}/magicbox/games.json ${WORKDIR}/magicbox/radio.json ${D}${datadir}/enigma2/magicbox/
    install -m 0644 ${WORKDIR}/magicbox/assets/*.jpg ${WORKDIR}/magicbox/assets/*.ttf ${WORKDIR}/magicbox/assets/OFL.txt ${D}${datadir}/enigma2/magicbox/assets/
    install -m 0644 ${WORKDIR}/magicbox/assets/*.svg ${D}${datadir}/enigma2/magicbox/assets/
    install -m 0644 ${WORKDIR}/magicbox/assets/picons/*.png ${D}${datadir}/enigma2/magicbox/assets/picons/
    install -m 0644 ${WORKDIR}/magicbox/assets/radio-logos/*.png ${D}${datadir}/enigma2/magicbox/assets/radio-logos/
    install -m 0644 ${WORKDIR}/magicbox/skin.xml ${D}${datadir}/enigma2/MagicBox/skin.xml
}
FILES_${PN} += "${datadir}/enigma2/magicbox ${datadir}/enigma2/MagicBox"
