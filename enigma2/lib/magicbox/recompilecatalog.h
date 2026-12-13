/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_RECOMPILECATALOG_H
#define MAGICBOX_RECOMPILECATALOG_H

#include <string>
#include <string_view>

namespace MagicBoxRecompile {
inline constexpr char Category[] = "recompile";
inline constexpr char Title[] = "Recompile";

struct Game {
    std::string_view id, originalCore, title;
};

inline constexpr Game Games[] = {
    {"sf2", "cps1", "Street Fighter II"},
    {"gigawing", "cps2", "Giga Wing"},
};

inline std::string executable(std::string_view id) {
    for (const auto &game : Games)
        if (game.id == id)
            return "/usr/lib/magicbox/games/magicbox-game-recompile-" + std::string(game.id);
    return {};
}
}
#endif
