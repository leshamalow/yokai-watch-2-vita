#pragma once
#include "gxm/renderer.h"

#include <cstdint>

namespace frontend_vita {
// display buffers, input, and the audio and display threads
void init();
// L held at the start, or "gpu=off" in settings.ini: the software renderer. "gpu=verify": both, compared
// (very slow)
pica::gpu::Mode gpu_mode();
// fills the screen with one colour (0xAABBGGRR) and draws `count` bars, green or red
void status_screen(uint32_t background, const bool *ok, int count);
// waits for a button press
void wait_button();
} // namespace frontend_vita
