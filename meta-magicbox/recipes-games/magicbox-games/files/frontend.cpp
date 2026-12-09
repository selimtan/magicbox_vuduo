#include "gamecatalog.h"
/* Native game dispatcher. SPDX-License-Identifier: GPL-2.0-or-later */
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
int main(int argc,char **argv) {
    std::string core;
    for(int i=1;i+1<argc;i+=2) if(!std::strcmp(argv[i],"--core")) core=argv[i+1];
    if(!MagicBoxGames::valid(core)) {
        std::fputs("Geçerli oyun çekirdeği ve native ekran devri gerekiyor.\n",stderr);return 2;
    }
    std::string runtime = "/usr/lib/magicbox/games/";
    if (MagicBoxGames::megaDrive(core) && access((runtime + "magicbox-game-" + core).c_str(), X_OK))
        runtime = "/media/hdd/games/.megadrive-runtime/";
    const std::string engine = runtime + "magicbox-game-" + core;
    const std::string library = runtime + core + "_libretro.so";
    if(MagicBoxGames::libretro(core))
        for(int i=1;i+1<argc;i+=2)if(!std::strcmp(argv[i],"--core"))argv[i+1]=const_cast<char*>(library.c_str());
    argv[0]=const_cast<char*>(engine.c_str());
    execv(engine.c_str(),argv);
    std::perror("Native oyun motoru başlatılamadı");return 1;
}
