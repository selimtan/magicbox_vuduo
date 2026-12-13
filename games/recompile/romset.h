/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include "game_info.h"
#include "machine/romset.h"
#include <cstdio>
#include <stdexcept>

namespace MagicBoxRecompile {
inline cps2recomp::RomList romList() {
    using namespace cps2recomp;
#ifdef GAME_BOARD
    constexpr auto board = GAME_BOARD;
#else
    constexpr auto board = "";
#endif
#ifdef GAME_CPS_B
    constexpr auto cpsB = GAME_CPS_B;
#else
    constexpr auto cpsB = "";
#endif
#ifdef GAME_KEY
    constexpr auto key = GAME_KEY;
#else
    constexpr auto key = "";
#endif
    auto list = ParseRomList(GAME_PROGRAM, GAME_GRAPHICS, GAME_SOUND_PROGRAM,
                             GAME_SAMPLES, key, GAME_ROM_SET, "", board, cpsB);
#ifdef GAME_GFX_MAP
    if (!ParseGfxMap(GAME_GFX_MAP, list.board))
        throw std::runtime_error("Invalid CPS graphics mapper");
#endif
#ifdef GAME_CPU_CLOCK
    list.board.cpuClock = std::stoi(GAME_CPU_CLOCK);
#endif
#ifdef GAME_DIP
    unsigned a, b, c;
    if (std::sscanf(GAME_DIP, "%x %x %x", &a, &b, &c) != 3 || a > 255 || b > 255 || c > 255)
        throw std::runtime_error("Invalid CPS DIP settings");
    list.board.dip[0] = a;
    list.board.dip[1] = b;
    list.board.dip[2] = c;
#endif
    return list;
}
}
