/* Native game dispatcher. SPDX-License-Identifier: GPL-2.0-or-later */
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
int main(int argc,char **argv) {
    std::string core;
    for(int i=1;i+1<argc;i+=2) if(!std::strcmp(argv[i],"--core")) core=argv[i+1];
    if(core!="cps1"&&core!="cps2"&&core!="neogeo") {
        std::fputs("Geçerli oyun çekirdeği ve native ekran devri gerekiyor.\n",stderr);return 2;
    }
    const std::string engine="/usr/lib/magicbox/games/magicbox-game-"+core;
    argv[0]=const_cast<char*>(engine.c_str());
    execv(engine.c_str(),argv);
    std::perror("Native oyun motoru başlatılamadı");return 1;
}
