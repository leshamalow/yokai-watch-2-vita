#pragma once
// Two screens on one: the top screen fills it, the bottom one goes where it is useful for what the game
// is showing. Nothing here is the Vita's own, so that vita/tests can try it on a PC with the real game.
//
// The scenes, how they are told apart and most of the arrangements are those of Clockwork's one-screen
// mode (runtime/src/frontend/sdl.cpp), at sizes a finger and a 5-inch screen can do with.
#include "video/pica.h"

#include <string>

namespace layout {

constexpr int WIDTH = 960, HEIGHT = 544;

enum Scene {
    OTHER,
    FIELD,
    CUTSCENE, // nothing below
    MENU,     // the Yo-kai Pad: something to see on both
    BACKDROP, // another menu, with nothing to see above
    BATTLE,
    DUAL,
    SCENES
};
enum Kind {
    INSET,    // the bottom screen in the lower right corner
    TOP_ONLY, // not there
    MAP,      // small, in the upper right corner
    CONTROLS, // larger, in the lower right corner, for the fingers
    LARGE,    // as large as it gets, over the top screen
    SIDE,     // both whole, side by side, and as wide as each other
    CLASSIC,  // the same, the top one twice as wide
    KINDS
};
extern const char *const SCENE_NAMES[SCENES], *const KIND_NAMES[KINDS];

struct Rect {
    float x = 0, y = 0, w = 0, h = 0; // w == 0: not shown
    bool holds(float px, float py) const { return w > 0 && px >= x && px < x + w && py >= y && py < y + h; }
};
struct View {
    Rect screen[2];         // top, bottom; the bottom one is drawn over the top one
    float alpha = 1;        // of the bottom screen
    float light = 1;        // of the top screen: less behind a menu
    bool operator==(const View &o) const;
};

Scene classify(const pica::SceneInfo &s);
View view_of(Kind kind);

// a finger on the screen, or none; in the screen's pixels
struct Finger {
    bool down = false;
    float x = 0, y = 0;
};
struct Touch { // the bottom screen's, as the game gets it: 320 by 240
    bool down = false;
    int x = 0, y = 0;
};
enum class Flick { None, Up, Down, Left, Right }; // of the right stick

// Follows the game and the player. Any thread
class Director {
public:
    // what the game has drawn, at `now` seconds: to be called often. True: the arrangement has changed
    bool follow(const pica::SceneInfo &scene, double now);
    // the picture at `now`: on its way from one arrangement to the next for a moment
    View view(double now);
    // A small bottom screen is no place for a finger: touching it makes it large, and touching beside it
    // makes it small again. A large one passes the touch on, for as long as the finger stays down
    Touch touch(Finger finger, double now);
    // Down: the bottom screen large, or back. Up: away, or back. Left and right: the next arrangement for
    // this kind of scene, kept until it is changed again. True: that one was
    bool flick(Flick flick, double now);

    Scene scene() const { return scene_; }
    Kind kind() const;              // as shown now
    Kind chosen(Scene scene) const { return kinds_[scene]; }
    // one line for each scene, "field=map"; unknown ones are ignored
    std::string choices() const;
    void choose(const std::string &lines);

private:
    void go(double now);
    Kind kinds_[SCENES] = {INSET, MAP, TOP_ONLY, SIDE, LARGE, CONTROLS, SIDE};
    Scene scene_ = OTHER, candidate_ = OTHER;
    int seen_ = 0; // how often the candidate was
    double since_ = 0;
    uint64_t serial_ = 0;
    bool large_ = false, away_ = false;
    View target_ = view_of(INSET), from_ = target_, to_ = target_; // to_: the same, but for fading away
    double started_ = -1;
    enum { FREE, GAME, IGNORED } finger_ = FREE; // whom the finger that is down belongs to
};

} // namespace layout
