/* SPDX-License-Identifier: GPL-3.0-only */
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

extern char **environ;

namespace {
constexpr size_t MaximumRunnerBytes = 24 * 1024 * 1024;

bool expand(gzFile input, int output) {
    std::array<char, 32768> buffer{};
    size_t total = 0;
    int count;
    while ((count = gzread(input, buffer.data(), buffer.size())) > 0) {
        total += static_cast<size_t>(count);
        if (total > MaximumRunnerBytes) return false;
        int offset = 0;
        while (offset < count) {
            const auto written = write(output, buffer.data() + offset, count - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) return false;
            offset += written;
        }
    }
    return count == 0 && total != 0;
}
}

int main(int argc, char **argv) {
    if (argc < 1) return 2;
    const std::string path(argv[0]);
    constexpr char prefix[] = "/usr/lib/magicbox/games/magicbox-game-recompile-";
    if (path != std::string(prefix) + "sf2" && path != std::string(prefix) + "gigawing") return 2;
    const int archive = open((path + ".gz").c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (archive < 0) { std::perror("Recompile paketi açılamadı"); return 1; }
    gzFile input = gzdopen(archive, "rb");
    if (!input) { close(archive); return 1; }

    char name[] = "/tmp/magicbox-recompile-XXXXXX";
    const int output = mkstemp(name);
    if (output < 0) { gzclose(input); std::perror("Recompile geçici dosyası açılamadı"); return 1; }
    unlink(name);
    const bool expanded = expand(input, output);
    const bool complete = gzclose(input) == Z_OK;
    int executable = -1;
    if (expanded && complete && fchmod(output, 0700) == 0) {
        const auto descriptor = "/proc/self/fd/" + std::to_string(output);
        executable = open(descriptor.c_str(), O_RDONLY | O_CLOEXEC);
    }
    close(output);
    if (executable < 0) { std::fputs("Recompile oyun paketi açılamadı.\n", stderr); return 1; }
    fexecve(executable, argv, environ);
    std::perror("Recompile oyunu başlatılamadı");
    close(executable);
    return 1;
}
