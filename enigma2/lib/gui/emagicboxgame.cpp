#include <lib/magicbox/gamecatalog.h>
#include <lib/magicbox/recompilecatalog.h>
/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <lib/gui/emagicboxgame.h>
#include <lib/gui/emagicboxframe.h>
#include <lib/gdi/accel.h>
#include <lib/gdi/epng.h>
#include <lib/magicbox/presentprotocol.h>
#include <lib/driver/rc.h>
#include <json-c/json.h>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/fb.h>
#include <new>
#include <signal.h>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
using namespace MagicBoxGame;
namespace {
constexpr uint32_t LeaseBytes = 7 * 1024 * 1024;
constexpr char VideoMode[] = "/proc/stb/video/videomode";

std::string currentVideoMode() {
    std::ifstream input(VideoMode);
    std::string mode;
    input >> mode;
    return mode;
}

bool setVideoMode(const char *mode) {
    std::ofstream output(VideoMode);
    output << mode;
    output.close();
    return output && currentVideoMode() == mode;
}

void stageScanlines(int presenter) {
    ePtr<gPixmap> mask;
    loadPNG(mask, "/usr/share/enigma2/Scanlines75Dx4_j4.png", 0, 0);
    if (!mask || mask->surface->x != MB_PRESENT_SCANLINE_WIDTH ||
        mask->surface->y != MB_PRESENT_SCANLINE_HEIGHT || mask->surface->bpp != 32)
        throw std::runtime_error("Scanlines maskesi yüklenemedi.");
    mb_present_scanlines request{};
    for (unsigned y = 0; y < MB_PRESENT_SCANLINE_HEIGHT; ++y) {
        const auto *row = static_cast<const uint8_t *>(mask->surface->data) + y * mask->surface->stride;
        for (unsigned x = 0; x < MB_PRESENT_SCANLINE_WIDTH; ++x) {
            auto &rgb = request.rgb[y][x];
            rgb[0] = row[4 * x + 2];
            rgb[1] = row[4 * x + 1];
            rgb[2] = row[4 * x];
        }
    }
    if (ioctl(presenter, MB_PRESENT_SCANLINES, &request))
        throw std::runtime_error("Scanlines oyun görüntü sürücüsünde açılamadı.");
}
std::vector<char> readBezel(const std::string &core, const std::string &romID) {
    const auto path = std::filesystem::path("/media/hdd/games/bezels") / core / (romID + ".xrgb");
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error))
        return {};
    const auto bytes = std::filesystem::file_size(path, error);
    if (error || (bytes != MB_PRESENT_BEZEL_BYTES && bytes != MB_PRESENT_PORTRAIT_BEZEL_BYTES))
        return {};
    std::ifstream file(path, std::ios::binary);
    std::vector<char> pixels(bytes);
    if (!file.read(pixels.data(), pixels.size()) || file.peek() != std::char_traits<char>::eof())
        return {};
    return pixels;
}
void loadPresenter() {
    if (std::filesystem::exists("/sys/module/magicbox_present")) return;
    utsname kernel{};
    if (uname(&kernel) || std::string(kernel.release) != "3.9.6")
        throw std::runtime_error("Bu cihazın oyun görüntü sürücüsü desteklenmiyor.");
    const std::string path = "/lib/modules/" + std::string(kernel.release) + "/extra/magicbox_present.ko";
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) throw std::runtime_error("VSync oyun görüntü sürücüsü kurulmamış.");
    struct stat info{};
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size < 1 || info.st_size > 1024 * 1024) {
        close(fd); throw std::runtime_error("Oyun görüntü sürücüsü geçersiz.");
    }
    std::vector<char> data(info.st_size); size_t done = 0;
    while (done < data.size()) {
        const auto count = read(fd, data.data() + done, data.size() - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        done += count;
    }
    close(fd);
    if (done != data.size() || syscall(__NR_init_module, data.data(), data.size(), ""))
        throw std::runtime_error("VSync oyun görüntü sürücüsü başlatılamadı.");
}
}
eMagicBoxGame::eMagicBoxGame(eWidget *parent) : eWidget(parent), m_timer(eTimer::create(eApp)) {
    m_timer->timeout.connect([this]() { tick(); }); setTransparent(1); hide();
}
eMagicBoxGame::~eMagicBoxGame() {
    m_timer->stop();
    if (m_pid > 0 && ownedChild()) {
        if (m_shared) m_shared->stop.store(1);
        cancelScartTiming();
        kill(m_pid, SIGTERM);
        for (int n = 0; n < 100 && waitpid(m_pid, nullptr, WNOHANG) == 0; ++n)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (ownedChild()) { kill(m_pid, SIGKILL); waitpid(m_pid, nullptr, 0); }
    }
    m_pid = -1;
    // A failed restore deliberately retains the allocation and suspended queue.
    cleanup();
}
bool eMagicBoxGame::ownedChild() const {
    if (m_pid <= 0 || m_directory.empty()) return false;
    std::ifstream file("/proc/" + std::to_string(m_pid) + "/cmdline", std::ios::binary);
    const std::string arguments{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    return arguments.find(m_directory + "/shared") != std::string::npos;
}
void eMagicBoxGame::lowerUIScheduling() {
    if (!m_uiScheduling.empty()) throw std::runtime_error("Arayüz işlemci devri zaten açık.");
    std::vector<ThreadPolicy> captured;
    // Capture every policy before changing any, including background image workers.
    for (const auto &task : std::filesystem::directory_iterator("/proc/self/task")) {
        ThreadPolicy old{}; old.tid = std::stol(task.path().filename().string());
        if (sched_getaffinity(old.tid, sizeof(old.cpus), &old.cpus)) {
            if (errno == ESRCH) continue;
            throw std::runtime_error("Arayüz işlemci ayarı okunamadı.");
        }
        errno = 0; old.nice = getpriority(PRIO_PROCESS, old.tid);
        if (errno) { if (errno == ESRCH) continue; throw std::runtime_error("Arayüz önceliği okunamadı."); }
        captured.push_back(old);
    }
    m_uiScheduling = std::move(captured);
    cpu_set_t cpu; CPU_ZERO(&cpu); CPU_SET(0, &cpu);
    for (const auto &old : m_uiScheduling) {
        if (sched_setaffinity(old.tid, sizeof(cpu), &cpu) || setpriority(PRIO_PROCESS, old.tid, 10)) {
            if (errno == ESRCH) continue;
            throw std::runtime_error("Arayüz işlemci kaynağı oyuna devredilemedi.");
        }
    }
}
bool eMagicBoxGame::restoreUIScheduling() {
    if (m_uiScheduling.empty()) return true;
    const auto main = std::find_if(m_uiScheduling.begin(), m_uiScheduling.end(),
        [](const ThreadPolicy &policy) { return policy.tid == getpid(); });
    if (main == m_uiScheduling.end()) return false;
    bool restored = true;
    for (const auto &task : std::filesystem::directory_iterator("/proc/self/task")) {
        const auto tid = static_cast<pid_t>(std::stol(task.path().filename().string()));
        auto saved = std::find_if(m_uiScheduling.begin(), m_uiScheduling.end(),
            [tid](const ThreadPolicy &policy) { return policy.tid == tid; });
        if (saved == m_uiScheduling.end()) saved = main; // New workers inherited the main policy.
        if (sched_setaffinity(tid, sizeof(saved->cpus), &saved->cpus) && errno != ESRCH) restored = false;
        if (setpriority(PRIO_PROCESS, tid, saved->nice) && errno != ESRCH) restored = false;
    }
    if (restored) m_uiScheduling.clear();
    return restored;
}
void eMagicBoxGame::start(const std::string &core, const std::string &rom, const std::string &save,
    bool scanlines, bool showFps, bool showInputLag, bool scart, bool autoScartTiming, bool scart240p) {
    if (active()) throw std::runtime_error("Önce açık oyunu kapatın.");
    const bool recompile = core == MagicBoxRecompile::Category;
    if (!recompile && !MagicBoxGames::valid(core)) throw std::runtime_error("Oyun çekirdeği geçersiz.");
    const auto path = std::filesystem::path(rom);
    const std::string romID = path.stem().string();
    const bool whdload = core == "amiga" && MagicBoxGames::normalizedExtension(path.extension().string()) == ".lha";
    const std::string runner = whdload ? "magicbox-game-amiga-whdload" : "magicbox-game-" + core;
    std::string runtime = MagicBoxGames::runtimeDirectory(core);
    if (whdload && access((runtime + runner).c_str(), X_OK))
        runtime = "/media/hdd/games/.amiga-batocera/runtime/";
    const std::string binary = recompile ? MagicBoxRecompile::executable(romID)
                                         : runtime + runner;
    if (access(binary.c_str(), X_OK)) throw std::runtime_error("Oyun motoru kurulmamış.");
    if (!path.is_absolute() || !std::filesystem::is_regular_file(path) ||
        !MagicBoxGames::accepts(recompile ? "cps1" : core, path.extension())) throw std::runtime_error("Uyumlu oyun dosyası bulunamadı.");
    loadPresenter();
    char directory[] = "/tmp/magicbox-game-XXXXXX";
    if (!mkdtemp(directory)) throw std::runtime_error("Oyun oturumu açılamadı.");
    m_directory = directory;
    try {
        m_presenter = open("/dev/magicbox-present", O_RDWR | O_CLOEXEC);
        mb_present_status status{};
        if (m_presenter < 0 || ioctl(m_presenter, MB_PRESENT_STATUS, &status) ||
            status.version != MB_PRESENT_VERSION || status.active)
            throw std::runtime_error("Oyun görüntü sürücüsü meşgul veya uyumsuz.");
        if (gMainDC::getInstance(m_display) || !m_display || m_display->size() != eSize(1280,720))
            throw std::runtime_error("Oyun ekran belleği kullanılamıyor.");
        const bool libretro = MagicBoxGames::libretro(core);
        m_scart240p = scart && scart240p;
        if (scart && !libretro && (autoScartTiming || m_scart240p) && currentVideoMode() == "pal") {
            // Change the SD timing before the presenter saves the driver's SD surface.
            if (m_display->acquireExternalDisplay())
                throw std::runtime_error("Ekran oyun motoruna devredilemedi.");
            m_displayOwned = true;
            if (!changeScartMode("ntsc"))
                throw std::runtime_error("SCART 60 Hz modu açılamadı.");
        }
        if (scart && ioctl(m_presenter, MB_PRESENT_SCART))
            throw std::runtime_error("SCART oyun çıkışı hazırlanamadı.");
        if (m_scart240p && !libretro && ioctl(m_presenter, MB_PRESENT_SCART_240P, 0UL))
            throw std::runtime_error("SCART 240p modu hazırlanamadı.");
        m_autoScartTiming = scart && autoScartTiming && MagicBoxGames::systemDirectoryOnly(core);
        if (libretro && (m_autoScartTiming || m_scart240p)) {
            // The worker reports its loaded game's rate before starting the presenter.
            if (!ioctl(m_presenter, MB_PRESENT_SCART_TIMING, MB_PRESENT_TIMING_WAIT))
                m_scartTimingPending = true;
            else if (m_scart240p || errno != ENOTTY)
                throw std::runtime_error("SCART oyun yenileme hızı hazırlanamadı.");
        }
        if (scanlines && !scart) stageScanlines(m_presenter);
        if (showFps && ioctl(m_presenter, MB_PRESENT_FPS_OVERLAY))
            eWarning("[MagicBox Games] FPS overlay unavailable: %s", strerror(errno));
        m_measureInputLag = showInputLag && !ioctl(m_presenter, MB_PRESENT_INPUT_LAG_OVERLAY);
        if (showInputLag && !m_measureInputLag)
            eWarning("[MagicBox Games] Input lag overlay unavailable: %s", strerror(errno));
        std::string bezelCore = core;
        if (recompile)
            for (const auto &game : MagicBoxRecompile::Games)
                if (game.id == romID) {
                    bezelCore = game.originalCore;
                    break;
                }
        const auto bezel = scart ? std::vector<char>{} : readBezel(bezelCore, romID);
        uint32_t leaseBytes = bezel.empty() ? LeaseBytes : MB_PRESENT_BEZEL_LEASE_BYTES;
        auto *accel = gAccel::getInstance();
        if (!accel) throw std::runtime_error("Oyun için yeterli ekran belleği ayrılamadı.");
        if (!bezel.empty()) {
            // Release the cached wallpaper after pending GUI paint commands drain.
            // The next GUI paint reloads it from the installed theme.
            if (m_display->acquireExternalDisplay())
                throw std::runtime_error("Ekran oyun motoruna devredilemedi.");
            m_displayOwned = true;
            releaseMagicBoxBackground();
        }
        m_lease = new gUnmanagedSurface();
        m_lease->bpp = 32; m_lease->bypp = 4; m_lease->y = 1;
        m_lease->x = leaseBytes/4; m_lease->stride = leaseBytes;
        if (accel->accelAlloc(m_lease)) {
            if (leaseBytes == LeaseBytes) throw std::runtime_error("Oyun için yeterli ekran belleği ayrılamadı.");
            leaseBytes = LeaseBytes;
            m_lease->x = leaseBytes/4; m_lease->stride = leaseBytes;
            if (accel->accelAlloc(m_lease)) throw std::runtime_error("Oyun için yeterli ekran belleği ayrılamadı.");
        }
        fb_fix_screeninfo fixed{};
        const int fb = open("/dev/fb0", O_RDONLY | O_CLOEXEC);
        const int fbResult = fb < 0 ? -1 : ioctl(fb, FBIOGET_FSCREENINFO, &fixed);
        if (fb >= 0) close(fb);
        const uint64_t physical = static_cast<uint32_t>(m_lease->data_phys);
        if (fbResult || physical < fixed.smem_start || physical - fixed.smem_start > fixed.smem_len ||
            leaseBytes > fixed.smem_len - (physical - fixed.smem_start))
            throw std::runtime_error("Oyun ekran belleği sınırları geçersiz.");
        const auto leaseOffset = static_cast<uint32_t>(physical - fixed.smem_start);
        if (leaseBytes == MB_PRESENT_BEZEL_LEASE_BYTES) {
            const mb_present_bezel artwork{reinterpret_cast<uintptr_t>(bezel.data())};
            const unsigned long command = bezel.size() == MB_PRESENT_PORTRAIT_BEZEL_BYTES
                ? MB_PRESENT_PORTRAIT_BEZEL : MB_PRESENT_BEZEL;
            if (ioctl(m_presenter, command, &artwork))
                eWarning("[MagicBox Games] Bezel upload failed: %s", strerror(errno));
        }
        m_fd = open((m_directory + "/shared").c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC, 0600);
        if (m_fd < 0 || ftruncate(m_fd, sizeof(Shared))) throw std::runtime_error("Oyun belleği açılamadı.");
        m_shared = static_cast<Shared *>(mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0));
        if (m_shared == MAP_FAILED) { m_shared = nullptr; throw std::runtime_error("Oyun belleği eşlenemedi."); }
        new(m_shared) Shared();
        const std::string library = whdload ? runtime + "puae2021_libretro.so" :
            MagicBoxGames::libretro(core) ? runtime + core + "_libretro.so" : binary;
        std::vector<std::string> values = {binary, "--core", library, "--rom", rom,
            "--shared", m_directory + "/shared", "--save", save.empty() ? m_directory : save,
            "--present-fd", std::to_string(m_presenter), "--lease-offset", std::to_string(leaseOffset),
            "--lease-bytes", std::to_string(leaseBytes), "--direct", "1"};
        if (core == "amiga") {
            values.push_back("--system");
            values.push_back(whdload ? "/media/hdd/games/bios/amiga-whdload" : MagicBoxGames::AmigaFirmware);
        } else if (MagicBoxGames::classicArcade(core)) {
            values.push_back("--system");
            values.push_back(MagicBoxGames::ClassicArcadeSystem);
        }
        std::vector<char *> arguments; for (auto &value : values) arguments.push_back(&value[0]); arguments.push_back(nullptr);
        const int log = open((m_directory + "/worker.log").c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
        if (log < 0) throw std::runtime_error("Oyun günlüğü açılamadı.");
        if (!m_displayOwned && m_display->acquireExternalDisplay()) {
            close(log); throw std::runtime_error("Ekran oyun motoruna devredilemedi.");
        }
        m_displayOwned = true;
        lowerUIScheduling();
        const int descriptors = std::min<long>(65536, sysconf(_SC_OPEN_MAX));
        const auto parent = getpid();
        m_pid = fork();
        if (m_pid == 0) {
            if (m_scart240p && (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent))
                _exit(127);
            setpgid(0, 0); dup2(log, STDOUT_FILENO); dup2(log, STDERR_FILENO);
            fcntl(m_presenter, F_SETFD, 0);
            for (int fd = 3; fd < descriptors; ++fd) if (fd != m_presenter) close(fd);
            execv(arguments[0], arguments.data()); _exit(127);
        }
        close(log);
        if (m_pid < 0) throw std::runtime_error("Oyun işlemi başlatılamadı.");
        m_core = core; m_name = std::filesystem::path(rom).filename();
        m_exitError.clear(); m_restoreFailed = false; m_benchmark = false;
        m_stopping = {}; m_started = Clock::now(); m_expiry = {};
        show(); m_timer->start(20);
    } catch (...) {
        if (!cleanup() && (!m_restoreScartMode.empty() || m_scartTimingPending)) m_timer->start(1000);
        throw;
    }
}
bool eMagicBoxGame::changeScartMode(const char *mode) {
    const auto previous = currentVideoMode();
    if (previous == mode) return true;
    if (previous != "pal" && previous != "ntsc") return false;
    m_restoreScartMode = previous;
    return setVideoMode(mode);
}

void eMagicBoxGame::resolveScartTiming() {
    if (!m_scartTimingPending || !m_shared) return;
    const auto fps = m_shared->fps1000.load();
    if (!fps) return;
    const bool pal = fps >= 49000 && fps <= 52000;
    const bool ntsc = fps >= 55000 && fps <= 61000;
    const bool progressive = m_scart240p && (pal || ntsc);
    const char *mode = nullptr;
    if (progressive || m_autoScartTiming) {
        if (pal) mode = "pal";
        if (ntsc) mode = "ntsc";
    }
    if ((mode && !changeScartMode(mode)) ||
        (progressive && ioctl(m_presenter, MB_PRESENT_SCART_240P, 0UL)) ||
        ioctl(m_presenter, MB_PRESENT_SCART_TIMING, MB_PRESENT_TIMING_READY)) {
        m_exitError = progressive ? "SCART 240p modu hazırlanamadı." :
            "SCART oyun yenileme hızı ayarlanamadı.";
        stop();
        return;
    }
    m_scartTimingPending = false;
}

void eMagicBoxGame::cancelScartTiming() {
    if (!m_scartTimingPending) return;
    ioctl(m_presenter, MB_PRESENT_SCART_TIMING, MB_PRESENT_TIMING_CANCEL);
    m_scartTimingPending = false;
}

bool eMagicBoxGame::cleanup() {
    if (m_presenter >= 0) {
        mb_present_status status{};
        if (ioctl(m_presenter, MB_PRESENT_STOP) || ioctl(m_presenter, MB_PRESENT_STATUS, &status) || status.active) {
            m_restoreFailed = true; return false;
        }
        close(m_presenter); m_presenter = -1;
    }
    m_scartTimingPending = false;
    if (!m_restoreScartMode.empty()) {
        // STOP has released the vendor surface before the menu mode is restored.
        if (currentVideoMode() != m_restoreScartMode && !setVideoMode(m_restoreScartMode.c_str())) {
            m_restoreFailed = true;
            return false;
        }
        m_restoreScartMode.clear();
    }
    if (!restoreUIScheduling()) { m_restoreFailed = true; return false; }
    // STOP returned only after the old surface, callbacks, mode and VRAM were restored.
    if (m_lease) {
        if (m_lease->data_phys) gAccel::getInstance()->accelFree(m_lease);
        delete m_lease; m_lease = nullptr;
    }
    if (m_displayOwned) { m_display->releaseExternalDisplay(); m_displayOwned = false; }
    m_display = nullptr;
    if (m_shared) munmap(m_shared, sizeof(Shared));
    m_shared = nullptr;
    if (m_fd >= 0) close(m_fd);
    m_fd = -1; m_pid = -1; m_restoreFailed = false;
    m_measureInputLag = false;
    if (!m_directory.empty()) {
        for (const auto *name : {"shared", "worker.log", "initial.save", "initial.result"}) unlink((m_directory + "/" + name).c_str());
        rmdir(m_directory.c_str()); m_directory.clear();
    }
    return true;
}
void eMagicBoxGame::stop() {
    if (!active() || !m_shared || m_stopping != Clock::time_point{}) return;
    m_shared->stop.store(1); m_stopping = Clock::now();
    cancelScartTiming();
}
void eMagicBoxGame::input(unsigned buttons, unsigned durationMs) {
    if (!active() || !m_shared || buttons > 0xffff || !durationMs || durationMs > 2000)
        throw std::runtime_error("Oyun girişi geçersiz.");
    auto until = Clock::now() + std::chrono::milliseconds(durationMs);
    for (unsigned bit = 0; bit < 16; ++bit) if (buttons & (1U << bit)) m_expiry[bit] = until;
    const auto held = m_shared->input[0].load();
    const uint32_t presses = buttons & ~held;
    if (presses && m_measureInputLag && m_shared->ready.load() && !m_shared->paused.load())
        ioctl(m_presenter, MB_PRESENT_INPUT_LAG_PRESS, &presses);
    m_shared->input[0].store(held | buttons);
}
bool eMagicBoxGame::key(int code, int flags) {
    if (!active()) return false;
    if (code == KEY_EXIT || code == KEY_MENU || code == KEY_STOP) { if (!(flags & eRCKey::flagBreak)) stop(); return true; }
    if (code == KEY_PLAYPAUSE || code == KEY_PAUSE) {
        if (m_shared && !(flags & (eRCKey::flagBreak | eRCKey::flagRepeat | eRCKey::flagLong))) {
            const bool paused = !m_shared->paused.load();
            ioctl(m_presenter, MB_PRESENT_FPS_PAUSE, static_cast<unsigned long>(paused));
            m_shared->paused.store(paused);
        }
        return true;
    }
    if (code == KEY_YELLOW && MagicBoxGames::computer(m_core)) {
        if (m_shared && m_shared->ready.load() && m_shared->paused.load() &&
            !(flags & (eRCKey::flagBreak | eRCKey::flagRepeat | eRCKey::flagLong))) {
            std::ofstream request(m_directory + "/initial.save");
            request << "save\n";
        }
        return true;
    }
    int bit = -1;
    switch (code) {
    case KEY_UP: bit = 4; break; case KEY_DOWN: bit = 5; break;
    case KEY_LEFT: bit = 6; break; case KEY_RIGHT: bit = 7; break;
    case KEY_0: case KEY_RED: bit = 2; break; // coin/select
    case KEY_OK: case KEY_GREEN: bit = 3; break;
    case KEY_1: bit = 1; break; case KEY_2: bit = 9; break; case KEY_3: bit = 10; break;
    case KEY_4: bit = 0; break; case KEY_5: bit = 8; break; case KEY_6: bit = 11; break;
    default: return true;
    }
    if (flags & eRCKey::flagBreak) { m_expiry[bit] = {}; m_shared->input[0].fetch_and(~(1U << bit)); }
    else input(1U << bit, 180);
    return true;
}


void eMagicBoxGame::tick() {
    if (!active()) return;
    if (m_pid > 0) {
        int status = 0;
        const auto waited = waitpid(m_pid, &status, WNOHANG);
        if (waited == m_pid || (waited < 0 && errno == ECHILD)) {
            if (m_exitError.empty() && m_shared) m_exitError = m_shared->error;
            if (m_exitError.empty() && waited == m_pid && (!WIFEXITED(status) || WEXITSTATUS(status)))
                m_exitError = "Oyun işlemi beklenmedik şekilde kapandı.";
            std::ifstream file(m_directory + "/worker.log", std::ios::binary);
            std::string diagnostic{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
            if (diagnostic.size() > 32768) diagnostic.erase(0, diagnostic.size() - 32768);
            const int log = open("/tmp/magicbox-native-control/game-last.log", O_CREAT | O_TRUNC | O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (log >= 0) { const auto ignored = write(log, diagnostic.data(), diagnostic.size()); (void)ignored; close(log); }
            m_pid = -1;
        }
    }
    if (m_pid <= 0) {
        if (!cleanup()) { m_timer->start(1000); return; }
        m_timer->stop(); hide(); closed(m_exitError); return;
    }
    resolveScartTiming();
    if (m_stopping != Clock::time_point{} && Clock::now() - m_stopping > std::chrono::seconds(3) && ownedChild())
        kill(m_pid, SIGKILL);
    if (m_shared) {
        auto mask = m_shared->input[0].load();
        for (unsigned bit = 0; bit < 16; ++bit) if (m_expiry[bit] <= Clock::now()) mask &= ~(1U << bit);
        m_shared->input[0].store(mask);
    }
}
std::string eMagicBoxGame::metrics() const {
    auto *value=json_object_new_object();
    auto integer=[&](const char *key,uint64_t n){ json_object_object_add(value,key,json_object_new_int64(n)); };
    auto boolean=[&](const char *key,bool b){ json_object_object_add(value,key,json_object_new_boolean(b)); };
    auto string=[&](const char *key,const std::string &s){ json_object_object_add(value,key,json_object_new_string(s.c_str())); };
    boolean("game_active",active()); boolean("game_ready",m_shared&&m_shared->ready.load());
    boolean("game_paused",m_shared&&m_shared->paused.load()); boolean("game_restore_failed",m_restoreFailed);
    int initialSaved = -1;
    if (MagicBoxGames::computer(m_core)) { std::ifstream result(m_directory + "/initial.result"); result >> initialSaved; }
    integer("game_initial_saved",initialSaved < 0 ? 0 : initialSaved ? 2 : 1);
    boolean("game_vsync",true); boolean("game_frame_skip",false); boolean("game_ready_frame_overwrite",false);
    boolean("game_input_lag_overlay",m_measureInputLag);
    boolean("game_surface_accelerated",m_displayOwned); boolean("game_benchmark",m_benchmark);
    string("game_renderer","nexus-vsync-fifo"); string("game_core",m_core); string("game_name",m_name);
    integer("game_osd_width",1280); integer("game_osd_height",720); integer("game_surface_bpp",32);
    mb_present_status status{};
    if(m_presenter>=0&&!ioctl(m_presenter,MB_PRESENT_STATUS,&status)) {
        integer("game_presented_frames",status.presented); integer("game_submitted_frames",status.submitted);
        integer("game_presented_sequence",status.last_sequence); integer("game_vsync_events",status.vsync_events);
        integer("game_unexpected_acks",status.unexpected_acks); integer("game_bad_context",status.bad_context);
    }
    mb_present_lag_stats lag{};
    if(m_measureInputLag&&!ioctl(m_presenter,MB_PRESENT_INPUT_LAG_STATS,&lag)) {
        integer("game_input_lag_samples",lag.count);
        integer("game_input_lag_min_us",lag.minimum_us);
        integer("game_input_lag_avg_us",lag.average_us);
        integer("game_input_lag_max_us",lag.maximum_us);
    }
    integer("game_marker_x",0); integer("game_marker_y",0);
    integer("game_frames",m_shared?m_shared->frames.load():0);
    integer("game_video_frames",m_shared?m_shared->videoFrames.load():0);
    integer("game_audio_frames",m_shared?m_shared->audioFrames.load():0);
    integer("game_pcm_frames",m_shared?m_shared->pcmFrames.load():0);
    integer("game_audio_underruns",m_shared?m_shared->audioUnderruns.load():0);
    integer("game_audio_error",m_shared?m_shared->audioError.load():0);
    integer("game_audio_peak",m_shared?m_shared->audioPeak.load():0);
    integer("game_pcm_state",m_shared?m_shared->pcmState.load():0);
    integer("game_audio_queued_frames",m_shared?m_shared->queuedAudioFrames.load():0);
    integer("game_duration_ms",m_shared?m_shared->durationMs.load():0);
    integer("game_pad_count",m_shared?m_shared->padCount.load():0);
    integer("game_pad_input_1",m_shared?m_shared->padInput[0].load():0);
    integer("game_pad_input_2",m_shared?m_shared->padInput[1].load():0);
    integer("game_pad_events",m_shared?m_shared->padEvents.load():0);
    integer("game_pad_connects",m_shared?m_shared->padConnects.load():0);
    std::string result=json_object_to_json_string_ext(value,JSON_C_TO_STRING_PLAIN);json_object_put(value);return result;
}
void eMagicBoxGame::renderer(int mode) {
    if(!active() || mode!=0) throw std::runtime_error("VSync ve sıfır kare atlama zorunludur.");
}
int eMagicBoxGame::event(int event,void *data,void *data2) {
    // The child exclusively owns scanout. No shared latest-frame painter exists.
    if(event==evtPaint)return 0;
    return eWidget::event(event,data,data2);
}
