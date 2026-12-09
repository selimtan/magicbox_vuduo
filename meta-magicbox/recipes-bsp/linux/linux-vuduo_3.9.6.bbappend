# Games are stored as a read-only XZ SquashFS on the original Duo.
KERNEL_CONFIG_COMMAND_prepend_vuduo = "'${S}/scripts/config' --file '${B}/.config' --enable SQUASHFS_XZ; "
