/* Native computer-emulator host for Magic Box. SPDX-License-Identifier: GPL-2.0-or-later */
#include "libretro.h"
#include "quickstart.h"
#include "audioclock.h"
#include "gameprotocol.h"
#include "gamepad.h"
#include "core-video.h"
#if defined(MAGICBOX_SNES) && !defined(MB_ASYNC_RGB565_TRANSFER)
#define MB_ASYNC_RGB565_TRANSFER
#endif
#include "magicbox_async_display.h"
#include "magicbox_resample.h"
#ifdef MAGICBOX_OPENBOR
#include "openbor_launch.h"
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <iterator>
#include <linux/input.h>
#include <map>
#include <memory>
#include <new>
#include <pthread.h>
#include <signal.h>
#include <stdexcept>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace MagicBoxGame;
using Clock = std::chrono::steady_clock;
namespace {
#ifdef MAGICBOX_SNES
std::vector<char> readCartridge(const std::string &path) {
    const auto size = std::filesystem::file_size(path);
    if (!size || size > 8 * 1024 * 1024 + 512)
        throw std::runtime_error("SNES kartuş boyutu geçersiz.");
    std::vector<char> data(size);
    std::ifstream input(path, std::ios::binary);
    if (!input.read(data.data(), data.size()))
        throw std::runtime_error("SNES kartuşu okunamadı.");
    return data;
}

std::vector<char> loadSnesContent(const std::filesystem::path &rom,
                                  const std::filesystem::path &system) {
    auto cartridge = readCartridge(rom.string());
    constexpr size_t HeaderSize = 512, BankSize = 0x8000;
    constexpr size_t BiosSize = 0x40000, SlotSize = 0x100000;
    constexpr char CartridgeMagic[] = "BANDAI SFC-ADX";
    constexpr char BackupMagic[] = "SFC-ADX BACKUP";
    constexpr char BiosTitle[] = "ADD-ON BASE CASSETE";
    const size_t header = cartridge.size() % BankSize == HeaderSize ? HeaderSize : 0;
    if (cartridge.size() < header + 0x20 ||
        std::memcmp(cartridge.data() + header, CartridgeMagic, sizeof(CartridgeMagic) - 1) != 0 ||
        std::memcmp(cartridge.data() + header + 0x10, BackupMagic, sizeof(BackupMagic) - 1) == 0)
        return cartridge;

    const size_t bytes = cartridge.size() - header;
    if (bytes < BankSize || bytes > SlotSize || (bytes & (bytes - 1)) != 0)
        throw std::runtime_error("Sufami Turbo kartuş boyutu geçersiz.");
    auto biosPath = system / "STBIOS.bin";
    std::error_code error;
    const auto library = rom.parent_path().parent_path();
    if (!std::filesystem::is_regular_file(biosPath, error) && library.filename() == "roms")
        biosPath = library.parent_path() / "bios" / "snes" / "STBIOS.bin";
    if (!std::filesystem::is_regular_file(biosPath, error))
        throw std::runtime_error("Sufami Turbo BIOS dosyası STBIOS.bin bulunamadı.");
    auto bios = readCartridge(biosPath.string());
    if (bios.size() != BiosSize ||
        std::memcmp(bios.data() + 0x7fc0, BiosTitle, sizeof(BiosTitle) - 1) != 0)
        throw std::runtime_error("Sufami Turbo BIOS dosyası geçersiz.");

    // The legacy core maps the BIOS first, then slot A and slot B.
    std::vector<char> mapped(3 * SlotSize, char(0xff));
    for (size_t offset = 0; offset < SlotSize; offset += BiosSize)
        std::copy(bios.begin(), bios.end(), mapped.begin() + offset);
    for (size_t offset = SlotSize; offset < 2 * SlotSize; offset += bytes)
        std::copy(cartridge.begin() + header, cartridge.end(), mapped.begin() + offset);
    return mapped;
}

std::string snesCorePath(const std::filesystem::path &primary, const std::vector<char> &cartridge) {
    if (primary.filename() != "snes_libretro.so") return primary.string();
    const size_t header = cartridge.size() % 0x8000 == 512 ? 512 : 0;
    const size_t bytes = cartridge.size() - header;
    if (bytes != 0x100000 && bytes != 0x200000) return primary.string();
    // These cartridge revisions reach their menus with the Snes9x 2010 core.
    constexpr const char *compatibility[] = {
        "b2b50566237191fe4dd6f3e9230b588779ddc96999e447f8e60e3dc611da3172", // Battle Soccer fan translation
        "5abfb974ca0e56aabb3f4126817d14a546c57a5a5c6042d31196063d80996698", // PGA European Tour (USA)
        "571d3129350bfb7cca2285499cf31dda48d1047cf9eaef122c8c33dffa9ad296", // PGA Tour 96 (USA)
    };
    const auto identity = MagicBoxStart::digestBytes(
        reinterpret_cast<const unsigned char *>(cartridge.data() + header), bytes);
    if (std::find(std::begin(compatibility), std::end(compatibility), identity) == std::end(compatibility))
        return primary.string();
    return (primary.parent_path() / "snes2010_libretro.so").string();
}

enum class SnesProfile { None, PalStandard, PalDeep, PalDeepPcm, PalRefill, PalRefillPgo, PalRaster51, PalRaster52, PalRasterStartup, RasterSpc, NtscDeep, NtscPgo, NtscRefill, NtscRefillPcm, NtscRefillClock, NtscRefillClock16, NtscRaster, NtscRasterStartup, NtscRasterReserve, NtscRasterFrames, NtscRasterPcm, NtscStatic, NtscStaticStartup, NtscStaticSpc, NtscRasterReuse, NtscPacked };

SnesProfile snesProfile(const std::filesystem::path &rom, const std::vector<char> &cartridge,
                        bool pal, std::string &identity) {
    const auto library = rom.parent_path().parent_path();
    if (library.filename() != "roms") return SnesProfile::None;
    std::ifstream profiles(library.parent_path() / (pal ? "snes-pal-51.sha256" : "snes-ntsc-fifo.sha256"));
    if (!profiles) return SnesProfile::None;
    if (identity.empty())
        identity = MagicBoxStart::digestBytes(reinterpret_cast<const unsigned char *>(cartridge.data()),
                                              cartridge.size());
    if (identity.empty()) return SnesProfile::None;
    const auto deepEntry = identity + " 8";
    const auto deepPcmEntry = deepEntry + " 8";
    const auto pgoEntry = identity + " pgo";
    const auto refillEntry = identity + " refill";
    const auto refillPcmEntry = refillEntry + " 12";
    const auto refillClockEntry = refillEntry + " clock";
    const auto refillClock16Entry = refillClockEntry + " 16";
    const auto staticEntry = identity + " static";
    const auto startupEntry = staticEntry + " startup";
    const auto timedSpcEntry = staticEntry + " spc";
    const auto reuseEntry = identity + " reuse";
    const auto packedEntry = identity + " packed";
    const auto palRefillPgoEntry = refillEntry + " pgo";
    const auto palRasterEntry = identity + " raster 52";
    const auto palRasterStartupEntry = identity + " raster startup";
    const auto ntscRasterReserveEntry = identity + " raster reserve";
    const auto ntscRasterFramesEntry = identity + " raster frames";
    const auto ntscRasterPcmEntry = identity + " raster pcm";
    const auto rasterSpcEntry = identity + " raster spc";
    const auto rasterEntry = identity + " raster";
    std::string line;
    while (std::getline(profiles, line)) {
        if (line == identity) return pal ? SnesProfile::PalStandard : SnesProfile::NtscDeep;
        if (line == refillEntry) return pal ? SnesProfile::PalRefill : SnesProfile::NtscRefill;
        if (pal && line == palRefillPgoEntry) return SnesProfile::PalRefillPgo;
        if (pal && line == palRasterEntry) return SnesProfile::PalRaster52;
        if (!pal && line == ntscRasterReserveEntry) return SnesProfile::NtscRasterReserve;
        if (!pal && line == ntscRasterFramesEntry) return SnesProfile::NtscRasterFrames;
        if (!pal && line == ntscRasterPcmEntry) return SnesProfile::NtscRasterPcm;
        if (line == rasterSpcEntry) return SnesProfile::RasterSpc;
        if (line == palRasterStartupEntry)
            return pal ? SnesProfile::PalRasterStartup : SnesProfile::NtscRasterStartup;
        if (line == rasterEntry) return pal ? SnesProfile::PalRaster51 : SnesProfile::NtscRaster;
        if (!pal && line == refillPcmEntry) return SnesProfile::NtscRefillPcm;
        if (!pal && line == refillClockEntry) return SnesProfile::NtscRefillClock;
        if (!pal && line == refillClock16Entry) return SnesProfile::NtscRefillClock16;
        if (!pal && line == staticEntry) return SnesProfile::NtscStatic;
        if (!pal && line == startupEntry) return SnesProfile::NtscStaticStartup;
        if (!pal && line == timedSpcEntry) return SnesProfile::NtscStaticSpc;
        if (!pal && line == reuseEntry) return SnesProfile::NtscRasterReuse;
        if (!pal && line == packedEntry) return SnesProfile::NtscPacked;
        if (pal && line == deepEntry) return SnesProfile::PalDeep;
        if (pal && line == deepPcmEntry) return SnesProfile::PalDeepPcm;
        if (!pal && line == pgoEntry) return SnesProfile::NtscPgo;
    }
    return SnesProfile::None;
}

class CartridgeSave {
    std::filesystem::path path;
    uint8_t *memory;
    std::vector<uint8_t> original;
public:
    CartridgeSave(const std::string &save, const std::string &rom, void *data, size_t size)
        : path(std::filesystem::path(save) / "SNES" /
               (std::filesystem::path(rom).filename().string() + ".srm")),
          memory(static_cast<uint8_t *>(data)) {
        if (!memory || !size) return;
        original.assign(memory, memory + size);
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (input.tellg() != static_cast<std::streamoff>(size)) return;
        std::vector<uint8_t> saved(size);
        input.seekg(0);
        if (input.read(reinterpret_cast<char *>(saved.data()), saved.size())) {
            std::copy(saved.begin(), saved.end(), memory);
            original.swap(saved);
        }
    }

    void store() const {
        if (original.empty() || std::equal(original.begin(), original.end(), memory)) return;
        std::filesystem::create_directories(path.parent_path());
        auto temporary = path.string() + ".XXXXXX";
        int fd = mkstemp(&temporary[0]);
        if (fd < 0) throw std::runtime_error("SNES kaydı oluşturulamadı.");
        size_t written = 0;
        while (written < original.size()) {
            const auto count = write(fd, memory + written, original.size() - written);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) break;
            written += count;
        }
        const bool synced = written == original.size() && fsync(fd) == 0;
        const bool closed = close(fd) == 0;
        if (synced && closed && rename(temporary.c_str(), path.c_str()) == 0) return;
        unlink(temporary.c_str());
        throw std::runtime_error("SNES kaydı yazılamadı.");
    }
};
#endif
Shared *shared = nullptr;
std::unique_ptr<MBAsyncDisplay> directDisplay;
volatile sig_atomic_t interrupted = 0;
uint32_t bootInput=0;
bool keyboardDirections=false;
unsigned liveStartKey=RETROK_SPACE;
unsigned pixelFormat = RETRO_PIXEL_FORMAT_0RGB1555;
std::string systemDirectory, saveDirectory;
bool running = false;
retro_keyboard_callback keyboard{};
std::map<std::string, std::string> variables;
retro_audio_buffer_status_callback audioBuffer{};
#ifdef MAGICBOX_OPENBOR
std::string coreMessage;
std::vector<uint32_t> scaledOpenBOR;
bool openBORVideoError = false;
#endif



void videoIndexed(const void *,unsigned,unsigned,size_t,const uint32_t *,unsigned);
void interruptedSignal(int) { interrupted = 1; }
void logMessage(enum retro_log_level, const char *format, ...) {
    va_list args; va_start(args, format); vfprintf(stderr, format, args); va_end(args);
}
bool environment(unsigned command, void *data) {
    switch (command) {
#ifdef MAGICBOX_OPENBOR
    case RETRO_ENVIRONMENT_SET_MESSAGE: {
        const auto *message = static_cast<const retro_message *>(data);
        if (message && message->msg) coreMessage = message->msg;
        return true;
    }
    case RETRO_ENVIRONMENT_SHUTDOWN:
        shared->stop.store(1);
        return true;
#endif
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *static_cast<unsigned *>(data)=2; return true;
    case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY: *static_cast<const char **>(data)=systemDirectory.c_str(); return true;
    case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: if(data)keyboard=*static_cast<retro_keyboard_callback *>(data); return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: {
        auto *definitions=command==RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2 ? static_cast<retro_core_options_v2 *>(data)->definitions : static_cast<retro_core_options_v2_intl *>(data)->us->definitions;
        for(auto *v=definitions;v&&v->key;++v)variables.emplace(v->key,v->default_value?v->default_value:(v->values[0].value?v->values[0].value:""));
        return true;
    }
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: {
        for(auto *v=static_cast<retro_core_option_definition *>(data);v&&v->key;++v)variables.emplace(v->key,v->default_value?v->default_value:(v->values[0].value?v->values[0].value:""));
        return true;
    }
    case MAGICBOX_ENVIRONMENT_INDEXED_VIDEO:
        if(!data)return false;
        *static_cast<MagicBoxIndexedVideo*>(data)=videoIndexed;return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *static_cast<bool *>(data) = false; return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *static_cast<const char **>(data) = systemDirectory.c_str(); return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char **>(data) = saveDirectory.c_str(); return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        pixelFormat = *static_cast<unsigned *>(data); return pixelFormat <= RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_SET_ROTATION:
        shared->rotation.store(*static_cast<unsigned *>(data) % 4); return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback *>(data)->log = logMessage; return true;
    case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
        audioBuffer.callback = data ? static_cast<retro_audio_buffer_status_callback *>(data)->callback : nullptr; return true;
    case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY: return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES: {
        auto value = static_cast<const retro_variable *>(data);
        for (; value && value->key; ++value) {
            std::string choices = value->value ? value->value : "";
            auto start = choices.find(';');
            if (start != std::string::npos) choices.erase(0, start + 1);
            while (!choices.empty() && choices.front() == ' ') choices.erase(choices.begin());
            variables.emplace(value->key, choices.substr(0, choices.find('|')));
            if (std::string(value->key).size() >= 10 && std::string(value->key).substr(std::string(value->key).size()-10)=="_frameskip") variables[value->key]="disabled";
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto variable = static_cast<retro_variable *>(data);
        auto found = variables.find(variable->key ? variable->key : "");
        variable->value = found == variables.end() ? nullptr : found->second.c_str();
        return found != variables.end();
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *static_cast<bool *>(data) = false; return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: return true;
    default: return false;
    }
}
void videoIndexed(const void *data,unsigned width,unsigned height,size_t pitch,const uint32_t *palette,unsigned colors) {
    if(!running)return;
    if(!data||!palette||!width||!height||width>Width||height>Height||pitch<width||!colors||colors>256)
        throw std::runtime_error("Invalid indexed frame with frame skipping disabled");
    uint32_t padded[256]{};memcpy(padded,palette,colors*4);
    if(!directDisplay->frame(data,width,height,pitch,2,padded,shared->frames.load()+1))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
}
void video(const void *data,unsigned width,unsigned height,size_t pitch) {
    if(!running)return;
#ifdef MAGICBOX_OPENBOR
    try {
        if (!data || !width || !height || width > 4096 || height > 4096 ||
            pitch < width * sizeof(uint32_t) || pixelFormat != RETRO_PIXEL_FORMAT_XRGB8888)
            throw std::runtime_error("Geçersiz OpenBOR karesi.");
        if (width > Width || height > Height) {
            const unsigned extent = std::max(width, height);
            const unsigned dstWidth = std::max(1u, width * Width / extent);
            const unsigned dstHeight = std::max(1u, height * Height / extent);
            std::array<unsigned, Width> columns{};
            for (unsigned x = 0; x < dstWidth; ++x) columns[x] = x * width / dstWidth;
            scaledOpenBOR.resize(dstWidth * dstHeight);
            for (unsigned y = 0; y < dstHeight; ++y) {
                const auto *source = reinterpret_cast<const uint32_t *>(
                    static_cast<const uint8_t *>(data) + (y * height / dstHeight) * pitch);
                auto *target = scaledOpenBOR.data() + y * dstWidth;
                for (unsigned x = 0; x < dstWidth; ++x) target[x] = source[columns[x]];
            }
            data = scaledOpenBOR.data();
            width = dstWidth;
            height = dstHeight;
            pitch = width * sizeof(uint32_t);
        }
#endif
    if(!data||!width||!height||width>Width||height>Height)
        throw std::runtime_error("Invalid or missing frame with frame skipping disabled");
    if(!directDisplay->frame(data,width,height,pitch,pixelFormat,nullptr,shared->frames.load()+1))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
#ifdef MAGICBOX_OPENBOR
    } catch (const std::exception &error) {
        std::snprintf(shared->error, sizeof(shared->error), "%s", error.what());
        openBORVideoError = true;
    }
#endif
}
class Audio {
    void *library = nullptr, *pcm = nullptr;
    int (*open)(void **, const char *, int, int) = nullptr;
    long (*write)(void *, const void *, unsigned long) = nullptr;
    int (*recover)(void *, int, int) = nullptr;
    int (*close)(void *) = nullptr;
    int (*state)(void *) = nullptr;
    int (*drop)(void *) = nullptr;
    int (*prepare)(void *) = nullptr;
    bool isPaused = false;
    long (*available)(void *) = nullptr;
    int (*sizes)(void *, unsigned long *, unsigned long *) = nullptr;
    unsigned deviceRate = 48000, periodFrames = 1024;
    unsigned targetPeriods = 6;
    double sourceRate = 48000, trimRate = 0, trimGain = 0;
    MBResampler resampler;
    MagicBoxAudio::Clock sourceClock;
    bool adaptClock=false;
    double audioCPUSeconds=0;
    static double threadCPU(){timespec t{};clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec+t.tv_nsec/1e9;}
    std::vector<int16_t> converted;
public:
    void start(double requestedRate,double fps,bool adapt,unsigned queuePeriods=6,double feedbackGain=0) {
        sourceRate = requestedRate;
        trimRate = feedbackGain ? requestedRate : 0;
        trimGain = feedbackGain;
        adaptClock=adapt;targetPeriods=adapt?8:queuePeriods;sourceClock.configure(requestedRate,fps);

        library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!library) { shared->audioError.store(1); return; }
#define ALSA(NAME, MEMBER) MEMBER = reinterpret_cast<decltype(MEMBER)>(dlsym(library, NAME))
        ALSA("snd_pcm_open", open);
        ALSA("snd_pcm_avail_update", available); ALSA("snd_pcm_get_params", sizes);
        ALSA("snd_pcm_writei", write); ALSA("snd_pcm_recover", recover); ALSA("snd_pcm_close", close);
        ALSA("snd_pcm_state", state); ALSA("snd_pcm_drop", drop); ALSA("snd_pcm_prepare", prepare);
#undef ALSA
        if (!open || !write || !recover || !close || open(&pcm, "hw:0,0", 0, 0) < 0) {
            pcm = nullptr; shared->audioError.store(2); return;
        }
        // BCM7335 requires 32 periods and at least 32768 frames; the usual
        // snd_pcm_set_params four-period / 80ms defaults cannot be applied.
#define LOAD(NAME, TYPE) auto NAME = reinterpret_cast<TYPE>(dlsym(library, "snd_pcm_" #NAME))
        using Allocate = int (*)(void **);
        using Free = void (*)(void *);
        using Pair = int (*)(void *, void *);
        using Set = int (*)(void *, void *, unsigned);
        using Near = int (*)(void *, void *, unsigned *, int *);
        using FramesNear = int (*)(void *, void *, unsigned long *, int *);
        using Buffer = int (*)(void *, void *, unsigned long *);
        using Frames = int (*)(void *, void *, unsigned long);
        LOAD(hw_params_malloc, Allocate); LOAD(hw_params_free, Free); LOAD(hw_params_any, Pair);
        LOAD(hw_params_set_access, Set); LOAD(hw_params_set_format, Set); LOAD(hw_params_set_channels, Set);
        LOAD(hw_params_set_rate_near, Near); LOAD(hw_params_set_period_size_near, FramesNear);
        LOAD(hw_params_set_periods_near, Near); LOAD(hw_params_set_buffer_size_near, Buffer); LOAD(hw_params, Pair);
        LOAD(sw_params_malloc, Allocate); LOAD(sw_params_free, Free); LOAD(sw_params_current, Pair);
        LOAD(sw_params_set_start_threshold, Frames); LOAD(sw_params_set_avail_min, Frames); LOAD(sw_params, Pair);
#undef LOAD
        void *hardware = nullptr, *software = nullptr;
        unsigned periods = 32; unsigned long period = 1024, buffer = 32768; int direction = 0;
        bool success = hw_params_malloc && hw_params_free && hw_params_any && hw_params_set_access &&
            hw_params_set_format && hw_params_set_channels && hw_params_set_rate_near && hw_params_set_period_size_near &&
            hw_params_set_periods_near && hw_params_set_buffer_size_near && hw_params && sw_params_malloc && sw_params_free &&
            sw_params_current && sw_params_set_start_threshold && sw_params_set_avail_min && sw_params;
        success = success && !hw_params_malloc(&hardware) && !hw_params_any(pcm, hardware) &&
            !hw_params_set_access(pcm, hardware, 3) && !hw_params_set_format(pcm, hardware, 2) &&
            !hw_params_set_channels(pcm, hardware, 2) && !hw_params_set_rate_near(pcm, hardware, &deviceRate, &direction) &&
            !hw_params_set_period_size_near(pcm, hardware, &period, &direction) &&
            !hw_params_set_periods_near(pcm, hardware, &periods, &direction);
        buffer = period * periods;
        success = success && !hw_params_set_buffer_size_near(pcm, hardware, &buffer) && !hw_params(pcm, hardware) &&
            !sw_params_malloc(&software) && !sw_params_current(pcm, software) &&
            !sw_params_set_start_threshold(pcm, software, period * targetPeriods) && !sw_params_set_avail_min(pcm, software, period) &&
            !sw_params(pcm, software);
        if (hardware && hw_params_free) hw_params_free(hardware);
        if (software && sw_params_free) sw_params_free(software);
        periodFrames = period;
        resampler.rate(sourceRate, deviceRate);
        if (!success) { close(pcm); pcm = nullptr; shared->audioError.store(3); }
        else fprintf(stderr, "ALSA %u Hz, %lu frames/period, %u periods, buffer %lu; source %.3f Hz\n",
                     deviceRate, period, periods, buffer, sourceRate);
    }

    void pause(bool value) {
        if (!pcm || value == isPaused) return;
        if (value && drop) drop(pcm);
        if (!value && prepare) prepare(pcm);
        isPaused = value;
        sourceClock.reset();
        if (trimRate) resampler.rate(sourceRate = trimRate, deviceRate);
    }
    void frameClock(size_t frames,double seconds){
        if (!adaptClock) {
            if (trimRate && shared->pcmState.load() == 3) {
                const double target = periodFrames * targetPeriods;
                const double depth = shared->queuedAudioFrames.load();
                const double adjustment = std::clamp(trimGain * (depth - target) / target, -0.03, 0.005);
                sourceRate += (trimRate * (1 + adjustment) - sourceRate) * 0.25;
                resampler.rate(sourceRate, deviceRate);
            }
            return;
        }
        const double rate=sourceClock.frame(frames,seconds+audioCPUSeconds,shared->queuedAudioFrames.load(),periodFrames*targetPeriods);
        if(rate>0){sourceRate=rate;resampler.rate(sourceRate,deviceRate);}
    }
    void status() {
        if (pcm && state) shared->pcmState.store(state(pcm));
        unsigned long buffer=0,period=0;long free=-1;
        if(pcm && sizes && available && !sizes(pcm,&buffer,&period))free=available(pcm);
        if(free<0 || !buffer){if(audioBuffer.callback)audioBuffer.callback(false,0,false);return;}
        // Judge underruns against a short queue, rather than trying to fill the
        // receiver's mandatory 683ms hardware buffer (which would add lag).
        const auto queued = free >= static_cast<long>(buffer) ? 0UL : buffer - free;
        shared->queuedAudioFrames.store(queued);
        const auto target = std::max<unsigned long>(periodFrames * 3, deviceRate * 80 / 1000);
        const unsigned occupancy = std::min<unsigned long>(100, queued * 100 / target);
        if(audioBuffer.callback)audioBuffer.callback(true, occupancy, queued < periodFrames);
    }
    size_t samples(const int16_t *data, size_t frames) {
        const double cpuBefore=adaptClock?threadCPU():0;
        shared->audioFrames.fetch_add(frames);
        uint32_t peak=0;for(size_t i=0;i<frames*2;++i)peak=std::max<uint32_t>(peak,std::abs(static_cast<int>(data[i])));
        if(peak>shared->audioPeak.load())shared->audioPeak.store(peak);
        if (!pcm) return frames;
        // Continuous interpolation, within one PCM LSB of the former double path.
        converted.resize((static_cast<size_t>(frames * deviceRate / sourceRate) + 4) * 2);
        const auto outputFrames = resampler.run(data, frames, converted.data());
        size_t done = 0;
        while (done < outputFrames && !interrupted && !shared->stop.load()) {
            long result = write(pcm, converted.data() + done * 2, outputFrames - done);
            if (result < 0) {
                if (result == -EPIPE) shared->audioUnderruns.fetch_add(1);
                if (recover(pcm, result, 1) < 0) { shared->audioError.store(4); break; }
            } else if (result) { done += result; shared->pcmFrames.fetch_add(result); }
            else break;
        }
        if(adaptClock)audioCPUSeconds=std::max(0.0,threadCPU()-cpuBefore);
        return frames;
    }
    ~Audio() { if (pcm && close) close(pcm); if (library) dlclose(library); }
};
std::unique_ptr<Audio> audio;
std::vector<int16_t> frameAudio;
size_t samples(const int16_t *data,size_t frames) {
    if(frames && data)frameAudio.insert(frameAudio.end(),data,data+frames*2);
    return frames;
}
void sample(int16_t left,int16_t right) {
    frameAudio.push_back(left);frameAudio.push_back(right);
}
MagicBoxPad::Hub pads;
unsigned inputMask[2]{};
unsigned joypadMask[2]{};
unsigned nextStartKey=32;
unsigned liveStartPad=1,nextStartPad=1;
bool startWasHeld=false;
Clock::time_point backHeld{};
unsigned gameActions(unsigned buttons) {
    using namespace MagicBoxPad;
    // OpenBOR and SNES already use the requested physical button order.
#if defined(MAGICBOX_OPENBOR) || defined(MAGICBOX_SNES)
    return buttons;
#else
    constexpr unsigned LB = RETRO_DEVICE_ID_JOYPAD_L, RB = RETRO_DEVICE_ID_JOYPAD_R;
    constexpr std::array<unsigned,6> physical{{X,A,Y,B,LB,RB}};
#if defined(MAGICBOX_MEGADRIVE)
    // PicoDrive's B/C/A are the primary, secondary and third actions.
    // Six-button games continue on the face button and the two shoulders.
    constexpr std::array<unsigned,6> target{{RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_A,
        RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_X, RETRO_DEVICE_ID_JOYPAD_R}};
#elif defined(MAGICBOX_STATIC_AMIGA)
    // The Amiga core already offers an Up alias for games that jump with Up.
    constexpr std::array<unsigned,6> target{{RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_X,
        Count, Count, LB, RB}};
#elif defined(MAGICBOX_AMIGA_WHDLOAD)
    constexpr std::array<unsigned,6> target{{RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_A,
        RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_X, LB, RB}};
#else
    // The standard C64 joystick has one fire button.
    constexpr std::array<unsigned,6> target{{RETRO_DEVICE_ID_JOYPAD_B, Count, Count, Count, LB, RB}};
#endif
    constexpr unsigned actions = (1U<<X)|(1U<<A)|(1U<<Y)|(1U<<B)|(1U<<LB)|(1U<<RB);
    unsigned result = buttons & ~actions;
    for (unsigned index=0; index<physical.size(); ++index)
        if (target[index]<Count && (buttons & (1U<<physical[index]))) result |= 1U<<target[index];
    return result;
#endif
}
void poll() {
    const auto scripted=pads.pollGame(*shared,inputMask,mbPresentInputLagFd,bootInput);
    for (unsigned player=0;player<2;++player)
        joypadMask[player]=scripted[player]|gameActions(pads.mask(player));
    const bool startHeld=(inputMask[0]&(1U<<3))!=0;
    if(running&&startWasHeld&&!startHeld){liveStartKey=nextStartKey;liveStartPad=nextStartPad;}
    startWasHeld=startHeld;
    if(pads.mask(0)&(1U<<MagicBoxPad::Back)) {
        if(backHeld==Clock::time_point{})backHeld=Clock::now();
        if(Clock::now()-backHeld>=std::chrono::seconds(2))shared->stop.store(1);
    }else backHeld={};
}
int16_t input(unsigned player, unsigned device, unsigned, unsigned id) {
#if defined(MAGICBOX_STATIC_AMIGA) || defined(MAGICBOX_AMIGA_WHDLOAD)
    // A profile can select one player with a direction; later Start presses
    // retain the normal fire action and the profile's keyboard action.
    if(player==0&&device==RETRO_DEVICE_JOYPAD&&id<16&&
       (liveStartPad&(1U<<id))&&(inputMask[0]&(1U<<RETRO_DEVICE_ID_JOYPAD_START)))return 1;
#endif
    if(player==0 && device==RETRO_DEVICE_KEYBOARD) {
        const auto mask=inputMask[0];
        if(running&&liveStartKey&&id==liveStartKey&&(mask&(1U<<3)))return 1;
        switch(id) {
        case RETROK_UP:return keyboardDirections&&!!(mask&(1U<<4));
        case RETROK_DOWN:return keyboardDirections&&!!(mask&(1U<<5));
        case RETROK_LEFT:return keyboardDirections&&!!(mask&(1U<<6));
        case RETROK_RIGHT:return keyboardDirections&&!!(mask&(1U<<7));
        case RETROK_RETURN:return !!(mask&(1U<<1));
        case RETROK_SPACE:return !running&&!!(mask&(1U<<3));
        case RETROK_ESCAPE:return !!(mask&(1U<<2));
        case RETROK_F1:return !!(mask&(1U<<9));
        case RETROK_F3:return !!(mask&(1U<<10));
        case RETROK_F5:return !!(mask&(1U<<11));
        case RETROK_F7:return !!(mask&(1U<<12));
        case RETROK_n:return !!(mask&(1U<<13));
        case RETROK_1:return !!(mask&(1U<<14));
        case RETROK_2:return !!(mask&(1U<<15));
        default:return 0;
        }
    }
    // C64 port 1 shares CIA lines with the keyboard. Boot menu keystrokes
    // must not also pull joystick lines low and change trainer selections.
    if(!running && keyboardDirections && device==RETRO_DEVICE_JOYPAD)return 0;
    return player < 2 && device == RETRO_DEVICE_JOYPAD && id < 16 && (joypadMask[player] & (1U << id)) ? 1 : 0;
}
template<class T> T symbol(void *library, const char *name) {
    auto value = reinterpret_cast<T>(dlsym(library, name));
    if (!value) throw std::runtime_error(std::string("Eksik çekirdek işlevi: ") + name);
    return value;
}
}
extern "C" void magicboxGamePinSound() { mbGamePinCPU(0); }
int main(int argc, char **argv) {
    std::map<std::string, std::string> arguments;
    for (int i = 1; i + 1 < argc; i += 2) arguments[argv[i]] = argv[i + 1];

    int fd = -1; void *library = nullptr; int result = 1;
    try {
        signal(SIGINT, interruptedSignal); signal(SIGTERM, interruptedSignal);
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        mbGamePinCPU(1);
        const auto rom = arguments.at("--rom"), path = arguments.at("--shared");
        const bool fresh = !std::filesystem::exists(path);
        fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC | (fresh ? O_CREAT | O_EXCL : 0), 0600);
        if (fd < 0 || (fresh && ftruncate(fd, sizeof(Shared)))) throw std::runtime_error("Oyun belleği açılamadı.");
        struct stat info{}; if (fstat(fd, &info) || info.st_size != sizeof(Shared)) throw std::runtime_error("Oyun belleği uyumsuz.");
        shared = static_cast<Shared *>(mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        if (shared == MAP_FAILED) { shared = nullptr; throw std::runtime_error("Oyun belleği eşlenemedi."); }
        if (fresh) new(shared) Shared();
        if (shared->magic != Magic || shared->version != Version) throw std::runtime_error("Oyun protokolü uyumsuz.");

#ifdef MAGICBOX_SNES
        const char *defaultSystemDirectory = "/usr/share/magicbox/games/bios/snes";
#else
        const char *defaultSystemDirectory = "/usr/share/magicbox/games/bios/amiga";
#endif
        systemDirectory = arguments.count("--system") ? arguments.at("--system") : defaultSystemDirectory;
#ifdef MAGICBOX_OPENBOR
        // Keep the game worker bounded while Enigma2 owns the display.
        const auto openBOR = MagicBoxOpenBOR::options(rom);
        if (openBOR.engine == "startup_cache") {
            unsetenv("MB_SPRITE_BUILD");
            unsetenv("MB_SPRITE_READ");
            const auto cache = MagicBoxOpenBOR::preparedSprites(rom);
            if (!cache.empty()) setenv("MB_SPRITE_READ", cache.c_str(), 1);
            fprintf(stderr, "OPENBOR_PREPARED_SPRITES enabled=%d\n", !cache.empty());
        }
        const bool diskMemory = openBOR.expandedMemory && MagicBoxOpenBOR::acquireDiskMemory();
        const rlim_t maxAddressSpace = (diskMemory ? 512ULL : 80ULL) * 1024 * 1024;
        if (diskMemory) variables["magicbox_openbor_disk_memory"] = "enabled";
        fprintf(stderr, "OPENBOR_MEMORY expanded=%d\n", diskMemory);
        rlimit limit{};
        if (getrlimit(RLIMIT_AS, &limit)) throw std::runtime_error("Oyun bellek sınırı okunamadı.");
        limit.rlim_cur = std::min(limit.rlim_cur, maxAddressSpace);
        if (setrlimit(RLIMIT_AS, &limit)) throw std::runtime_error("Oyun bellek sınırı ayarlanamadı.");
        // Reserve address space for assets and presentation buffers on the Duo.
        // The libretro engine and presentation workers otherwise each reserve
        // the libc default stack, even though they use much less at startup.
        pthread_attr_t workerAttributes{};
        if (pthread_attr_init(&workerAttributes)) throw std::runtime_error("OpenBOR iş parçacığı ayarları başlatılamadı.");
        int stackError = pthread_attr_setstacksize(&workerAttributes, 2 * 1024 * 1024);
        if (!stackError) stackError = pthread_setattr_default_np(&workerAttributes);
        pthread_attr_destroy(&workerAttributes);
        if (stackError) throw std::runtime_error("OpenBOR iş parçacığı yığını ayarlanamadı.");
        const MagicBoxStart::Profile bootProfile;
#elif defined(MAGICBOX_AMIGA_WHDLOAD)
        variables["puae_video_resolution"] = "lores";
        variables["puae_video_vresolution"] = "single";
        variables["puae_gfx_colors"] = "16bit";
        variables["puae_gfx_framerate"] = "disabled";
        variables["puae_cpu_compatibility"] = "normal";
        variables["puae_floppy_sound"] = "100";
        variables["puae_retropad_options"] = "jump";
        const MagicBoxStart::Profile bootProfile;
#elif defined(MAGICBOX_SNES)
        const MagicBoxStart::Profile bootProfile;
#else
        variables["vice_sid_engine"]="FastSID";
        variables["vice_sound_sample_rate"]="22050";
        variables["vice_autoloadwarp"]="disabled";
        variables["vice_autostart"]="enabled";
        variables["vice_warp_boost"]="disabled";
        variables["vice_c64_model"]="C64 PAL auto";
        variables["vice_vicii_filter"]="disabled";
        variables["vice_drive_true_emulation"]="disabled";
        variables["vice_audio_leak_emulation"]="disabled";
        const auto bootProfile=MagicBoxStart::profile(MagicBoxStart::profileHash(rom),"/usr/share/magicbox/games");
#endif
#ifdef MAGICBOX_STATIC_AMIGA
        // The statically linked A500 engine applies these RAM preferences
        // before allocating memory. Its 5 MiB state includes this extra bank.
        extern int sf2000_slowram;
        extern unsigned prefs_bogomem_size;
        sf2000_slowram=bootProfile.slowramKiB/512;
        prefs_bogomem_size=bootProfile.slowramKiB*1024;
#endif
        fprintf(stderr,"START_PROFILE frames=%u port=%u first_key=%u playing_key=%u\n",
                bootProfile.frames,bootProfile.port,bootProfile.startKey,bootProfile.playStartKey);
        variables["magicbox_c64_joyport"]=bootProfile.port==1?"1":"2";
        saveDirectory = arguments.count("--save") ? arguments.at("--save") : "/tmp";
        const auto content=std::filesystem::path(rom);
        if(content.parent_path().parent_path().filename()=="roms"&&
           (!arguments.count("--save")||saveDirectory=="/media/hdd/games/saves"))
            saveDirectory=(content.parent_path().parent_path().parent_path()/"saves").string();
        if (!std::filesystem::is_regular_file(rom)) throw std::runtime_error("Oyun dosyası bulunamadı.");
#ifdef MAGICBOX_STATIC_AMIGA
        // The executable owns this core; keep cache identity tied to its code.
        const std::string coreIdentity="/proc/self/exe";
        fprintf(stderr,"STATIC_AMIGA_CORE\n");
#define CORE(NAME) auto NAME = &::NAME
#else
#ifdef MAGICBOX_OPENBOR
        const std::string coreIdentity = MagicBoxOpenBOR::corePath(arguments.at("--core"), openBOR);
#elif defined(MAGICBOX_SNES)
        auto cartridge = loadSnesContent(rom, systemDirectory);
        const std::filesystem::path requestedCore = arguments.at("--core");
        const auto normalCore = snesCorePath(requestedCore, cartridge);
        std::string cartridgeIdentity;
        const auto ntscProfile = snesProfile(content, cartridge, false, cartridgeIdentity);
        const auto palProfile = snesProfile(content, cartridge, true, cartridgeIdentity);
        const bool normalSnes = requestedCore.filename() == "snes_libretro.so" &&
                                normalCore == requestedCore.string();
        const bool startupProfile = ntscProfile == SnesProfile::NtscStaticStartup;
        const bool timedSpcProfile = ntscProfile == SnesProfile::NtscStaticSpc;
        const bool staticProfile = normalSnes &&
                                   (startupProfile || timedSpcProfile || ntscProfile == SnesProfile::NtscStatic);
#ifdef MAGICBOX_STATIC_SNES
        const bool embeddedCore = staticProfile;
#else
        const bool embeddedCore = false;
        if (staticProfile) {
            const char *runnerName = "magicbox-game-snes-static";
            if (timedSpcProfile)
                runnerName = "magicbox-game-snes-static-spc";
            else if (startupProfile)
                runnerName = "magicbox-game-snes-static-startup";
            const auto runner = requestedCore.parent_path() / runnerName;
            execv(runner.c_str(), argv);
            if (startupProfile || timedSpcProfile) {
                const auto hddRunner = content.parent_path().parent_path().parent_path() /
                    ".snes-runtime" / runnerName;
                execv(hddRunner.c_str(), argv);
            }
        }
#endif
#ifndef MAGICBOX_STATIC_SNES
        const bool ntscStartupRaster = ntscProfile == SnesProfile::NtscRasterStartup;
        const bool ntscPcmRaster = ntscProfile == SnesProfile::NtscRasterPcm;
        const bool ntscReserveRaster = ntscProfile == SnesProfile::NtscRasterReserve || ntscPcmRaster;
        const bool ntscFramesRaster = ntscProfile == SnesProfile::NtscRasterFrames;
        const bool ntscRasterSpc = ntscProfile == SnesProfile::RasterSpc;
        const bool rasterSpc = ntscRasterSpc || palProfile == SnesProfile::RasterSpc;
        const bool ntscRaster = ntscRasterSpc || ntscProfile == SnesProfile::NtscRaster || ntscStartupRaster ||
                                ntscReserveRaster || ntscFramesRaster;
        if (normalSnes && (ntscRaster || rasterSpc || palProfile == SnesProfile::PalRaster51 ||
                           palProfile == SnesProfile::PalRaster52 || palProfile == SnesProfile::PalRasterStartup)) {
            const auto gameDirectory = content.parent_path().parent_path().parent_path();
            const char *runtime = "snes-raster";
            if (rasterSpc)
                runtime = "snes-raster-spc";
            else if (palProfile == SnesProfile::PalRaster52)
                runtime = "snes-raster-52";
            else if (ntscFramesRaster)
                runtime = "snes-raster-frames";
            else if (ntscReserveRaster)
                runtime = "snes-raster-reserve";
            else if (palProfile == SnesProfile::PalRasterStartup || ntscStartupRaster)
                runtime = "snes-raster-startup";
            const std::filesystem::path paths[] = {
                requestedCore.parent_path() / runtime,
                gameDirectory / ".snes-runtime" / runtime
            };
            const char *engineName = ntscRaster ? "snespgo_libretro.so" : "snes_libretro.so";
            const char *runnerName = ntscPcmRaster ? "magicbox-game-snes-pcm" : "magicbox-game-snes";
            for (const auto &directory : paths) {
                std::error_code status;
                const auto runner = directory / runnerName;
                if (!std::filesystem::is_regular_file(runner, status) ||
                    !std::filesystem::is_regular_file(directory / engineName, status))
                    continue;
                auto core = (directory / "snes_libretro.so").string();
                auto forwarded = std::vector<char *>(argv, argv + argc + 1);
                for (int i = 1; i + 1 < argc; i += 2) {
                    if (std::strcmp(argv[i], "--core") == 0) forwarded[i + 1] = core.data();
                }
                execv(runner.c_str(), forwarded.data());
            }
        }
        if (normalSnes && ntscProfile == SnesProfile::NtscPacked) {
            const auto runner = requestedCore.parent_path() / "magicbox-game-snes-packed";
            auto core = (requestedCore.parent_path() / "snespacked_libretro.so").string();
            auto forwarded = std::vector<char *>(argv, argv + argc + 1);
            for (int i = 1; i + 1 < argc; i += 2) {
                if (std::strcmp(argv[i], "--core") == 0) forwarded[i + 1] = core.data();
            }
            execv(runner.c_str(), forwarded.data());
        }
#endif
        const bool reuseProfile = ntscProfile == SnesProfile::NtscRasterReuse;
        const auto optimizedCore = requestedCore.parent_path() /
                                   (reuseProfile ? "snesreuse_libretro.so" : "snespgo_libretro.so");
        std::error_code coreStatus;
        const bool profileUsesPgo = palProfile == SnesProfile::PalRefillPgo || ntscProfile == SnesProfile::NtscPgo ||
                                    ntscProfile == SnesProfile::NtscRefill || ntscProfile == SnesProfile::NtscRefillPcm ||
                                    ntscProfile == SnesProfile::NtscRefillClock ||
                                    ntscProfile == SnesProfile::NtscRefillClock16 || ntscProfile == SnesProfile::NtscRaster || reuseProfile;
        bool usePgo = profileUsesPgo && normalSnes &&
                      std::filesystem::is_regular_file(optimizedCore, coreStatus);
        std::string coreIdentity = usePgo ? optimizedCore.string() : normalCore;
#else
        const std::string coreIdentity = arguments.at("--core");
#endif
#ifdef MAGICBOX_STATIC_SNES
        if (!embeddedCore)
#endif
            library=dlopen(coreIdentity.c_str(),RTLD_NOW|RTLD_LOCAL);
#ifdef MAGICBOX_SNES
        if (!library && usePgo) {
            usePgo = false;
            coreIdentity = normalCore;
            library = dlopen(coreIdentity.c_str(), RTLD_NOW | RTLD_LOCAL);
        }
#endif
#ifdef MAGICBOX_STATIC_SNES
        if (!library && !embeddedCore) throw std::runtime_error(dlerror());
        if (embeddedCore) fprintf(stderr, "STATIC_SNES_CORE\n");
#define CORE(NAME) auto NAME = embeddedCore ? &::NAME : symbol<decltype(&::NAME)>(library, #NAME)
#else
        if(!library)throw std::runtime_error(dlerror());
#define CORE(NAME) auto NAME = symbol<decltype(&::NAME)>(library,#NAME)
#endif
#endif
        CORE(retro_set_environment); CORE(retro_set_video_refresh); CORE(retro_set_audio_sample);
        CORE(retro_set_audio_sample_batch); CORE(retro_set_input_poll); CORE(retro_set_input_state);
        CORE(retro_get_system_info); CORE(retro_init); CORE(retro_deinit); CORE(retro_get_system_av_info); CORE(retro_load_game);
        CORE(retro_unload_game); CORE(retro_run);
#ifdef MAGICBOX_SNES
        CORE(retro_get_memory_data); CORE(retro_get_memory_size);
#else
        CORE(retro_serialize_size); CORE(retro_serialize); CORE(retro_unserialize);
#endif
#undef CORE
        retro_set_environment(environment); retro_set_video_refresh(video);
        retro_set_audio_sample(sample); retro_set_audio_sample_batch(samples);
        retro_set_input_poll(poll); retro_set_input_state(input); retro_init();
        retro_system_info systemInfo{};retro_get_system_info(&systemInfo);
        keyboardDirections=systemInfo.valid_extensions&&std::string(systemInfo.valid_extensions).find("d64")!=std::string::npos;
#ifdef MAGICBOX_OPENBOR
        const std::string gameContent = MagicBoxOpenBOR::contentPath(rom, openBOR);
#else
        const auto &gameContent = rom;
#endif
        retro_game_info game{gameContent.c_str(), nullptr, 0, nullptr};
#ifdef MAGICBOX_SNES
        if (systemInfo.need_fullpath) throw std::runtime_error("SNES çekirdeği kartuş belleğini desteklemiyor.");
        game.data = cartridge.data();
        game.size = cartridge.size();
#endif
        if (!retro_load_game(&game)) {
            retro_deinit();
#ifdef MAGICBOX_OPENBOR
            throw std::runtime_error(coreMessage.empty() ? "OpenBOR oyunu yüklenemedi." : coreMessage);
#else
            throw std::runtime_error("ROM seti çekirdekle eşleşmiyor veya gerekli BIOS eksik.");
#endif
        }
#ifdef MAGICBOX_SNES
        CartridgeSave save(saveDirectory, rom, retro_get_memory_data(RETRO_MEMORY_SAVE_RAM),
                           retro_get_memory_size(RETRO_MEMORY_SAVE_RAM));
#else
        retro_run();frameAudio.clear(); // Finish the cold reset before restoring a prepared screen.
#endif
        retro_system_av_info av{}; retro_get_system_av_info(&av);
        if (av.timing.fps < 1 || av.timing.fps > 120) throw std::runtime_error("Geçersiz oyun zamanlaması.");
        shared->fps1000.store(av.timing.fps * 1000);
        shared->aspect1000.store((av.geometry.aspect_ratio > 0 ? av.geometry.aspect_ratio : 4.0 / 3.0) * 1000);
#ifdef MAGICBOX_SNES
        const auto &profile = bootProfile;
#else
        MagicBoxStart::Cache initial(saveDirectory,rom,coreIdentity,systemDirectory,retro_serialize_size());
        fprintf(stderr,"INITIAL_STATE_LOOKUP bytes=%zu\n",retro_serialize_size());
        bool restoredInitial=initial.load(retro_unserialize);
        fprintf(stderr,"INITIAL_STATE_LOOKUP_DONE restored=%d\n",restoredInitial?1:0);
        if(restoredInitial)fprintf(stderr,"INITIAL_STATE_RESTORED\n");
        auto profile=bootProfile;
        if(!restoredInitial&&profile.frames) {
            fprintf(stderr,"INITIAL_STATE_PREPARING frames=%u\n",profile.frames);
            for(unsigned frame=1;frame<profile.frames&&!interrupted&&!shared->stop.load();++frame) {
                for(const auto &key:profile.keys)if(key.frame==frame)bootInput=key.mask;
                frameAudio.clear();retro_run();
            }
            bootInput=0;frameAudio.clear();
            if(interrupted||shared->stop.load())throw std::runtime_error("Oyun hazırlığı iptal edildi.");
            if(initial.store(retro_serialize))fprintf(stderr,"INITIAL_STATE_CREATED\n");
        }
#endif
        frameAudio.clear();
        audio = std::make_unique<Audio>();
        const bool adaptAudioClock = systemInfo.library_name && std::string(systemInfo.library_name) == "uae4all";
#ifdef MAGICBOX_SNES
        const bool palTiming = av.timing.fps >= 49.0 && av.timing.fps <= 51.0;
        const auto videoProfile = palTiming || (av.timing.fps >= 55.0 && av.timing.fps <= 61.0)
            ? (palTiming ? palProfile : ntscProfile) : SnesProfile::None;
        const bool bufferedPalPcm = videoProfile == SnesProfile::PalDeepPcm;
        const bool deepPal = bufferedPalPcm || videoProfile == SnesProfile::PalDeep;
        const bool fastPcm = (embeddedCore && videoProfile == SnesProfile::NtscStatic) ||
                             (usePgo && videoProfile == SnesProfile::NtscRasterReuse);
        const bool largeNtscPcm = fastPcm || ((videoProfile == SnesProfile::NtscRefillClock16 ||
                                             videoProfile == SnesProfile::NtscRaster) && usePgo);
        const bool trimNtscClock = largeNtscPcm || (videoProfile == SnesProfile::NtscRefillClock && usePgo);
        const bool refillPal = videoProfile == SnesProfile::PalRefill || videoProfile == SnesProfile::PalRaster52 ||
                               videoProfile == SnesProfile::PalRaster51 || videoProfile == SnesProfile::PalRasterStartup ||
                               (videoProfile == SnesProfile::PalRefillPgo && usePgo);
        const bool refillQueue = trimNtscClock || refillPal ||
                                 ((videoProfile == SnesProfile::NtscRefill ||
                                   videoProfile == SnesProfile::NtscRefillPcm) && usePgo);
        const bool adjustedPal = deepPal || refillPal || videoProfile == SnesProfile::PalStandard;
        const bool bufferedNtsc = videoProfile == SnesProfile::NtscDeep ||
                                  (videoProfile == SnesProfile::NtscPgo && usePgo);
        const double playbackFps = adjustedPal ? 51.0 : av.timing.fps;
        const double audioRate = adjustedPal ? av.timing.sample_rate * playbackFps / av.timing.fps : av.timing.sample_rate;
        unsigned audioPeriods = bufferedNtsc || bufferedPalPcm ? 8 : 6;
        if (largeNtscPcm) audioPeriods = 16;
        else if (refillQueue) audioPeriods = palTiming || trimNtscClock || videoProfile == SnesProfile::NtscRefillPcm ? 12 : 10;
        const double audioFeedbackGain = fastPcm ? 0.12 : (trimNtscClock ? 0.03 : 0.0);
        audio->start(audioRate, playbackFps, adaptAudioClock, audioPeriods, audioFeedbackGain);
#else
        const double playbackFps = av.timing.fps;
        audio->start(av.timing.sample_rate, playbackFps, adaptAudioClock);
#endif
        if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı başlatılamadı.");
        mbSetPresentLease(std::stoi(arguments.at("--present-fd")),std::stoul(arguments.at("--lease-offset")),std::stoul(arguments.at("--lease-bytes")));
#ifdef MAGICBOX_SNES
        auto reserve = MBAsyncDisplay::Reserve::Standard;
        if (refillQueue) reserve = MBAsyncDisplay::Reserve::Refill;
        else if (bufferedNtsc || deepPal) reserve = MBAsyncDisplay::Reserve::Deep;
        directDisplay=std::make_unique<MBAsyncDisplay>(adjustedPal || bufferedNtsc || refillQueue ? playbackFps : 0.0,
                                                     reserve);
#else
        directDisplay=std::make_unique<MBAsyncDisplay>();
#endif
#ifdef MAGICBOX_C64
        using FrameStartControls = void (*)(bool);
        auto frameStartControls = reinterpret_cast<FrameStartControls>(
            dlsym(library, "magicbox_c64_frame_start_controls"));
        if (frameStartControls) frameStartControls(true);
        std::string outputMode;
        std::ifstream("/proc/stb/video/videomode") >> outputMode;
        const bool palVsyncClock = frameStartControls && playbackFps == 50.0 && outputMode == "pal";
        const int palStatus = palVsyncClock ? open("/dev/magicbox-present", O_RDONLY | O_CLOEXEC) : -1;
        if (palVsyncClock && palStatus < 0) throw std::runtime_error("PAL VSync saati açılamadı.");
        struct CloseReadback {
            int fd;
            ~CloseReadback() { if (fd >= 0) close(fd); }
        } palReadback{palStatus};
        fprintf(stderr, "C64_FRAME_START controls=%d pal_vsync=%d\n", frameStartControls != nullptr, palVsyncClock);
#endif
        pads.poll();
        shared->ready.store(1);

        liveStartKey=profile.startKey;
        nextStartKey=profile.playStartKey;
        liveStartPad=profile.firstPad;
        nextStartPad=profile.playPad;
        if(profile.frames)keyboardDirections=false;
        running=true;
        auto start = Clock::now(), next = start;
        const auto period = std::chrono::nanoseconds(static_cast<long long>(1000000000.0 / playbackFps));
        while (!interrupted && !shared->stop.load()) {
#ifndef MAGICBOX_SNES
            const auto initialRequest=std::filesystem::path(path).parent_path()/"initial.save";
            if(std::filesystem::exists(initialRequest)) {
                bool stored=initial.store(retro_serialize);
                std::filesystem::remove(initialRequest);
                std::ofstream(std::filesystem::path(path).parent_path()/"initial.result") << (stored?1:0) << '\n';
                fprintf(stderr,"INITIAL_STATE_CAPTURED success=%d\n",stored?1:0);
            }
#endif
            if (shared->paused.load()) { poll(); directDisplay->sync(); audio->pause(true); std::this_thread::sleep_for(std::chrono::milliseconds(10)); next = Clock::now(); continue; }
            const auto workBegin=Clock::now();
            audio->pause(false); audio->status();
            const auto beforeVideo=shared->videoFrames.load();
            frameAudio.clear();
            retro_run();
#ifdef MAGICBOX_OPENBOR
            if (openBORVideoError) throw std::runtime_error(shared->error);
            if (shared->stop.load() && shared->videoFrames.load()==beforeVideo) break;
#endif
            audio->frameClock(frameAudio.size()/2,std::chrono::duration<double>(Clock::now()-workBegin).count());
            if(!frameAudio.empty())audio->samples(frameAudio.data(),frameAudio.size()/2);
            if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı hata verdi.");
            if(shared->videoFrames.load()!=beforeVideo+1)throw std::runtime_error("Core frame was skipped or duplicated");
            shared->frames.fetch_add(1);
            shared->durationMs.store(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
#ifdef MAGICBOX_SNES
            // This profile uses the bounded display FIFO as producer backpressure.
            if (refillQueue) continue;
#endif
#ifdef MAGICBOX_C64
            if (palVsyncClock) {
                // Phase each CPU frame from the last selected hardware surface.
                // This keeps at most one pending frame and leaves 17 ms for
                // emulation/transfer before the next PAL field.
                directDisplay->sync();
                mb_present_status status{};
                if (ioctl(palStatus, MB_PRESENT_STATUS, &status) ||
                    status.last_sequence != shared->frames.load() || !status.active)
                    throw std::runtime_error("PAL VSync zaman damgası alınamadı.");
                const auto acknowledged = Clock::time_point(
                    std::chrono::seconds(status.last_sec) + std::chrono::nanoseconds(status.last_nsec));
                std::this_thread::sleep_until(acknowledged + std::chrono::milliseconds(3));
                continue;
            }
#endif
            next += period;
            if (Clock::now() < next) std::this_thread::sleep_until(next);
            else if (Clock::now() - next > std::chrono::seconds(1)) next = Clock::now();
        }
        directDisplay->sync();
        fprintf(stderr,"GAME_FIFO_DRAINED frames=%u video=%u\n",shared->frames.load(),shared->videoFrames.load());
#ifdef MAGICBOX_SNES
        save.store();
#endif
        retro_unload_game(); retro_deinit(); result = 0;
    } catch (const std::exception &error) {
        fprintf(stderr, "%s\n", error.what());
        if (shared) std::snprintf(shared->error, sizeof(shared->error), "%s", error.what());
    }
    pads.close();
    directDisplay.reset();audio.reset(); if (library) dlclose(library);
    if (shared) { shared->exited.store(result + 1); munmap(shared, sizeof(Shared)); }
    if (fd >= 0) ::close(fd);
    return result;
}
