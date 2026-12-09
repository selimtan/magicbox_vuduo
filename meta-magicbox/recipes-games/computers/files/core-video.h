/* Native core video extension. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_CORE_VIDEO_H
#define MAGICBOX_CORE_VIDEO_H
#include <stdint.h>
#include <stddef.h>
#define MAGICBOX_ENVIRONMENT_INDEXED_VIDEO 0x4d420100U
typedef void (*MagicBoxIndexedVideo)(const void *pixels,unsigned width,unsigned height,
                                    size_t pitch,const uint32_t *argb,unsigned colors);
#endif
