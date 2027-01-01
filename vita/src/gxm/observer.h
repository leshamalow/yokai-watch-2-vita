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
    uint32_t look = 0;    // changes with which parts of the texture it shows, and where; if asked for
    bool fog = false;     // drawn in fog: a part of the 3D scene, or the game has left it on in a menu, where it does nothing
};
struct Plan {
    bool skip = false;
    bool solid = false;     // over all that is there, whatever it lets through
    bool layer = false;     // onto nothing: how far each pixel covers what is under it is kept
    float dx = 0, dy = 0;   // moved by so many of the screen's pixels
    float high = 1, foot = 0; // and before that made so many times as high, the line `foot` staying where it is
    bool clear = false;     // then `area` (x0, y0, x1, y1) becomes nothing
    bool first = false;     // rather before that
    float area[4] = {};
    backend::Image *sign = nullptr; // then a part of this goes over it, and under all that comes after: a picture of the port's own, its colors multiplied by how far they cover
    float sign_from[4] = {}, sign_to[4] = {}; // x0, y0, x1, y1: in that one's pixels, and the screen's
    float sign_light = 1;
};
constexpr int KEPT = 4;
struct Picture { // what one is that has just been completed
    bool layer = false; // onto nothing, to go over something
    int kept = -1;      // set apart instead of shown, under this number: see kept()
    bool coarse = false; // and nothing on it needs more than the game's own size
    bool hold = false;   // not to be shown at all: the one before it stays
};
class Observer { // called by the thread that draws
public:
    virtual ~Observer() = default;
    virtual bool wants(int screen) = 0; // asked before each draw: whether to be told of it
    virtual bool wants_texture(int screen, uint32_t vertices) = 0; // and which texture it has: that takes a moment
    virtual bool wants_deep(int) { return false; } // of those too that are only drawn where nothing nearer is
    virtual bool wants_draw(int screen, uint32_t vertices, bool fog) = 0; // large ones are hardly worth the time it takes to measure them
    virtual bool wants_look(int) { return false; }
    virtual bool takes_apart(int) { return false; } // this picture is a menu's, drawn in parts: only then untold() is asked, and fog after 3D told of
    virtual Plan draw(const Flat &flat) = 0;
    virtual Plan untold(int) { return {}; } // for the others: skip and layer alone count
    virtual void deep(int) {}               // the first draw with depth in this picture: it has 3D
    virtual Picture done(int screen) = 0;   // its picture is complete
};
extern Observer *observer;
bool is_layer(const backend::Image *picture); // of a screen, as given to show_picture (renderer.h)
backend::Image *kept(int number); // the latest one, which stays as it is until the one after the next; or null

} // namespace pica::gpu
