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
    MENU,     // the Yo-kai Pad, the title and all others that hud.h can tell: both screens side by side
    BACKDROP, // one that it can't, with nothing to see above
    BATTLE,   // and whatever else has 3D above and something to touch below
    RESULT,   // what a battle brought
    QUESTION, // a window with answers to choose from, or a message: the game waits until it is closed
    DUAL,     // no 3D, something on both
    SCENES
};
enum Screen { TOP, BOTTOM };
extern const char *const SCENE_NAMES[SCENES], *const SCREEN_NAMES[2];

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool holds(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
struct View { // the one screen shown, where, and what goes over it; or a menu, which is made of both
    Screen screen = TOP;
    Rect place;
    hud::Overlay overlay = hud::NONE;
    float strength = 1; // of that, while it comes back
    hud::Player player = {};
};

Scene classify(const pica::SceneInfo &s);
View view_of(Screen screen);

// a finger on the console's screen, or none; in its pixels
struct Finger {
    bool down = false;
    float x = 0, y = 0;
};

// What moves the Yo-kai Lens over the top screen, and the sight in a battle. The game takes a fixed step a picture, all or nothing, from the stick, and a finger
// on the bottom screen, which isn't shown. Here both end up alike: the lens starts and stops softly, and never jumps
class LensHand {
public:
    void stick(frontend::Input *in, double now);
    void finger(frontend::Input *in, Finger f, double now); // anywhere: the lens goes as far as the finger does
    void lift() { down_ = false; }

private:
    float x_ = 0, y_ = 0;           // the speed the lens has now, in the top screen's pixels a picture
    double stick_at_ = 0, finger_at_ = 0;
    bool down_ = false;
    Finger from_;                   // where the finger came down
    float pen_x_ = 0, pen_y_ = 0;   // where the game's is, and what it was told
    int told_x_ = 0, told_y_ = 0;
};

// Follows the game and the player. One thread at a time
// What isn't shown yet: a menu before all its parts are there, or a screen drawn as signs without what is behind them, for one more
// picture. Out of one, it stays until there is something else to see. All of that takes a moment, after which anything is better than waiting
struct Waiting {
    double since = 0;
    bool menu = false; // that is what is on the screen
    hud::Overlay before = hud::NONE;
    const void *old = nullptr, *gone = nullptr;
    // `layer`: whether each screen's latest picture is of signs alone; `left`: the latest one of the top screen's for a menu; `top`: for anything else.
    // What is seen of a picture is known a moment before it is there to be shown
    bool wait(const View &view, const hud::Sight &sight, const bool (&layer)[2], const void *left, const void *top, double now) {
        if (view.overlay != before) before = view.overlay, old = left; // that is from another menu, or from what a battle brought
        const bool early = hud::is_menu(view.overlay) ? !sight.composed || !layer[1] || left == old : (view.screen == BOTTOM && sight.layer) || layer[view.screen];
        // the player may also want one of its screens whole, with SELECT: that one is on its way
        const bool here = hud::is_menu(sight.menu), nothing = !here && (sight.nothing || (sight.leads && !sight.scenery));
        const bool out = menu && !hud::is_menu(view.overlay) && (nothing || (view.screen == TOP ? top == gone : !here /* from one page to the next */));
        if (nothing) gone = top;
        if (early || out) {
            if (since == 0) since = now;
            if (now - since < (out && !here ? 1.5 : 0.4)) return true;
        } else since = 0;
        gone = top, old = nullptr; // from here on they are its own, though they take turns in the same memory
        return menu = view.overlay == hud::SHEET, false; // the title has a long way to go: it fades as the game has it
    }
};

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
    // `now`: for the lens
    bool act(frontend::Input *in, Finger finger, double now = 0);

    // whether that opens a menu from the street, soon: Yo-kai Watch 2 has the Yo-kai Pad on X, and more of them on the icons
    bool opens(const frontend::Input &game) const;

    Scene scene() const { return scene_; }
    Screen shown() const { return chosen_[scene_] ? Screen(chosen_[scene_] - 1) : home(); }
    hud::Overlay overlay() const;
    View view() const;
    double waited() const { return waited_; } // how long what a battle has below had been there before it was shown, the last time: for the log
    // one line for each scene to start on another screen, "battle=bottom", or "hud=off", or "orders=right"; unknown ones are ignored
    void choose(const std::string &lines);

private:
    bool asked() const;
    Screen home() const;
    bool all_act() const; // whether every button does something on what is shown
    void flip();
    Screen home_[SCENES]; // what each scene starts with
    uint8_t chosen_[SCENES] = {}; // by the player: a screen and 1, or 0
    bool hud_ = true, seen_once_ = false;
    hud::Sight sight_;
    enum { TASK, ORDERS, AIMING, TOUCHING } battle_ = TASK, battle_next_ = TASK; // what a battle's bottom screen has, for long enough: something else
    bool results_ = false; // than its orders or an aim takes it whole. What it brought
    bool wheeled_ = false; // it has had its orders: a battle's are there before it is known for one. Else it is something else with 3D above
    bool whole_ = false;   // such a thing, as what a mission brought, has more below than its window: all of that screen is for the player, until the end
    double orders_since_ = 0, results_since_ = 0, talked_ = -1; // when there was a box of text last
    bool talking_ = false;
    double without_ = -1; // when there was nothing over the picture last
    float strength_ = 1;
    hud::Arrangement places_;
    hud::Spot spot_; // what the finger is on
    Scene scene_ = OTHER, candidate_ = OTHER;
    int seen_ = 0; // how often the candidate was
    int below_ = 0; // draws of the bottom screen
    double since_ = 0;
    uint64_t serial_ = 0;
    uint32_t held_ = 0, stale_ = 0; // stale: held since before the game could have them
    enum { FREE, GAME, LENS_FINGER, IGNORED } finger_ = FREE; // whom the finger that is down belongs to
    LensHand hand_;
    void pick(int by); // another of the orders at the side
    void give(int order, double now);
    double given_ = -1;  // when an order was, that something comes of: until the orders are there again
    double waited_ = 0;
    hud::Player player_;
    enum { AUTO, LEFT, RIGHT } side_ = AUTO; // where a battle's orders are: as the player wishes, or away from a large one's gauge
    double upright_ = -1;   // since when that has been there
    double life_ = -10;     // when the player's own gauge was there last, as all along in Blasters
    int zoom_ = 1;          // which of the map's sizes
    double eased_ = 0;      // when the two above were moved on last
    double tapped_ = -1;    // when an order was given by a button, which the game has as a place to touch
    int tapped_order_ = 0;
    bool tilted_ = false;   // the stick has picked one already

public:
    Director();
};

} // namespace layout
