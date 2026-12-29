#pragma once
// Pictures on the console's screen, scaled by the GPU.
#include "compose.h"

namespace screen {
// one picture of the console's screen, black where nothing goes; one thread only
void show(const compose::Piece *pieces, int count, backend::Image *const pictures[compose::SOURCES]);
} // namespace screen
