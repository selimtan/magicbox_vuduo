# Human-readable identity must not depend on the upstream distro defaults.
PR_append = ".magicbox1"
do_install_append() {
    printf 'Magic Box OS 2.0.0 \\n \\l\n\n' > ${D}${sysconfdir}/issue
    printf 'Magic Box OS 2.0.0 %%h\n\n' > ${D}${sysconfdir}/issue.net
}
