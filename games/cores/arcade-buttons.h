/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_ARCADE_BUTTONS_H
#define MAGICBOX_ARCADE_BUTTONS_H

#include "libretro.h"
#include <cstring>

namespace MagicBoxArcade {
// The libretro IDs describe positions on a RetroPad. Magic Box labels
// those positions X, A, Y, B, LB and RB on an Xbox-style controller.
constexpr unsigned ActionButtons[] = {
    RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_B,
    RETRO_DEVICE_ID_JOYPAD_X, RETRO_DEVICE_ID_JOYPAD_A,
    RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R
};

inline unsigned actionNumber(const char *info) {
    if (!info || std::strlen(info) != 9 || (info[0] != 'p' && info[0] != 'P') ||
        info[1] < '1' || info[1] > '5' || std::strncmp(info + 2, " fire ", 6) ||
        info[8] < '1' || info[8] > '6')
        return 0;
    return info[8] - '0';
}
}
#endif
