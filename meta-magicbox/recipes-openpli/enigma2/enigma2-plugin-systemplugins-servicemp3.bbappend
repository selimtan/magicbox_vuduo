# Keep pending IPTV connection cancellation off the multi-second state wait.
SRCREV = "bdb5a908276b69a913ca50cb8c274d1b5977ad82"
PR_append = ".magicbox4"
FILESEXTRAPATHS_prepend := "${THISDIR}/files:"
SRC_URI += "file://magicbox-stream-cancel.patch"

# The native application dlopens the C++ service factory directly.
# No PluginDescriptor/Python launcher is installed in the native image.
do_install_append() {
    find ${D}${libdir}/enigma2/python/Plugins/SystemPlugins/ServiceMP3 -type f \( -name '*.py' -o -name '*.pyc' -o -name '*.pyo' \) -delete
}
