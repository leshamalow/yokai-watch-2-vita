#pragma once
// Two screens on one: the top one fills the console's, with what is useful of the bottom one around its edges
// (hud.h), or the bottom one is shown whole, where it is what the player needs. Buttons, stick and finger only do
// what can be seen. Which it is follows from what the game is showing; SELECT, which these games don't use, shows
// the other at once. Nothing here is the Vita's own, so that vita/tests can try it on a PC with the real game.
#include "frontend/frontend.h"
#include "hud.h"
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
struct View { // the one screen shown, where, and what goes over it
    Screen screen = TOP;
    Rect place;
    hud::Overlay overlay = hud::NONE;
    float strength = 1; // of that, while it comes back
};

Scene classify(const pica::SceneInfo &s);
View view_of(Screen screen);

// a finger on the console's screen, or none; in its pixels
struct Finger {
    bool down = false;
    float x = 0, y = 0;
};

// Follows the game and the player. One thread at a time
class Director {
public:
    // what the game has drawn, at `now` seconds: to be called often. True: another kind of scene
    bool follow(const pica::SceneInfo &scene, double now);
    // and what of its two screens can go into one: often. Without it, whole screens only
    void see(const hud::Sight &sight, double now);
    // From what the player does to what the game gets: `in` holds the console's buttons and stick, and comes back with those of
    // them that act on what is shown, and with the bottom screen's touches. SELECT shows the other screen and is never the game's.
    // A button held down since before its screen was shown only counts once it is pressed again; a finger stays with what it was
    // put on until it is lifted. True: another screen
    bool act(frontend::Input *in, Finger finger);

    Scene scene() const { return scene_; }
    Screen shown() const { return chosen_[scene_] ? Screen(chosen_[scene_] - 1) : home(); }
    hud::Overlay overlay() const;
    View view() const;
    // one line for each scene to start on another screen, "battle=bottom", or "hud=off"; unknown ones are ignored
    void choose(const std::string &lines);

private:
    Screen home() const;
    bool all_act() const; // whether every button does something on what is shown
    void flip();
    Screen home_[SCENES]; // what each scene starts with
    uint8_t chosen_[SCENES] = {}; // by the player: a screen and 1, or 0
    bool hud_ = true, seen_once_ = false;
    hud::Sight sight_;
    enum { TASK, ORDERS, AIMING } battle_ = TASK, battle_next_ = TASK; // what a battle's bottom screen has, for long enough: something else
    bool results_ = false; // than its orders or an aim takes it whole. What it brought
    double orders_since_ = 0, results_since_ = 0, talked_ = -1; // when there was a box of text last
    bool talking_ = false;
    double without_ = -1; // when there was nothing over the picture last
    float strength_ = 1;
    hud::Arrangement places_;
    hud::Spot spot_; // what the finger is on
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
