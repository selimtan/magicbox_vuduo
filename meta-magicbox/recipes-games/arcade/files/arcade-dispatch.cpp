#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>

int main(int argc, char *argv[])
{
    const char *worker = "magicbox-game-mame";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--rom") != 0) continue;
        const auto archive = std::filesystem::path(argv[i + 1]).filename();
        if (archive == "mwalk.zip") worker = "magicbox-game-mwalk";
        else if (archive == "tmnt.zip") worker = "magicbox-game-tmnt";
        break;
    }
    std::error_code error;
    auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error) {
        std::fprintf(stderr, "Arcade launcher: %s\n", error.message().c_str());
        return 126;
    }
    std::string target = (executable.parent_path() / worker).string();
    argv[0] = target.data();
    execv(target.c_str(), argv);
    std::perror(target.c_str());
    return 126;
}
