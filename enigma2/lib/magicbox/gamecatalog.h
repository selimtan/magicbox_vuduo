#ifndef MAGICBOX_GAMECATALOG_H
#define MAGICBOX_GAMECATALOG_H
#include <algorithm>
#include <cctype>
#include <string>
#include <unistd.h>
namespace MagicBoxGames {
inline bool computer(const std::string &core) { return core=="amiga" || core=="c64"; }
inline bool openbor(const std::string &core) { return core=="openbor"; }
inline bool snes(const std::string &core) { return core=="snes"; }
inline bool megaDrive(const std::string &core) { return core == "megadrive"; }
inline bool classicArcade(const std::string &core) { return core == "arcade"; }
inline bool systemDirectoryOnly(const std::string &core) { return openbor(core) || snes(core) || megaDrive(core); }
inline bool liveLibrary(const std::string &key) {
    return key == "games:amiga" || key == "games:openbor" || key == "games:snes" || key == "games:megadrive";
}
inline bool libretro(const std::string &core) { return computer(core) || systemDirectoryOnly(core); }
inline bool valid(const std::string &core) { return libretro(core) || classicArcade(core) || core=="cps1" || core=="cps2" || core=="cps3" || core=="neogeo" || core=="sega" || core=="atari"; }
inline std::string runtimeDirectory(const std::string &core) {
    const std::string installed = "/usr/lib/magicbox/games/";
    if ((megaDrive(core) || classicArcade(core)) &&
        access((installed + "magicbox-game-" + core).c_str(), X_OK))
        return classicArcade(core) ? "/media/hdd/games/.arcade-runtime/" : "/media/hdd/games/.megadrive-runtime/";
    return installed;
}
inline const char *title(const std::string &core) {
    if (openbor(core)) return "OpenBOR";
    if (snes(core)) return "SNES";
    if (megaDrive(core)) return "Mega Drive";
    if (classicArcade(core)) return "Arcade Classics";
    if (core=="cps3") return "CPS3";
    return core=="amiga"?"Amiga":core=="c64"?"Commodore 64":core=="neogeo"?"NeoGeo":core=="sega"?"Sega Arcade":core=="atari"?"Atari Arcade":core=="cps1"?"CPS1":"CPS2";
}
inline std::string normalizedExtension(std::string extension) {
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return std::tolower(c);});
    return extension;
}
inline bool accepts(const std::string &core, std::string extension) {
    if(!valid(core)) return false;
    extension = normalizedExtension(extension);
    if(core=="amiga") return extension==".adf" || extension==".lha";
    if(core=="c64") return extension==".d64" || extension==".t64";
    if(openbor(core)) return extension==".pak";
    if (megaDrive(core)) return extension == ".md" || extension == ".gen" ||
        extension == ".bin" || extension == ".smd" || extension == ".68k" || extension == ".sgd";
    if(snes(core)) return extension==".sfc" || extension==".smc" || extension==".fig" ||
        extension==".gd3" || extension==".gd7" || extension==".dx2" ||
        extension==".bsx" || extension==".swc";
    return extension==".zip";
}
constexpr const char *AmigaFirmware = "/usr/share/magicbox/games/bios/amiga";
constexpr const char *ClassicArcadeSystem = "/media/hdd/games/bios/arcade";
}
#endif
