#pragma once
#include "gxm/renderer.h"
#include "home.h"
#include "languages.h"

#include <cstdint>

namespace frontend_vita {
// display buffers, input, and the audio and display threads
void init();
// L held at the start, or "gpu=off" in config.txt: the software renderer. "gpu=verify": both, compared
// (very slow)
pica::gpu::Mode gpu_mode();
// R held at the start, or "gpu_thread=off" in config.txt: the game waits while its drawings are put together,
// where another thread would do it (CLOCKWORK_GPU_ASIDE in gsp.cpp)
bool draws_aside();
// fills the screen with one colour (0xAABBGGRR) and draws `count` bars, green or red
void status_screen(uint32_t background, const bool *ok, int count);
// which languages the player's copy has: before the game asks for its own
void languages_are(languages::Set there);
// what is missing of the player's files, and where it goes; what has stopped the game
void missing_screen(const home::Files &files);
void stopped_screen(const char *why);
// waits for a button press
void wait_button();
} // namespace frontend_vita
