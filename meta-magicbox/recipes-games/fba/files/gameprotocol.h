/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_GAME_PROTOCOL_H
#define MAGICBOX_GAME_PROTOCOL_H
#include <atomic>
#include <cstdint>

namespace MagicBoxGame {
constexpr uint32_t Magic = 0x4d424731, Version = 5;
constexpr unsigned Width = 512, Height = 512, Buffers = 3;
constexpr uint32_t Argb32 = 0, Indexed8 = 1;
struct Frame {
    std::atomic<uint32_t> state{0}; // free, writing, ready, reading
    uint32_t width = 0, height = 0, sequence = 0;
    uint32_t pixels[Width * Height]{};
    uint32_t format = Argb32, colors = 0;
    uint32_t palette[256]{}; // opaque ARGB; Indexed8 bytes use the pixel storage
};
struct Shared {
    uint32_t magic = Magic, version = Version;
    std::atomic<uint32_t> stop{0}, paused{0}, input[2]{}, frames{0};
    std::atomic<uint32_t> latest{0}, ready{0}, exited{0}, rotation{0};
    std::atomic<uint32_t> audioFrames{0}, pcmFrames{0}, audioError{0};
    std::atomic<uint32_t> fps1000{0}, aspect1000{1333}, durationMs{0};
    char error[256]{};
    Frame frame[Buffers];
    std::atomic<uint32_t> videoFrames{0}, audioPeak{0};
    std::atomic<uint32_t> audioUnderruns{0}, pcmState{0}, queuedAudioFrames{0};
    std::atomic<uint32_t> padCount{0}, padInput[2]{}, padEvents{0}, padConnects{0};
};
static_assert(std::atomic<uint32_t>::is_always_lock_free,
              "Shared game controls require lock-free 32-bit atomics");
}
#endif
