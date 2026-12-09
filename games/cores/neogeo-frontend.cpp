#include <fstream>
#include <pthread.h>
#include <system_error>
#include "src/burn/drv/neogeo/mb-neo-deferred.h"
#include <cstdlib>
/* Native libretro host for Magic Box. SPDX-License-Identifier: GPL-2.0-or-later */
#include "libretro.h"
#include "gameprotocol.h"
#include "gamepad.h"
#include "core-video.h"
#define MB_ASYNC_RGB565_TRANSFER
#include "magicbox_async_display.h"
#include "magicbox_resample.h"
#include "magicbox_audioclock.h"
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <linux/input.h>
#include <map>
#include <memory>
#include <new>
#include <signal.h>
#include <stdexcept>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace MagicBoxGame;
using Clock = std::chrono::steady_clock;
namespace {
Shared *shared = nullptr;
std::unique_ptr<MBAsyncDisplay> directDisplay;
volatile sig_atomic_t interrupted = 0;
unsigned pixelFormat = RETRO_PIXEL_FORMAT_0RGB1555;
std::string systemDirectory, saveDirectory;
bool mappedSprites = false;
std::map<std::string, std::string> variables;
retro_audio_buffer_status_callback audioBuffer{};
void videoIndexed(const void *,unsigned,unsigned,size_t,const uint32_t *,unsigned);
void interruptedSignal(int) { interrupted = 1; }
void logMessage(enum retro_log_level, const char *format, ...) {
    va_list args; va_start(args, format); vfprintf(stderr, format, args); va_end(args);
}



bool environment(unsigned command, void *data) {
    switch (command) {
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
            variables[value->key] = choices.substr(0, choices.find('|'));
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
    if(!data||!palette||!width||!height||width>Width||height>Height||pitch<width||!colors||colors>256)
        throw std::runtime_error("Invalid indexed frame with frame skipping disabled");
    uint32_t padded[256]{};memcpy(padded,palette,colors*4);
    if(!directDisplay->frame(data,width,height,pitch,2,padded,shared->frames.load()+1))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
}
void renderVideo(const void *data,unsigned width,unsigned height,size_t pitch,unsigned sequence) {
    if(!data||!width||!height||width>Width||height>Height)
        throw std::runtime_error("Invalid or missing frame with frame skipping disabled");
    if(!directDisplay->frame(data,width,height,pitch,pixelFormat,nullptr,sequence))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
}
void renderOwned(std::vector<uint16_t> &pixels,unsigned width,unsigned height,unsigned sequence) {
    if (pixelFormat != RETRO_PIXEL_FORMAT_RGB565)
        throw std::runtime_error("Native owned frame requires RGB565");
    if (!directDisplay->takeRGB565(pixels,width,height,sequence))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
}
void video(const void *data,unsigned width,unsigned height,size_t pitch) {
    renderVideo(data,width,height,pitch,shared->frames.load()+1);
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
    unsigned deviceRate = 48000, periodFrames = 1024, prefillPeriods = 8;
    double sourceRate = 48000;
    MBResampler resampler;
    MagicBoxAudio::Clock sourceClock;
    double audioCPUSeconds=0;
    static double threadCPU(){timespec t{};clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec+t.tv_nsec/1e9;}
    std::vector<int16_t> converted;
public:
    void start(double requestedRate,double fps, unsigned prefill) {
        prefillPeriods = prefill;
        sourceRate = requestedRate;sourceClock.configure(requestedRate,fps);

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
            !sw_params_set_start_threshold(pcm, software, period * prefillPeriods) && !sw_params_set_avail_min(pcm, software, period) &&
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
        isPaused = value;sourceClock.reset();
    }
    void frameClock(size_t frames,double seconds){
        const double rate=sourceClock.frame(frames,seconds+audioCPUSeconds,shared->queuedAudioFrames.load(),periodFrames*prefillPeriods);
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
        shared->audioFrames.fetch_add(frames);
        uint32_t peak=0;for(size_t i=0;i<frames*2;++i)peak=std::max<uint32_t>(peak,std::abs(static_cast<int>(data[i])));
        if(peak>shared->audioPeak.load())shared->audioPeak.store(peak);
        if (!pcm) return frames;
        // Tested fixed-point linear interpolation with a reusable buffer.
        converted.resize((static_cast<size_t>(frames * deviceRate / sourceRate) + 4) * 2);
        const double cpuBefore=threadCPU();
        const auto outputFrames = resampler.run(data, frames, converted.data());
        size_t done = 0;
        while (done < outputFrames && !interrupted && !shared->stop.load()) {
            long result = write(pcm, converted.data() + done * 2, outputFrames - done);
            if (result < 0) {
                if (result == -EPIPE) { shared->audioUnderruns.fetch_add(1); fprintf(stderr,"AUDIO_UNDERRUN frame=%u paused=%u\n",shared->frames.load(),shared->paused.load()); }
                if (recover(pcm, result, 1) < 0) { shared->audioError.store(4); break; }
            } else if (result) { done += result; shared->pcmFrames.fetch_add(result); }
            else break;
        }
        audioCPUSeconds=std::max(0.0,threadCPU()-cpuBefore);
        return frames;
    }
    ~Audio() { if (pcm && close) close(pcm); if (library) dlclose(library); }
};
std::unique_ptr<Audio> audio;
std::vector<int16_t> frameAudio;
size_t samples(const int16_t *data,size_t frames){if(data&&frames)frameAudio.insert(frameAudio.end(),data,data+frames*2);return frames;}
void sample(int16_t left,int16_t right){frameAudio.push_back(left);frameAudio.push_back(right);}
MagicBoxPad::Hub pads;
unsigned inputMask[2]{};
bool padAxes = false;
Clock::time_point backHeld{};
void poll() {
    pads.poll();
    shared->padCount.store(pads.count());
    shared->padEvents.store(pads.events);
    shared->padConnects.store(pads.connects);
    for (unsigned player=0;player<2;++player) {
        const auto buttons=pads.mask(player);
        shared->padInput[player].store(buttons);
        inputMask[player]=shared->input[player].load()|buttons;
    }
    if(pads.mask(0)&(1U<<MagicBoxPad::Back)) {
        if(backHeld==Clock::time_point{})backHeld=Clock::now();
        if(Clock::now()-backHeld>=std::chrono::seconds(2))shared->stop.store(1);
    }else backHeld={};
}
int16_t input(unsigned player, unsigned device, unsigned index, unsigned id) {
    if (player >= 2) return 0;
    const unsigned buttons = inputMask[player];
    if (device == RETRO_DEVICE_JOYPAD)
        return id < 16 && (buttons & (1U << id));
    if (!padAxes || device != RETRO_DEVICE_ANALOG || index != RETRO_DEVICE_INDEX_ANALOG_LEFT)
        return 0;

    // Existing gamepad profiles map the D-pad and left stick to these directions.
    // The Neo Geo trackball and paddle consume a signed relative delta per frame.
    if (id == RETRO_DEVICE_ID_ANALOG_X)
        return 16384 * (int(bool(buttons & (1U << MagicBoxPad::Right))) -
                        int(bool(buttons & (1U << MagicBoxPad::Left))));
    if (id == RETRO_DEVICE_ID_ANALOG_Y)
        return 16384 * (int(bool(buttons & (1U << MagicBoxPad::Down))) -
                        int(bool(buttons & (1U << MagicBoxPad::Up))));
    return 0;
}
template<class T> T symbol(void *library, const char *name) {
    auto value = reinterpret_cast<T>(dlsym(library, name));
    if (!value) throw std::runtime_error(std::string("Eksik çekirdek işlevi: ") + name);
    return value;
}
}
extern "C" uint8_t *magicboxNeoMapBuffer(size_t bytes, const char *purpose) {
    constexpr size_t minimumBufferBytes = 8 * 1024 * 1024;
    if (bytes < minimumBufferBytes) return nullptr;

    struct stat root{}, destination{};
    struct statfs filesystem{};
    if (stat("/", &root) || stat(saveDirectory.c_str(), &destination) ||
        root.st_dev == destination.st_dev || statfs(saveDirectory.c_str(), &filesystem) ||
        filesystem.f_type == 0x01021994)
        return nullptr;

    std::string scratch = saveDirectory + "/.magicbox-neogeo-buffer-XXXXXX";
    const int fd = mkstemp(scratch.data());
    if (fd < 0) return nullptr;
    // The inode belongs to this mapping. Kernel cleanup also covers a killed worker.
    if (unlink(scratch.c_str()) != 0) {
        close(fd);
        return nullptr;
    }
    if (posix_fallocate(fd, 0, bytes) != 0) {
        close(fd);
        return nullptr;
    }
    void *mapped = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) return nullptr;
    fprintf(stderr, "NEOGEO_HDD_BUFFER %s bytes=%zu\n", purpose, bytes);
    return static_cast<uint8_t *>(mapped);
}

extern "C" void magicboxNeoPinRenderer() { mbGamePinCPU(0); }

namespace {

constexpr size_t spriteWriteChunk = 512 * 1024;
constexpr size_t spriteDirectAlignment = 4096;

bool syncSpriteStore(int fd) {
    int status;
    do { status = fdatasync(fd); } while (status && errno == EINTR);
    return status == 0;
}

bool writeSpriteChunk(int fd, const uint8_t *data, size_t length, size_t offset, size_t alignment) {
    size_t written = 0;
    while (written < length) {
        const auto count = pwrite(fd, data + written, length - written, offset + written);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return false;
        written += count;
        if (written != length && written % alignment)
            return false;
    }
    return true;
}

bool writeDirectSprites(int fd, const uint8_t *source, size_t bytes) {
    if (bytes % spriteDirectAlignment)
        return false;
    void *memory = nullptr;
    if (posix_memalign(&memory, spriteDirectAlignment, spriteWriteChunk))
        return false;
    std::unique_ptr<void, decltype(&free)> allocation(memory, free);
    auto *buffer = static_cast<uint8_t *>(memory);
    const int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_DIRECT) == -1)
        return false;

    bool complete = true;
    for (size_t offset = 0; offset < bytes; offset += spriteWriteChunk) {
        const size_t length = std::min(spriteWriteChunk, bytes - offset);
        memcpy(buffer, source + offset, length);
        if (!writeSpriteChunk(fd, buffer, length, offset, spriteDirectAlignment)) {
            complete = false;
            break;
        }
    }
    const bool bufferedAgain = fcntl(fd, F_SETFL, flags) == 0;
    return complete && bufferedAgain && syncSpriteStore(fd);
}

}

#include "neo-compressed-sprites.h"

static bool useDirectSpriteStore;
static uint8_t *spriteStoreMapping;
static size_t spriteStoreBytes;

extern "C" uint8_t *magicboxNeoStoreSprites(const uint8_t *source, size_t bytes) {
    struct stat root{}, destination{};
    struct statfs filesystem{};
    if (stat("/", &root) || stat(saveDirectory.c_str(), &destination) ||
        root.st_dev == destination.st_dev || statfs(saveDirectory.c_str(), &filesystem) ||
        filesystem.f_type != 0xef53) {
        fprintf(stderr,"NEOGEO_SPRITE_STORE_STORAGE_FAILURE errno=%d fs=%lx\n",errno,static_cast<unsigned long>(filesystem.f_type));
        return nullptr;
    }

    std::string scratch = saveDirectory + "/.magicbox-neo-render-XXXXXX";
    const int fd = mkstemp(scratch.data());
    if (fd < 0) {
        fprintf(stderr,"NEOGEO_SPRITE_STORE_CREATE_FAILURE %d\n",errno);
        return nullptr;
    }
    const int removed = unlink(scratch.c_str());
    const int allocated = removed ? errno : posix_fallocate(fd, 0, bytes);
    if (allocated) {
        fprintf(stderr,"NEOGEO_SPRITE_STORE_ALLOC_FAILURE %d\n",allocated);
        close(fd);
        return nullptr;
    }

    const auto storeStart = std::chrono::steady_clock::now();
    if (useDirectSpriteStore && writeDirectSprites(fd, source, bytes)) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-storeStart).count();
        fprintf(stderr,"NEOGEO_SPRITE_STORE mode=direct milliseconds=%lld\n",static_cast<long long>(elapsed));
    } else {
        // Bound temporary cache pressure while the source buffer is still resident.
        constexpr size_t chunkBytes = 512 * 1024;
        for (size_t offset = 0; offset < bytes;) {
            const size_t length = std::min(chunkBytes, bytes - offset);
            size_t written = 0;
            while (written < length) {
                const auto count = write(fd, source + offset + written, length - written);
                if (count < 0 && errno == EINTR)
                    continue;
                if (count <= 0) {
                    fprintf(stderr,"NEOGEO_SPRITE_STORE_WRITE_FAILURE %d\n",errno);
                    close(fd);
                    return nullptr;
                }
                written += count;
            }
            if (fdatasync(fd)) {
                fprintf(stderr,"NEOGEO_SPRITE_STORE_SYNC_FAILURE %d\n",errno);
                close(fd);
                return nullptr;
            }
            posix_fadvise(fd, offset, length, POSIX_FADV_DONTNEED);
            offset += length;
        }
    }
    void *mapped = mmap(nullptr, bytes, PROT_READ, MAP_PRIVATE, fd, 0);
    const int mapError = errno;
    close(fd);
    if (mapped == MAP_FAILED) {
        fprintf(stderr,"NEOGEO_SPRITE_STORE_MAP_FAILURE %d\n",mapError);
        return nullptr;
    }
    spriteStoreMapping = static_cast<uint8_t *>(mapped);
    spriteStoreBytes = bytes;
    mappedSprites = true;
    fprintf(stderr, "NEOGEO_PAGED_DECODED_SPRITES bytes=%zu\n", bytes);
    return static_cast<uint8_t *>(mapped);
}

extern "C" bool magicboxNeoFlushBuffer(uint8_t *data, size_t bytes) {
    int result;
    do { result = msync(data, bytes, MS_SYNC); } while (result && errno == EINTR);
    return result == 0;
}

extern "C" void magicboxNeoUnmapBuffer(uint8_t *data, size_t bytes) {
    munmap(data, bytes);
}

int main(int argc, char **argv) {
    std::map<std::string, std::string> arguments;
    for (int i = 1; i + 1 < argc; i += 2) arguments[argv[i]] = argv[i + 1];

    int fd = -1; void *library = nullptr; int result = 1;
    try {
        signal(SIGINT, interruptedSignal); signal(SIGTERM, interruptedSignal);
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        mbGamePinCPU(1);
        const auto rom = arguments.at("--rom"), path = arguments.at("--shared");
        const auto gameId = std::filesystem::path(rom).stem();
        useDirectSpriteStore = gameId == "kof2003" || gameId == "samsho5" || gameId == "kof99";
        padAxes = gameId == "irrmaze" || gameId == "popbounc";
        const bool fresh = !std::filesystem::exists(path);
        fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC | (fresh ? O_CREAT | O_EXCL : 0), 0600);
        if (fd < 0 || (fresh && ftruncate(fd, sizeof(Shared)))) throw std::runtime_error("Oyun belleği açılamadı.");
        struct stat info{}; if (fstat(fd, &info) || info.st_size != sizeof(Shared)) throw std::runtime_error("Oyun belleği uyumsuz.");
        shared = static_cast<Shared *>(mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        if (shared == MAP_FAILED) { shared = nullptr; throw std::runtime_error("Oyun belleği eşlenemedi."); }
        if (fresh) new(shared) Shared();
        if (shared->magic != Magic || shared->version != Version) throw std::runtime_error("Oyun protokolü uyumsuz.");

        systemDirectory = std::filesystem::path(rom).parent_path();
        saveDirectory = arguments.count("--save") ? arguments.at("--save") : "/tmp";
        if (!std::filesystem::is_regular_file(rom)) throw std::runtime_error("Oyun ZIP dosyası bulunamadı.");
#define CORE(NAME) auto NAME = &::NAME
        CORE(retro_set_environment); CORE(retro_set_video_refresh); CORE(retro_set_audio_sample);
        CORE(retro_set_audio_sample_batch); CORE(retro_set_input_poll); CORE(retro_set_input_state);
        CORE(retro_init); CORE(retro_deinit); CORE(retro_get_system_av_info); CORE(retro_load_game);
        CORE(retro_unload_game); CORE(retro_run);
#undef CORE
        retro_set_environment(environment); retro_set_video_refresh(video);
        retro_set_audio_sample(sample); retro_set_audio_sample_batch(samples);
        retro_set_input_poll(poll); retro_set_input_state(input); retro_init();
        retro_game_info game{rom.c_str(), nullptr, 0, nullptr};
        if (!retro_load_game(&game)) { retro_deinit(); throw std::runtime_error("ROM seti çekirdekle eşleşmiyor veya gerekli BIOS eksik."); }
        if (spriteStoreMapping && (gameId == "kof99" || gameId == "kof2003" || gameId == "samsh5sp")) {
            const auto profile = gameId == "samsh5sp" ? SpriteProfile::SamuraiSpecial :
                                 gameId == "kof2003" ? SpriteProfile::Kof2003 : SpriteProfile::Kof99;
            const auto started = std::chrono::steady_clock::now();
            size_t stored = 0;
            madvise(spriteStoreMapping,spriteStoreBytes,MADV_SEQUENTIAL);
            try {
                stored = compressedSprites.prepare(spriteStoreMapping, spriteStoreBytes, profile);
            } catch (const std::bad_alloc &) {
                // The read-only HDD mapping remains available.
            }
            madvise(spriteStoreMapping,spriteStoreBytes,stored ? MADV_DONTNEED : MADV_NORMAL);
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now()-started).count();
            fprintf(stderr,"NEOGEO_COMPRESSED_SPRITES bytes=%zu milliseconds=%lld\n",
                    stored,static_cast<long long>(elapsed));
        }
        retro_system_av_info av{}; retro_get_system_av_info(&av);
        if (av.timing.fps < 1 || av.timing.fps > 120) throw std::runtime_error("Geçersiz oyun zamanlaması.");
        shared->fps1000.store(av.timing.fps * 1000);
        shared->aspect1000.store((av.geometry.aspect_ratio > 0 ? av.geometry.aspect_ratio : 4.0 / 3.0) * 1000);
        audio = std::make_unique<Audio>();
        const bool pagedSprites = mappedSprites;
        const bool extraAudioPrefill = gameId == "neodrift" || gameId == "kof99" || gameId == "zedblade";
        const unsigned audioPrefill = pagedSprites ? 16 : extraAudioPrefill ? 12 : 8;
        frameAudio.clear();
        audio->start(av.timing.sample_rate, av.timing.fps, audioPrefill);
        if (pagedSprites)
            fprintf(stderr, "NEOGEO_ALSA_PREFILL periods=16\n");
        else if (extraAudioPrefill)
            fprintf(stderr, "NEOGEO_ALSA_PREFILL periods=12\n");
        if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı başlatılamadı.");
        mbSetPresentLease(std::stoi(arguments.at("--present-fd")),std::stoul(arguments.at("--lease-offset")),std::stoul(arguments.at("--lease-bytes")));
        const bool rasterTimeline = gameId == "wh1" ||
            gameId == "galaxyfg" ||
            gameId == "zedblade" ||
            gameId == "strhoop" ||
            gameId == "wh2j" ||
            gameId == "karnovr" ||
            gameId == "neodrift" ||
            gameId == "ridhero" ||
            gameId == "sengoku2" ||
            gameId == "wh2" ||
            gameId == "neocup98";
        const bool parallelDrawing = pagedSprites || rasterTimeline ||
            gameId == "aof2" ||
            gameId == "breakers" ||
            gameId == "fightfev" ||
            gameId == "kabukikl" ||
            gameId == "kof95" ||
            gameId == "lastbld2" ||
            gameId == "maglord" ||
            gameId == "mslugx" ||
            gameId == "ninjamas" || gameId == "mslug" || gameId == "pspikes2" ||
            gameId == "gowcaizr" ||
            gameId == "miexchng" ||
            gameId == "twinspri" ||
            gameId == "ragnagrd" ||
            gameId == "tophuntr" ||
            gameId == "overtop" ||
            gameId == "bangbead" ||
            gameId == "mutnat" ||
            gameId == "kof94" ||
            gameId == "aodk" ||
            gameId == "whp";
        const bool deferred = gameId == "breakrev" || parallelDrawing;
        if (deferred) {
            pthread_attr_t attributes{};
            int status = pthread_attr_init(&attributes);
            if (status)
                throw std::system_error(status, std::generic_category(), "Initialize Neo Geo display thread attributes");
            status = pthread_attr_setstacksize(&attributes, 1024 * 1024);
            if (!status)
                status = pthread_setattr_default_np(&attributes);
            pthread_attr_destroy(&attributes);
            if (status)
                throw std::system_error(status, std::generic_category(), "Set Neo Geo display thread stack");
        }
        const bool pacedDrawing = pagedSprites || rasterTimeline;
        directDisplay=std::make_unique<MBAsyncDisplay>(pacedDrawing?av.timing.fps:0);
        if (pagedSprites) fprintf(stderr,"NEOGEO_DISPLAY_PACED readiness=3 capacity=4\n");
        if (deferred) {
            if (parallelDrawing) {
                MBNeo::startOwned(renderOwned, gameId == "pspikes2", rasterTimeline);
                fprintf(stderr,"NEOGEO_RGB565_OWNED_FIFO\n");
            } else MBNeo::start(renderVideo);
            fprintf(stderr,"NEOGEO_DRAW_PIPELINE capacity=2\n");
        }
        pads.poll();
        shared->ready.store(1);

        auto start = Clock::now(), next = start;
        const auto period = std::chrono::nanoseconds(static_cast<long long>(1000000000.0 / av.timing.fps));
        while (!interrupted && !shared->stop.load()) {
            if (shared->paused.load()) { poll(); MBNeo::wait(); directDisplay->sync(); audio->pause(true); std::this_thread::sleep_for(std::chrono::milliseconds(10)); next = Clock::now(); continue; }
            const auto workBegin=Clock::now();
            audio->pause(false); audio->status();
            const auto beforeVideo=shared->videoFrames.load();
            frameAudio.clear();retro_run();
            audio->frameClock(frameAudio.size()/2,std::chrono::duration<double>(Clock::now()-workBegin).count());
            if(!frameAudio.empty())audio->samples(frameAudio.data(),frameAudio.size()/2);
            if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı hata verdi.");
            const bool submitted = deferred
                ? MBNeo::published() == shared->frames.load() + 1
                : shared->videoFrames.load() == beforeVideo + 1;
            if (!submitted)
                throw std::runtime_error("Core frame was skipped or duplicated");
            shared->frames.fetch_add(1);
            shared->durationMs.store(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
            next += period;
            if (!pacedDrawing) {
                if (Clock::now() < next) std::this_thread::sleep_until(next);
                else if (Clock::now() - next > std::chrono::seconds(1)) next = Clock::now();
            }
        }
        MBNeo::wait();
        directDisplay->sync();
        MBNeo::stop();
        fprintf(stderr,"GAME_FIFO_DRAINED frames=%u video=%u\n",shared->frames.load(),shared->videoFrames.load());
        retro_unload_game(); retro_deinit(); result = 0;
    } catch (const std::exception &error) {
        fprintf(stderr, "%s\n", error.what());
        if (shared) std::snprintf(shared->error, sizeof(shared->error), "%s", error.what());
    }
    MBNeo::stop();
    pads.close();
    directDisplay.reset();audio.reset(); if (library) dlclose(library);
    if (shared) { shared->exited.store(result + 1); munmap(shared, sizeof(Shared)); }
    if (fd >= 0) ::close(fd);
    return result;
}
