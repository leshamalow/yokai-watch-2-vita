#pragma once
#include "gxm/renderer.h"

#include <cstdint>

namespace frontend_vita {
// display buffers, input, and the audio and display threads
void init();
// L held at the start, or "gpu=off" in settings.ini: the software renderer. "gpu=verify": both, compared
// (very slow)
pica::gpu::Mode gpu_mode();
// R held at the start, or "gpu_thread=off" in settings.ini: the game waits while its drawings are put together,
// where another thread would do it (CLOCKWORK_GPU_ASIDE in gsp.cpp)
bool draws_aside();
// fills the screen with one colour (0xAABBGGRR) and draws `count` bars, green or red
void status_screen(uint32_t background, const bool *ok, int count);
// waits for a button press
void wait_button();
} // namespace frontend_vita
