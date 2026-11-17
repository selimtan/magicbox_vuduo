extern "C" {extern int MBScroll2CacheEnabled;}
extern "C" {extern int MBScroll3CacheEnabled;}
extern "C" {extern int MBTaskPollEnabled;}
#include <fstream>
#include <cstdlib>
extern "C" {extern int MBZ80QWaitEnabled;}
/* Native libretro host for Magic Box. SPDX-License-Identifier: GPL-2.0-or-later */
#include "libretro.h"
#include "gameprotocol.h"
#include "core-video.h"
#include "magicbox_async_display.h"
#include "magicbox_resample.h"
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
void video(const void *data,unsigned width,unsigned height,size_t pitch) {
    if(!data||!width||!height||width>Width||height>Height)
        throw std::runtime_error("Invalid or missing frame with frame skipping disabled");
    if(!directDisplay->frame(data,width,height,pitch,pixelFormat,nullptr,shared->frames.load()+1))
        throw std::runtime_error("Native frame queue stopped");
    shared->videoFrames.fetch_add(1);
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
    double sourceRate = 48000;
    MBResampler resampler;
    std::vector<int16_t> converted;
public:
    void start(double requestedRate) {
        sourceRate = requestedRate;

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
            !sw_params_set_start_threshold(pcm, software, period * 6) && !sw_params_set_avail_min(pcm, software, period) &&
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
        return frames;
    }
    ~Audio() { if (pcm && close) close(pcm); if (library) dlclose(library); }
};
std::unique_ptr<Audio> audio;
size_t samples(const int16_t *data, size_t frames) { return audio->samples(data, frames); }
void sample(int16_t left, int16_t right) { const int16_t pair[] = {left, right}; samples(pair, 1); }
struct Pad { int fd = -1; uint32_t buttons = 0; };
std::vector<Pad> pads;
unsigned inputMask[2]{};
int button(unsigned code) {
    switch (code) {
    case BTN_SOUTH: return RETRO_DEVICE_ID_JOYPAD_B;
    case BTN_EAST: return RETRO_DEVICE_ID_JOYPAD_A;
    case BTN_NORTH: return RETRO_DEVICE_ID_JOYPAD_X;
    case BTN_WEST: return RETRO_DEVICE_ID_JOYPAD_Y;
    case BTN_TL: return RETRO_DEVICE_ID_JOYPAD_L;
    case BTN_TR: return RETRO_DEVICE_ID_JOYPAD_R;
    case BTN_SELECT: return RETRO_DEVICE_ID_JOYPAD_SELECT;
    case BTN_START: return RETRO_DEVICE_ID_JOYPAD_START;
    case BTN_DPAD_UP: return RETRO_DEVICE_ID_JOYPAD_UP;
    case BTN_DPAD_DOWN: return RETRO_DEVICE_ID_JOYPAD_DOWN;
    case BTN_DPAD_LEFT: return RETRO_DEVICE_ID_JOYPAD_LEFT;
    case BTN_DPAD_RIGHT: return RETRO_DEVICE_ID_JOYPAD_RIGHT;
    default: return -1;
    }
}
void findPads() {
    for (const auto &entry : std::filesystem::directory_iterator("/dev/input")) {
        if (entry.path().filename().string().rfind("event", 0)) continue;
        const int fd = ::open(entry.path().c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long bits[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))]{};
        const auto test = [&](unsigned bit) { return bits[bit / (8 * sizeof(long))] & (1UL << (bit % (8 * sizeof(long)))); };
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits);
        if (!test(BTN_GAMEPAD) && !test(BTN_JOYSTICK)) { ::close(fd); continue; }
        pads.push_back({fd, 0}); if (pads.size() == 2) break;
    }
}
void poll() {
    for (unsigned player = 0; player < 2; ++player) {
        inputMask[player] = shared->input[player].load();
        if (player >= pads.size()) continue;
        auto &pad = pads[player]; input_event event{};
        while (::read(pad.fd, &event, sizeof(event)) == sizeof(event)) {
            if (event.type == EV_KEY) {
                const int index = button(event.code);
                if (index >= 0) { if (event.value) pad.buttons |= 1U << index; else pad.buttons &= ~(1U << index); }
            } else if (event.type == EV_ABS) {
                int negative = -1, positive = -1;
                if (event.code == ABS_HAT0X || event.code == ABS_X) { negative = RETRO_DEVICE_ID_JOYPAD_LEFT; positive = RETRO_DEVICE_ID_JOYPAD_RIGHT; }
                if (event.code == ABS_HAT0Y || event.code == ABS_Y) { negative = RETRO_DEVICE_ID_JOYPAD_UP; positive = RETRO_DEVICE_ID_JOYPAD_DOWN; }
                if (negative >= 0) {
                    int value = event.value;
                    if (event.code == ABS_X || event.code == ABS_Y) {
                        input_absinfo info{}; if (!ioctl(pad.fd, EVIOCGABS(event.code), &info)) {
                            int center = (info.minimum + info.maximum) / 2, dead = (info.maximum - info.minimum) / 4;
                            value = event.value < center - dead ? -1 : event.value > center + dead ? 1 : 0;
                        }
                    }
                    pad.buttons &= ~((1U << negative) | (1U << positive));
                    if (value) pad.buttons |= 1U << (value < 0 ? negative : positive);
                }
            }
        }
        inputMask[player] |= pad.buttons;
    }
}
int16_t input(unsigned player, unsigned device, unsigned, unsigned id) {
    return player < 2 && device == RETRO_DEVICE_JOYPAD && id < 16 && (inputMask[player] & (1U << id)) ? 1 : 0;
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
    if(arguments.count("--qwait")){
      const auto value=arguments.at("--qwait");if(value!="0"&&value!="1")return 2;
      MBZ80QWaitEnabled=value=="1";
    }
    int fd = -1; void *library = nullptr; int result = 1;
    try {
        signal(SIGINT, interruptedSignal); signal(SIGTERM, interruptedSignal);
        prctl(PR_SET_PDEATHSIG, SIGTERM);


        if(arguments.count("--scroll2"))MBScroll2CacheEnabled=std::stoi(arguments.at("--scroll2"))!=0;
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
        retro_system_av_info av{}; retro_get_system_av_info(&av);
        if (av.timing.fps < 1 || av.timing.fps > 120) throw std::runtime_error("Geçersiz oyun zamanlaması.");
        shared->fps1000.store(av.timing.fps * 1000);
        shared->aspect1000.store((av.geometry.aspect_ratio > 0 ? av.geometry.aspect_ratio : 4.0 / 3.0) * 1000);
        audio = std::make_unique<Audio>();
        audio->start(av.timing.sample_rate);
        if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı başlatılamadı.");
        mbSetPresentLease(std::stoi(arguments.at("--present-fd")),std::stoul(arguments.at("--lease-offset")),std::stoul(arguments.at("--lease-bytes")));
        directDisplay=std::make_unique<MBAsyncDisplay>();
        if (std::filesystem::is_directory("/dev/input")) findPads();
        shared->ready.store(1);

        auto start = Clock::now(), next = start;
        const auto period = std::chrono::nanoseconds(static_cast<long long>(1000000000.0 / av.timing.fps));
        while (!interrupted && !shared->stop.load()) {
            if (shared->paused.load()) { directDisplay->sync(); audio->pause(true); std::this_thread::sleep_for(std::chrono::milliseconds(10)); next = Clock::now(); continue; }
            audio->pause(false); audio->status();
            const auto beforeVideo=shared->videoFrames.load();
            retro_run();
            if(shared->audioError.load())throw std::runtime_error("Oyun ses aygıtı hata verdi.");
            if(shared->videoFrames.load()!=beforeVideo+1)throw std::runtime_error("Core frame was skipped or duplicated");
            shared->frames.fetch_add(1);
            shared->durationMs.store(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
            next += period;
            if (Clock::now() < next) std::this_thread::sleep_until(next);
            else if (Clock::now() - next > std::chrono::seconds(1)) next = Clock::now();
        }
        directDisplay->sync();
        fprintf(stderr,"GAME_FIFO_DRAINED frames=%u video=%u\n",shared->frames.load(),shared->videoFrames.load());
        retro_unload_game(); retro_deinit(); result = 0;
    } catch (const std::exception &error) {
        fprintf(stderr, "%s\n", error.what());
        if (shared) std::snprintf(shared->error, sizeof(shared->error), "%s", error.what());
    }
    for (const auto &pad : pads) ::close(pad.fd);
    directDisplay.reset();audio.reset(); if (library) dlclose(library);
    if (shared) { shared->exited.store(result + 1); munmap(shared, sizeof(Shared)); }
    if (fd >= 0) ::close(fd);
    return result;
}
