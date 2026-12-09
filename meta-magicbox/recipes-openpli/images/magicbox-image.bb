require recipes-openpli/images/openpli-enigma2-image.bb

SUMMARY = "Magic Box OS 2.0 for the original Vu+ Duo, native Enigma2 home"
DISTRO_NAME = "magicbox"
DISTRO_VERSION = "2.0.0"
IMAGE_BASENAME = "magicbox"
IMAGE_INSTALL_remove = "distro-feed-configs 3rd-party-feed-configs openpli-bootlogo"
IMAGE_INSTALL += "magicbox-config magicbox-bootlogo os-release"

# The native Enigma2 build no longer supplies these built-in Python plugins.
IMAGE_INSTALL_remove += " \
    enigma2-plugin-extensions-cutlisteditor \
    enigma2-plugin-extensions-graphmultiepg \
    enigma2-plugin-extensions-mediaplayer \
    enigma2-plugin-extensions-mediascanner \
    enigma2-plugin-extensions-pictureplayer \
    enigma2-plugin-systemplugins-commoninterfaceassignment \
    enigma2-plugin-systemplugins-fastscan \
    enigma2-plugin-systemplugins-hdmicec \
    enigma2-plugin-systemplugins-hotplug \
    enigma2-plugin-systemplugins-osd3dsetup \
    enigma2-plugin-systemplugins-osdpositionsetup \
    enigma2-plugin-systemplugins-positionersetup \
    enigma2-plugin-systemplugins-satfinder \
    enigma2-plugin-systemplugins-videomode \
    enigma2-plugin-systemplugins-videotune \
    enigma2-plugin-systemplugins-wirelesslan \
"
# The upstream package-index task depends on building a stock OpenPLi image.
# Our feed is collected from this image's exact manifest after verification.
DEPENDS_remove = "package-index"
IMAGE_LINGUAS = "en-gb tr-tr"
IMAGE_LOCALES_ARCHIVE = "0"

python magicbox_limit_languages() {
    import os
    import shutil

    root = os.path.realpath(d.getVar('IMAGE_ROOTFS'))
    locale_roots = [os.path.join(root, value.lstrip('/'), 'locale')
                    for value in (d.getVar('libdir'), d.getVar('datadir'))]
    baseline = {'fake', 'C', 'C.utf8', 'C.UTF-8', 'POSIX'}

    def required_baseline(path):
        return os.path.dirname(path) == locale_roots[0] and os.path.basename(path) in baseline

    def supported(name):
        return name.lower().split('.')[0].replace('-', '_').split('_')[0] in ('en', 'tr')

    def remove(path):
        # The image root is private build output; never follow external links.
        if os.path.commonpath([root, os.path.realpath(os.path.dirname(path))]) != root:
            bb.fatal('Locale path escaped the image root')
        if os.path.islink(path) or not os.path.isdir(path):
            os.unlink(path)
        else:
            shutil.rmtree(path)

    for base, directories, files in os.walk(root, followlinks=False, topdown=False):
        if 'LC_MESSAGES' in directories and not supported(os.path.basename(base)):
            if required_baseline(base):
                continue
            remove(base)
    for parent in locale_roots:
        if not os.path.isdir(parent):
            continue
        for name in os.listdir(parent):
            path = os.path.join(parent, name)
            if (os.path.isdir(path) or os.path.islink(path)) and not supported(name):
                if not required_baseline(path):
                    remove(path)
    # Assert the final filesystem policy before mkfs, including plugin catalogs.
    for base, directories, files in os.walk(root, followlinks=False):
        if 'LC_MESSAGES' in directories and not supported(os.path.basename(base)):
            if not required_baseline(base):
                bb.fatal('An unrequested UI language remains in the image')
    for language in ('en', 'tr'):
        catalog = os.path.join(root, d.getVar('datadir').lstrip('/'), 'enigma2/po', language, 'LC_MESSAGES/enigma2.mo')
        if not os.path.isfile(catalog):
            bb.fatal('A requested Enigma2 translation catalog is absent: ' + language)
}

magicbox_verify_rootfs() {
    test -e ${IMAGE_ROOTFS}${bindir}/enigma2 || bbfatal "Native Enigma2 is absent"
    test -f ${IMAGE_ROOTFS}${datadir}/magicbox/games/bios/amiga/kick13.rom || bbfatal "Built-in Kickstart 1.3 is absent"
    test -f ${IMAGE_ROOTFS}${datadir}/magicbox/games/bios/amiga/kick20.rom || bbfatal "Built-in Kickstart 2.04 is absent"
    test ! -L ${IMAGE_ROOTFS}${datadir}/magicbox/games/bios/amiga || bbfatal "Kickstart must be stored in the OS rootfs"
    echo 'ee05862d8102a08436ac4056da7d549db31625c7d47b24dfb7b3c9a5c113ca53  ${IMAGE_ROOTFS}${datadir}/magicbox/games/bios/amiga/kick13.rom' | sha256sum -c - || bbfatal "Built-in Kickstart 1.3 differs"
    echo 'd0b70e8a1772614b897f92c33cb299bed3fc8e3de488fc12f67f97fc2486eb79  ${IMAGE_ROOTFS}${datadir}/magicbox/games/bios/amiga/kick20.rom' | sha256sum -c - || bbfatal "Built-in Kickstart 2.04 differs"
    test -e ${IMAGE_ROOTFS}${datadir}/enigma2/magicbox/channels.json || bbfatal "TV catalog is absent"
    test ! -d ${IMAGE_ROOTFS}${libdir}/enigma2/python/Plugins/Extensions/MagicBox || bbfatal "Legacy MagicBox plugin must not be in this image"
    test ! -e ${IMAGE_ROOTFS}${sysconfdir}/enigma2/magicbox-iptv/account.json || bbfatal "A private IPTV account entered the generic image"
    test ! -e ${IMAGE_ROOTFS}${sysconfdir}/enigma2/magicbox-nostalji/account.json || bbfatal "A private Nostalji TV account entered the generic image"
    test ! -e ${IMAGE_ROOTFS}${sysconfdir}/enigma2/magicbox-media/resume.json || bbfatal "Private media positions entered the generic image"
    test ! -e ${IMAGE_ROOTFS}${sysconfdir}/enigma2/magicbox-favorites/favorites.json || bbfatal "Private favorites entered the generic image"
    grep -qx 'config.misc.initialchannelselection=False' ${IMAGE_ROOTFS}${sysconfdir}/enigma2/settings || bbfatal "The native home must not launch the legacy first-channel selector"
    grep -aq 'MagicBoxHomeActions' ${IMAGE_ROOTFS}${bindir}/enigma2 || bbfatal "Native home widget is absent from the Enigma2 binary"
    if grep -r -E '^[[:space:]]*src(/gz)?[[:space:]].*(openpli|downloads\.openpli)' ${IMAGE_ROOTFS}${sysconfdir}/opkg*; then
        bbfatal "An upstream update feed remains enabled"
    fi
    actual_feeds=$(grep -rh -E '^[[:space:]]*src(/gz)?[[:space:]]' ${IMAGE_ROOTFS}${sysconfdir}/opkg* | awk '{print $3}' | sort)
    expected_feeds=$(printf '%s\n' 'https://45.87.174.241:8448/feeds/magicbox-2/vuduo/all' 'https://45.87.174.241:8448/feeds/magicbox-2/vuduo/mips32el' 'https://45.87.174.241:8448/feeds/magicbox-2/vuduo/vuduo' | sort)
    test "$actual_feeds" = "$expected_feeds" || bbfatal "The image must contain exactly the three Magic Box update feeds"
    cat ${IMAGE_ROOTFS}${datadir}/ca-certificates/magicbox/updates.crt >> ${IMAGE_ROOTFS}${sysconfdir}/ssl/certs/ca-certificates.crt
}
ROOTFS_POSTPROCESS_COMMAND += "magicbox_limit_languages; magicbox_verify_rootfs; "

# Check product-facing identity and the exact reviewed still pictures before mkfs.
python magicbox_verify_branding() {
    import json
    import runpy
    script = bb.utils.which(d.getVar('BBPATH'), 'lib/magicbox_branding.py')
    manifest = bb.utils.which(d.getVar('BBPATH'), 'conf/branding.json')
    if not script or not manifest:
        bb.fatal('Magic Box OS branding audit inputs are absent')
    with open(manifest) as source:
        expected = json.load(source)
    try:
        runpy.run_path(script)['verify'](d.getVar('IMAGE_ROOTFS'), expected)
    except (ValueError, OSError) as error:
        bb.fatal(str(error))
}
do_rootfs[file-checksums] += "${@bb.utils.which(d.getVar('BBPATH'), 'lib/magicbox_branding.py')}:True ${@bb.utils.which(d.getVar('BBPATH'), 'conf/branding.json')}:True"
ROOTFS_POSTPROCESS_COMMAND += "magicbox_verify_branding; "

# Native C++ Games and private built-in Kickstart; game disks stay on user storage.
IMAGE_INSTALL_append = " magicbox-games magicbox-amiga-firmware"


# The original Duo root partition has 944 physical eraseblocks.
DEPENDS_append_vuduo = " squashfs-tools-native"
IMAGE_INSTALL_append_vuduo = " kernel-module-squashfs"
MKUBIFS_ARGS_vuduo = "-m 2048 -e 126976 -c 944 -F -x zlib"

python magicbox_pack_game_files() {
    import runpy

    script = bb.utils.which(d.getVar('BBPATH'), 'lib/magicbox_pack_game_files.py')
    if not script:
        bb.fatal('The Magic Box Games packaging helper is absent')
    try:
        runpy.run_path(script)['pack'](
            d.getVar('IMAGE_ROOTFS'),
            d.getVar('STAGING_SBINDIR_NATIVE') + '/mksquashfs',
            d.getVar('T') + '/packed-games-manifest.json',
        )
    except Exception as error:
        bb.fatal('Could not package the Magic Box Games files: %s' % error)
}
do_rootfs[file-checksums] += "${@bb.utils.which(d.getVar('BBPATH'), 'lib/magicbox_pack_game_files.py')}:True"
ROOTFS_POSTPROCESS_COMMAND_append_vuduo = " magicbox_pack_game_files; "
