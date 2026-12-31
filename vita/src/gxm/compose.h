#pragma once
// The console's picture: one of the game's screens under pieces of either, each with its own place, shape and
// strength. All pieces in a row that come from the same picture are one draw. Works on any backend.h.
#include "backend.h"

#include <cstdint>

namespace compose {

constexpr int WIDTH = 960, HEIGHT = 544;
// the game's screens; marks.h; parts of the top screen, without what is behind. Then what is kept of a menu (observer.h's kept(), in this
// order): what is behind on both screens, the pattern over that, and the bottom screen's bars. Then a picture of the port's own (canvas.h)
enum Source : uint8_t { TOP, BOTTOM, MARKS, CARDS, UNDER_TOP, UNDER_BOTTOM, STARS, BARS, OWN, SOURCES };

struct Box { // x to the right, y down
    float x = 0, y = 0, w = 0, h = 0;
};
struct Piece {
    Source source = TOP;
    Box from;          // in the picture's own pixels; past an edge its last ones are repeated
    Box to;            // in the console's
    float radius = 0;  // of its corners: half its width for a disc
    float alpha = 1;
    float ring = 0;    // this wide a line along its edge
    float light = 1;   // the line's color, from black to white
    float rim = 0;     // this wide a dark line outside of that one
    float tint[3] = {1, 1, 1};
    float turn = 0;    // `from` is turned clockwise by this around its middle: what is drawn at an angle there comes out upright
};
constexpr int PIECES = 72; // at most, in one picture

struct Batch {
    Source source;
    uint32_t first, count; // vertices
    bool whole = false;    // one picture all over the console's screen, for plain_program()
    bool flat = true;      // only rectangles as they are, for flat_program()
    bool fine = false;     // drawn at about the console's own size: no need to keep its pixels square
};
constexpr int VERTICES = 6 * PIECES;
// writes the vertices; how many draws they make
int build(const Piece *pieces, int count, const backend::Image *const pictures[SOURCES], backend::Vertex *to, Batch batches[PIECES]);
// the program for them; what it blends with is what is there already
backend::Program *program();
backend::Program *plain_program(); // the same without shapes nor blending, for half a million pixels each time; or null
backend::Program *fine_program();  // the plain one for those that are fine; or null
backend::Program *flat_program();  // over what is there, without shapes: large pieces of a menu; or null
backend::Program *simple_program(); // a whole screen and nothing else, should the compiler not like that one
void uniforms(const backend::Image *picture, backend::Uniforms *u);

} // namespace compose
