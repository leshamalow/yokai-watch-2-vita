// The DSP's mixing (runtime/src/audio/dsp_hle.cpp) against an earlier version of it, on random voices: the
// same samples and the same status, to the bit. The earlier one is compiled as namespace audio_old
#include "audio/dsp_hle.h"
#include "frontend/frontend.h"
#include "log.h"
#include "memory.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace audio_old {
void tick();
void reset();
}

static std::vector<uint8_t> ram[2] = {std::vector<uint8_t>(0x40000), std::vector<uint8_t>(0x40000)}; // each version's DSP memory
static std::vector<uint8_t> sound(0x40000);
static int now = 0;
static std::vector<int16_t> out[2];

namespace mem {
uint8_t *ptr(uint32_t a) { return &ram[now][a - 0x1FF50000]; }
}
namespace pica {
uint8_t *phys(uint32_t p, uint32_t size) { return p + size <= sound.size() ? &sound[p] : nullptr; }
}
namespace frontend {
void play_audio(const int16_t *s, int frames) { out[now].insert(out[now].end(), s, s + 2 * frames); }
}
namespace log_cfg {
bool svc, ipc, gpu, dsp, recent;
void remember(const char *, ...) {}
}

static uint32_t seed = 1;
static uint32_t random(uint32_t n) { return seed = seed * 1664525u + 1013904223u, (seed >> 8) % n; }
static void put16(uint32_t at, uint32_t v) { ram[0][at] = uint8_t(v), ram[0][at + 1] = uint8_t(v >> 8); }
static void put32(uint32_t at, uint32_t v) { put16(at, v), put16(at + 2, v >> 16); }
static void put32dsp(uint32_t at, uint32_t v) { put16(at, v >> 16), put16(at + 2, v); }
static void putf(uint32_t at, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4), put32(at, v);
}

int main() {
    for (auto &b : sound) b = uint8_t(random(256));
    int ticks = 0, id = 1;
    double took[2] = {};
    for (int run = 0; run < 60; run++) {
        now = 0, audio_old::reset(), now = 1, audio::reset();
        for (int t = 0; t < 200; t++, ticks++) {
            ram[0] = ram[1]; // both are the same here, or it has been said below
            uint32_t region = t & 1 ? 0x20000 : 0; // the game writes to each in turn
            for (uint32_t i = 0; i < 24; i++) {
                if (random(t ? 12 : 2)) continue;
                uint32_t c = region + 0x3D24 + 192 * i, dirty = 0;
                bool stream = random(3) == 0;
                uint32_t format = stream ? 1 : random(3), stereo = format == 2 ? 1 : 1 + random(2), length = 100 + random(4000);
                dirty |= 1u << 16, ram[0][c + 160] = 1;
                dirty |= 1u << 18, putf(c + 52, 0.25f + float(random(100)) / 40.0f);
                for (uint32_t m = 0; m < 3; m++)
                    if (random(2)) {
                        dirty |= 1u << (25 + m);
                        bool none = m && random(3);
                        for (uint32_t ch = 0; ch < 4; ch++) putf(c + 4 + 16 * m + 4 * ch, none ? 0.0f : float(random(1000)) / 900.0f - 0.1f);
                    }
                if (random(3) == 0) dirty |= 7u << 22, put16(c + 58, random(4)), put16(c + 60, 20000), put16(c + 62, 9000), put16(c + 64, random(4000)), put16(c + 66, random(4000)), put16(c + 72, 12000);
                dirty |= 1u << 2 | 1u << 30;
                for (uint32_t k = 0; k < 16; k++) put16(region + 0x4F24 + 32 * i + 2 * k, random(4000) - 2000);
                put32dsp(c + 172, random(0x20000) & ~3u), put32dsp(c + 176, length);
                put16(c + 180, stereo | format << 2), put16(c + 188, stream || random(4) == 0 ? 2 : 0), put16(c + 190, uint32_t(id++) & 0xFFFF);
                put32(c, dirty);
            }
            if (t < 2 || random(20) == 0) {
                putf(region + 0x2860 + 4, 0.7f), putf(region + 0x2860 + 8, random(2) ? 0.5f : 0.0f), putf(region + 0x2860 + 12, 0.0f);
                put16(region + 0x2860 + 22, random(2)), put16(region + 0x2860 + 40, random(2)), put16(region + 0x2860 + 42, 0);
                put32(region + 0x2860, 1u << 8 | 1u << 9 | 1u << 16 | 1u << 24 | 1u << 25 | 1u << 26);
            }
            put16(region + 0x7FFE, uint32_t(t + 1));
            for (int k = 0; k < 40; k++) sound[random(uint32_t(sound.size()))] = uint8_t(random(256)); // streams are refilled while they play
            ram[1] = ram[0];
            for (now = 0; now < 2; now++) {
                auto from = std::chrono::steady_clock::now();
                now ? audio::tick() : audio_old::tick();
                took[now] += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
            }
            if (ram[0] != ram[1] || out[0] != out[1]) return std::printf("dsp: different at run %d, frame %d\n", run, t), 1;
            out[0].clear(), out[1].clear();
        }
    }
    std::printf("dsp: %d frames the same; %.1f us each, from %.1f\n", ticks, took[1] / ticks, took[0] / ticks);
}
