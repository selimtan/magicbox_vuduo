#ifndef MAGICBOX_OPENBOR_LAUNCH_H
#define MAGICBOX_OPENBOR_LAUNCH_H

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/swap.h>
#include <unistd.h>

namespace MagicBoxOpenBOR {

struct LaunchOptions {
    bool expandedMemory = false;
    std::string engine;
};

inline std::string corePath(const std::string &defaultCore, const LaunchOptions &options) {
    if (options.engine.empty()) return defaultCore;
    const auto name = "openbor_" + options.engine + "_libretro.so";
    const auto installed = std::filesystem::path(defaultCore).parent_path() / name;
    std::error_code error;
    if (std::filesystem::is_regular_file(installed, error)) return installed.string();
    const std::filesystem::path directory("/media/hdd/games/saves/OpenBOR/cores");
    const auto local = directory / name;
    struct stat dir{}, file{};
    if (!lstat(directory.c_str(), &dir) && S_ISDIR(dir.st_mode) && dir.st_uid == 0 && !(dir.st_mode & 0077) &&
        !lstat(local.c_str(), &file) && S_ISREG(file.st_mode) && file.st_uid == 0 && !(file.st_mode & 0022))
        return local.string();
    return installed.string();
}

inline LaunchOptions options(const std::filesystem::path &content) {
    std::ifstream file("/media/hdd/games/saves/OpenBOR/launch.tsv");
    const auto name = content.filename().string();
    for (std::string row; std::getline(file, row);) {
        const auto first = row.find('\t');
        if (first == std::string::npos || row.compare(0, first, name) != 0) continue;
        const auto last = row.find('\t', first + 1);
        if (last == std::string::npos) break;
        LaunchOptions answer;
        const auto engine = row.substr(first + 1, last - first - 1);
        if (engine == "3711" || engine == "8025_webm" || engine == "lns" || engine == "startup_cache")
            answer.engine = engine;
        answer.expandedMemory = row.substr(last + 1) == "expanded";
        return answer;
    }
    return {};
}

inline std::string contentPath(const std::string &rom, const LaunchOptions &options) {
    if (options.engine != "8025_webm" || std::filesystem::path(rom).filename() != "Streets of Rage X.pak")
        return rom;
    // SoRX checks its own pak by its release name during startup.
    constexpr char path[] = "/media/hdd/games/saves/OpenBOR/sorx/Paks/SORX.pak";
    struct stat original{}, alias{};
    if (!stat(rom.c_str(), &original) && !lstat(path, &alias) && S_ISREG(alias.st_mode) &&
        original.st_dev == alias.st_dev && original.st_ino == alias.st_ino)
        return path;
    return rom;
}

inline std::string preparedSprites(const std::filesystem::path &rom) {
    const auto dir = std::filesystem::path("/media/hdd/games/saves/OpenBOR/startup-cache") / rom.stem();
    struct stat package{}, directory{};
    if (lstat(rom.c_str(), &package) || !S_ISREG(package.st_mode) ||
        lstat(dir.c_str(), &directory) || !S_ISDIR(directory.st_mode) ||
        directory.st_uid != 0 || directory.st_mode & 0077)
        return {};
    uint64_t device, inode, size;
    int64_t seconds, nanos;
    std::ifstream stamp(dir / "pak.stat");
    if (!(stamp >> device >> inode >> size >> seconds >> nanos) ||
        device != package.st_dev || inode != package.st_ino || size != static_cast<uint64_t>(package.st_size) ||
        seconds != package.st_mtim.tv_sec || nanos != package.st_mtim.tv_nsec)
        return {};
    return dir.string();
}

inline bool activeSwap(const char *path) {
    std::ifstream file("/proc/swaps");
    for (std::string row; std::getline(file, row);)
        if (row.substr(0, row.find_first_of("\t ")) == path) return true;
    return false;
}

inline bool acquireDiskMemory() {
    constexpr char path[] = "/media/hdd/games/saves/OpenBOR/.memory.swap";
    constexpr off_t minimumBytes = 512 * 1024 * 1024;
    const int file = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (file < 0) return false;

    struct stat info{}, root{};
    if (fstat(file, &info) || stat("/", &root) || !S_ISREG(info.st_mode) ||
        info.st_dev == root.st_dev || info.st_uid != 0 || (info.st_mode & 0077) ||
        info.st_nlink != 1 || info.st_size < minimumBytes || flock(file, LOCK_EX)) {
        close(file);
        return false;
    }
    int lifetime[2]{};
    if (pipe2(lifetime, O_CLOEXEC)) {
        close(file);
        return false;
    }
    const bool alreadyActive = activeSwap(path);
    if (!alreadyActive && swapon(path, 0)) {
        close(lifetime[0]);
        close(lifetime[1]);
        close(file);
        return false;
    }

    const long limit = sysconf(_SC_OPEN_MAX);
    const int descriptors = limit > 0 && limit < 65536 ? limit : 65536;
    const pid_t reclaimer = fork();
    if (reclaimer == 0) {
        prctl(PR_SET_NAME, "openbor-swap");
        for (int fd = 0; fd < descriptors; ++fd)
            if (fd != file && fd != lifetime[0]) close(fd);
        char byte;
        ssize_t result;
        do { result = read(lifetime[0], &byte, 1); } while (result < 0 && errno == EINTR);
        const bool released = swapoff(path) == 0;
        close(file);
        _exit(released ? 0 : 1);
    }
    close(lifetime[0]);
    if (reclaimer < 0) {
        close(lifetime[1]);
        if (!alreadyActive) swapoff(path);
        close(file);
        return false;
    }
    // The child retains the disk lock. The game process's writer closes on
    // exit, including SIGKILL, after the kernel has released its address space.
    close(file);
    return true;
}

} // namespace MagicBoxOpenBOR
#endif
