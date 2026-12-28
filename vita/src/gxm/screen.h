#pragma once
// Pictures on the console's screen, scaled by the GPU.
#include "backend.h"

namespace screen {
struct Picture {
    backend::Image *image; // a target, upright
    float x, y, width, height;
    float alpha = 1, light = 1;
    bool framed = false; // with a thin dark edge
};
void show(const Picture *pictures, int count); // up to two, on black, one over the other; one thread only
} // namespace screen
