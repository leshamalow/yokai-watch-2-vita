#pragma once
// Pictures on the console's screen, scaled by the GPU.
#include "backend.h"

namespace screen {
struct Picture {
    backend::Image *image; // a target, upright
    int x, y, width, height;
};
void show(const Picture *pictures, int count); // up to two, on black; one thread only
} // namespace screen
