#pragma once
// Two screens on one: only one of them is ever shown, as large as the console's screen allows, and the player's
// buttons, stick and finger only do what can be seen there. Which one follows from what the game is showing;
// SELECT, which these games don't use, shows the other at once. Nothing here is the Vita's own, so that
// vita/tests can try it on a PC with the real game.
#include "video/pica.h"

#include <string>

namespace layout {

constexpr int WIDTH = 960, HEIGHT = 544;

enum Scene {
    OTHER,
    FIELD,    // exploring: the map is below
    CUTSCENE, // little or nothing below
    LENS,     // the Yo-kai Lens, moved about above
    MENU,     // the Yo-kai Pad
    BACKDROP, // another menu, with nothing to see above
    BATTLE,   // and whatever else has 3D above and something to touch below
    RESULT,   // what a battle brought
    QUESTION, // a window with answers to choose from, or a message: the game waits until it is closed
    DUAL,     // no 3D, something on both: the title's menus
    SCENES
};
enum Screen { TOP, BOTTOM };
extern const char *const SCENE_NAMES[SCENES], *const SCREEN_NAMES[2];

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool holds(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
struct View { // the one screen shown, and where
    Screen screen = TOP;
    Rect place;
};

Scene classify(const pica::SceneInfo &s);
View view_of(Screen screen);

// a finger on the console's screen, or none; in its pixels
struct Finger {
    bool down = false;
    float x = 0, y = 0;
};
struct Touch { // the bottom screen's, as the game gets it: 320 by 240
    bool down = false;
    int x = 0, y = 0;
};

// Follows the game and the player. One thread at a time
class Director {
public:
    // what the game has drawn, at `now` seconds: to be called often. True: another kind of scene
    bool follow(const pica::SceneInfo &scene, double now);
    // Of the buttons the player holds (frontend::Button), those the game gets. SELECT shows the other screen and
    // is never the game's. Where the buttons would act on the screen that isn't shown, the game gets none, and
    // one held down since then only counts once it is pressed again
    uint32_t buttons(uint32_t held);
    bool stick() const; // whether the game gets the stick too
    // The bottom screen's touches, while it is shown and for as long as the finger stays down
    Touch touch(Finger finger);

    Scene scene() const { return scene_; }
    Screen shown() const { return flipped_[scene_] ? Screen(!home_[scene_]) : home_[scene_]; }
    View view() const { return view_of(shown()); }
    // one line for each scene to start on another screen, "battle=top"; unknown ones are ignored
    void choose(const std::string &lines);

private:
    uint32_t allowed() const;
    Screen home_[SCENES]; // what each scene starts with
    bool flipped_[SCENES] = {};
    Scene scene_ = OTHER, candidate_ = OTHER;
    int seen_ = 0; // how often the candidate was
    double since_ = 0;
    uint64_t serial_ = 0;
    uint32_t held_ = 0, stale_ = 0; // stale: held since before the game could have them
    enum { FREE, GAME, IGNORED } finger_ = FREE; // whom the finger that is down belongs to

public:
    Director();
};

} // namespace layout
