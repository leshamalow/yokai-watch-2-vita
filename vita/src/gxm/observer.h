#pragma once
// Lets others know what the game's flat pictures are made of while they are drawn, and change a little how:
// hud.cpp moves the game's own signs about on one screen. The renderer knows nothing of the game itself.
#include "backend.h"

#include <cstdint>

namespace pica::gpu {

struct Flat { // a draw without depth or light
    int screen;        // 0: the top one, 1: the bottom one
    uint32_t texture;  // both halves of its signature (pica::SceneInfo) in one
    uint32_t vertices;
    float x0, y0, x1, y1; // the box around it, in the screen's own pixels, from its upper left corner
    float turn = 0;       // how far it is turned, clockwise, in radians
};
struct Plan {
    bool skip = false;
    bool layer = false;     // onto nothing: how far each pixel covers what is under it is kept
    float dx = 0, dy = 0;   // moved by so many of the screen's pixels
    float high = 1, foot = 0; // and before that made so many times as high, the line `foot` staying where it is
    bool clear = false;     // then `area` (x0, y0, x1, y1) becomes nothing
    float area[4] = {};
};
class Observer { // called by the thread that draws
public:
    virtual ~Observer() = default;
    virtual bool wants(int screen) = 0; // asked before each draw: whether to be told of it
    virtual bool wants_texture(int screen, uint32_t vertices) = 0; // and which texture it has: that takes a moment
    virtual bool wants_deep(int) { return false; } // of those too that are only drawn where nothing nearer is
    virtual bool wants_draw(int screen, uint32_t vertices) = 0; // large ones are hardly worth the time it takes to measure them
    virtual Plan draw(const Flat &flat) = 0;
    virtual bool done(int screen) = 0;  // its picture is complete. True: it is to be shown as a layer
};
extern Observer *observer;
bool is_layer(const backend::Image *picture); // of a screen, as given to show_picture (renderer.h)

} // namespace pica::gpu
