/* Native Mega Drive software frame extension. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_MEGADRIVE_FRAME_LEASE_H
#define MAGICBOX_MEGADRIVE_FRAME_LEASE_H

#include <stddef.h>

#define MAGICBOX_MEGADRIVE_SOFTWARE_FRAME 0x4d420101U

typedef struct {
    size_t bytes;
    size_t prefix;
    void *pixels;
} MagicBoxMegaDriveSoftwareFrame;

#endif
