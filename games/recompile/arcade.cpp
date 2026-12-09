/* SPDX-License-Identifier: GPL-3.0-only */
#include "romset.h"
#include "libretro.h"
#include "machine/machine.h"
#include "runtime/game.h"
#include "runtime/native.h"
#include "runtime/native_z80.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace cps2recomp {
Game &TheGame() {
    static Game game;
    return game;
}
}

namespace {
using namespace cps2recomp;
constexpr unsigned Width = Video::kWidth;
constexpr unsigned Height = Video::kHeight;
constexpr std::pair<unsigned, Button> Buttons[] = {
    {RETRO_DEVICE_ID_JOYPAD_UP, kUp}, {RETRO_DEVICE_ID_JOYPAD_DOWN, kDown},
    {RETRO_DEVICE_ID_JOYPAD_LEFT, kLeft}, {RETRO_DEVICE_ID_JOYPAD_RIGHT, kRight},
    {RETRO_DEVICE_ID_JOYPAD_SELECT, kCoin}, {RETRO_DEVICE_ID_JOYPAD_START, kStart},
    {RETRO_DEVICE_ID_JOYPAD_Y, kPunch1}, {RETRO_DEVICE_ID_JOYPAD_B, kPunch2},
#ifndef MAGICBOX_GIGAWING
    {RETRO_DEVICE_ID_JOYPAD_X, kPunch3}, {RETRO_DEVICE_ID_JOYPAD_A, kKick1},
    {RETRO_DEVICE_ID_JOYPAD_L, kKick2}, {RETRO_DEVICE_ID_JOYPAD_R, kKick3},
#endif
};

RomSet roms;
std::unique_ptr<Machine> machine;
std::array<uint32_t, Width * Height> pixels;
retro_environment_t environment;
retro_video_refresh_t video;
retro_audio_sample_batch_t audio;
retro_input_poll_t poll;
retro_input_state_t input;

void report() {
    std::fprintf(stderr, "RECOMPILE id=%s frames=%llu m68k_fallback=%llu z80_fallback=%llu sound_driver=%d\n",
                 GAME_ID, static_cast<unsigned long long>(machine->frame),
                 static_cast<unsigned long long>(machine->cpu.interpreted),
                 static_cast<unsigned long long>(machine->soundCpu.interpreted),
                 machine->soundSide == Machine::SoundSide::Driver);
}
}

void retro_set_environment(retro_environment_t cb) { environment = cb; }
void retro_set_video_refresh(retro_video_refresh_t cb) { video = cb; }
void retro_set_audio_sample(retro_audio_sample_t) {}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll = cb; }
void retro_set_input_state(retro_input_state_t cb) { input = cb; }
void retro_init() {}
void retro_deinit() {}

bool retro_load_game(const retro_game_info *info) {
    if (!info || !info->path || !HasNativeCode() || !HasZ80Code()) return false;
    std::string error;
    if (!LoadRomSet(info->path, MagicBoxRecompile::romList(), roms, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    auto format = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) return false;
    machine = std::make_unique<Machine>(roms);
    machine->cpuMode = M68K::Mode::Native;
    machine->soundMode = Z80::Mode::Native;
    if (machine->soundDriver) machine->soundSide = Machine::SoundSide::Driver;
    machine->Reset();
    return true;
}

void retro_get_system_av_info(retro_system_av_info *info) {
    *info = {{Width, Height, Width, Height, 4.0f / 3.0f},
             {Machine::kFramesPerSecond, QSound::kSampleRate}};
}

void retro_run() {
    poll();
    for (unsigned player = 0; player < 2; ++player) {
        uint16_t mask = 0;
        for (const auto &[id, button] : Buttons)
            if (input(player, RETRO_DEVICE_JOYPAD, 0, id)) mask |= button;
        machine->players[player] = mask;
    }
    machine->RunFrame();
    const auto *picture = machine->Picture();
    std::transform(picture, picture + pixels.size(), pixels.begin(),
                   [](uint32_t pixel) { return __builtin_bswap32(pixel) >> 8; });
    audio(machine->audio.data(), machine->audio.size() / 2);
    machine->audio.clear();
    video(pixels.data(), Width, Height, Width * sizeof(uint32_t));
    if (machine->frame % 600 == 0) report();
}

void retro_unload_game() {
    report();
    machine.reset();
    roms = {};
}
