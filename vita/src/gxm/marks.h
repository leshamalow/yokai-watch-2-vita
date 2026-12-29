#pragma once
// Small signs for the console's buttons, drawn by strokes once, at the start: 32 by 32 each, in one picture.
#include "compose.h"

namespace marks {
enum Mark { PLAIN, TRIANGLE, CIRCLE, CROSS, SQUARE, PAD_UP, PAD_DOWN, PAD_LEFT, KEY_L, KEY_R, FAST, PAUSE, ZOOM, KEY_SELECT, KEY_START, KEY_OK, COUNT };
backend::Image *picture(); // null: no memory
compose::Box at(Mark mark); // where in it. PLAIN: white, to be tinted
constexpr compose::Box nothing() { return {33.5f, 0.5f, 0.01f, 0.01f}; } // for a frame alone: the corner of a round sign's cell
inline float width(Mark m) { return m >= KEY_SELECT ? 2.0f : 1.0f; } // for a height of 1
} // namespace marks
