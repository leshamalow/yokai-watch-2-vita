#pragma once
// Yo-kai Watch 2's own signs, from both screens, around one picture. The game goes on drawing them all where it always has; this
// tells which draw is which (Tracker), and where each shows on the console and what a finger does there (arrange). Nothing here is
// the Vita's own, so that vita/tests can try it on a PC with the real game.
#include "gxm/compose.h"
#include "gxm/observer.h"

#include <atomic>
#include <cstdint>
#include <mutex>

namespace hud {

// The last two are menus: both screens side by side, taken apart and put together again on one ground
enum Overlay { NONE, EXPLORING, FIGHTING, AIMING, TOUCHING, PANEL, RESULTS, LENS_OPEN, ASKING, TITLE, SHEET, OVERLAYS };
constexpr bool is_menu(Overlay o) { return o >= TITLE && o <= SHEET; }
extern const char *const OVERLAY_NAMES[OVERLAYS];

enum Icon { PAD, LENS, RADAR, BIKE, ICONS };

// The battle's orders, from top to bottom at the side: the four in the corners of the bottom screen and the button in its middle
enum Order { SOULTIMATE, TARGET, PURIFY, ITEM, ZERO, ORDERS };

struct Above { // what the latest picture of the top screen has shown
    bool talking = false; // a box of text along the lower edge, where the signs would be
    bool message = false; // the same in a battle, on a band from side to side
    bool banner = false;  // a line of text along the upper edge
    bool fast = false;    // the game's sign that the battle goes faster
    bool results = false; // of a battle: six friends around a sign
    uint32_t bars = 0;    // the names and gauges of those in front, one bit each
    bool boss = false;    // the gauge of a large one, upright along the left edge
    compose::Box edge;    // the highest thing there is there, for the log
    bool gauge = false;   // around the lens: how far something hidden has been found
    compose::Box gauge_box;
    int leads = 0;        // how many draws all over the screen come first, up to two: a ground and a pattern on it
    bool book = false;    // or the page of a book
    bool logo = false;    // the game's name, as on its title
    bool scenery = false; // there is 3D
    bool nothing = false; // but for the black between two scenes
    bool life = false;    // Blasters: the player's own gauge, in the lower corner on the left, where the map would be
};
// A window over the bottom screen, whatever is under it: something to answer or to read. It is all that is shown of that screen then
struct Ask {
    static constexpr int MOST = 6;
    bool there = false;
    compose::Box window;        // from side to side, the game's own
    compose::Box content;       // what is written on it, with its buttons
    compose::Box answers[MOST]; // these, from the top down
    int count = 0;
    compose::Box beside;        // as large as an answer and more, but not on it: there is more to see there than what is asked
    bool loose = false;         // there is no band, only things over the shade: a window of another kind
    bool stopped = false;       // START: nobody says anything below
    bool dialog = false;        // it has two buttons of its own, side by side, "no" lit first: a finger has to be on one of them
};
struct Sight : Above { // and that of the bottom one
    Ask ask;
    bool layer = false;      // it was drawn as signs without their background
    bool map = false;        // exploring: the map's frame
    bool shaded = false;     // and a shade over all of it: the game is on its way to something else, or back
    float arrow[2] = {160, 120}; // where the player is on it
    float title[2] = {60, 260};  // the place's name, from left to right
    uint32_t icons = 0;      // one bit each
    bool names = false, area = false; // its switches: names of places, and the whole area's map on the top screen
    bool area_open = false;           // which is there
    // a battle. The wheel's places: the three in front from left to right, then those behind them, below
    bool orders = false;     // the wheel and the four orders around it, with nothing over them
    bool task = false;       // something else that is known to need the bottom screen whole
    bool begun = false;      // that is, a way back is there but nothing else yet: it may turn out to be the next
    bool bare = false;       // and the four orders are gone, as when aiming
    bool aiming = false;     // at an enemy, on the top screen, with two buttons below and no wheel
    bool choosing = false;   // whom an order is for, on the wheel, with a way back
    bool charging = false;   // a game for the finger, in the round of the watch: the Soultimate's, or to purify. Also while it comes over the wheel and leaves
    uint32_t cover = 0;      // how many vertices what comes over the wheel has, where it isn't known: for the log
    bool busy = false;       // there is something else to see or to touch, whatever it is
    bool told = false;       // and what to do in it, in its corner
    bool lens_back = false;  // the way back from the lens
    bool poking = false;     // the same with Model Zero: a frame and the way back, nothing else but the watch's dial
    bool ready = false;      // before it starts: FIGHT! in the place of the first
    bool zero = false;       // the Zero Button in the middle of the wheel, which turns the watch into Model Zero and back
    int chosen = -1;         // which of the orders the game's cursor is on: Soultimate, Target, Purify, Item
    float turn[6] = {};      // how far each face is turned
    bool unity[2] = {};      // the first in front and the second are of one tribe; the second and the third
    bool ok = false;         // what a battle brought: the button that goes on
    // a menu. All of them have the same things in the same places on the bottom screen
    Overlay menu = NONE;     // which kind it is
    bool diaries = false;    // three of them to choose from
    uint32_t slots = 0;      // its buttons along the lower edge, one bit each: B, Y, X, A
    bool band = false;       // a line of help above them
    bool header_right = false; // something on the right of its name, as the money is
    bool spare = false;      // a number in the place of the third button
    compose::Box window;     // something over the rest
    bool answers = false;    // the buttons are its own; else they are below it too, and do nothing
    bool shade = false;      // and what is around it is in the shade
    bool composed = false;   // all that is needed to put it together has been drawn
};
struct Player { // what is the player's alone, and the game doesn't know of
    int pick = SOULTIMATE; // in the orders at the side
    float zoom = 1.3f;     // of the map: how large one of its pixels is
    bool right = false;    // what a battle has at the side is on the right: the gauge of a large one is on the left
    bool raised = false;   // the map is above the player's own gauge
    float gauge = 0;       // how much of the lens's gauge is there, as it comes and goes; and where it was last
    compose::Box gauge_box;
    float drift = 0;       // how far a menu's pattern has come, in its own pixels
};

class Tracker : public pica::gpu::Observer {
public:
    void show(Overlay overlay) { overlay_ = overlay; } // what the console shows from now on. Any thread
    Sight sight();
    bool wants(int screen) override;
    bool wants_texture(int screen, uint32_t vertices) override {
        if (leads_[screen] ? screen == 1 && (vertices == 6 || vertices == 60) : is_menu(now_[screen])) return true; // a menu's ground, a shade over it
        return screen == 1 && (corners_ ? corners_ >= 4 && (vertices == 24 || vertices == 60) /* what comes over a battle that is stopped */ : framed_ || vertices <= 60); // the map's
    }
    // What is seen must never depend on what is shown, or the two would chase each other
    bool wants_draw(int screen, uint32_t vertices, bool fog = false) override { return vertices <= ((screen == 0 || veiled_ /* a window's paper, and what is written on it */) && (screen || !fog) ? 4096u : 240u) || is_menu(now_[screen]); }
    bool wants_deep(int screen) override { return (screen == 0 && now_[0] == RESULTS) || is_menu(now_[screen]); } // levels are written so on the cards
    bool wants_look(int screen) override { return screen == 1 && is_menu(now_[1]); }
    bool takes_apart(int screen) override { return is_menu(now_[screen]); }
    pica::gpu::Plan untold(int screen) override {
        pica::gpu::Plan p;
        return p.layer = is_menu(now_[screen]), p.skip = p.layer && part_[screen] != CONTENT, p;
    }
    pica::gpu::Plan draw(const pica::gpu::Flat &flat) override;
    void expect() { expected_ = true; } // the player opens a menu: what comes after a question does here, too. Any thread
    void deep(int screen) override { more_[screen] = true, deep_ |= !screen; }
    pica::gpu::Picture done(int screen) override;

private:
    std::atomic<Overlay> overlay_{NONE};
    Overlay now_[2] = {}; // for the pictures being drawn
    bool started_[2] = {}, framed_ = false;
    int corners_ = 0, faces_ = 0, cards_ = 0, below_ = 0, dial_ = 0;
    Above above_; // of the top screen's picture: the two may be drawn in any order
    bool objective_ = false, talked_ = false; // what the player is to do is along its lower edge; there was a box of text in the last one
    bool covered_ = false, back_ = false, pin_ = false, frame_ = false, round_ = false, wheel_ = false;
    bool apart_ = false, begun_ = false; // results: this picture has the cards, the next one what is behind them; it has a draw
    // Menus. Most pictures have all but what is behind; that comes on its own, a part in each of the first ones and again when it changes
    enum Part { CONTENT, GROUND, STARS, BARS };
    Part part_[2] = {};          // what this picture is for
    int turn_[2] = {};           // pictures since the menu came, or another page of it
    uint32_t drawn_[2] = {};     // which parts there have been since then, one bit each
    uint32_t page_[2] = {}, page_now_[2] = {}, bars_ = 0, bars_now_ = 0; // changes with the ground; with the bars
    int bars_turn_ = 0;
    bool bars_due_ = false;
    bool past_[2] = {}, cleared_[2] = {}, buttons_ = false; // past what comes first; made empty; there has been a button
    enum { NEITHER, LEAD, BAR, BUTTON, SHADE, LOGO, BLACK } is_ = NEITHER; // this draw: what comes first, one of the bars or buttons, what makes the rest darker, or all black for a change of scene
    bool header_ = false;
    int leads_[2] = {}, rows_ = 0, choices_ = 0; // of diaries; of the title
    void look(const pica::gpu::Flat &flat);
    pica::gpu::Plan menu(const pica::gpu::Flat &flat);
    pica::gpu::Plan signs(const pica::gpu::Flat &flat);
    void asks(const pica::gpu::Flat &flat);
    // After an answer the game may fade to black, load for half a second, and fade in again with a menu. Until all of that menu is there the
    // scene stays as it was: `answered_` counts the top screen's pictures since the question, `held_` those that had nothing to show
    static constexpr int SOON = 150, LONGEST = 60, NEVER = 1 << 20;
    std::atomic<bool> expected_{false};
    int answered_ = NEVER, held_ = 0, early_ = 0; // early_: of those, the menu's own
    bool more_[2] = {}, dark_[2] = {}, deep_ = false; // this picture has something but the black that comes over all of it; that; and 3D, above
    bool lit_ = false; // and what comes then doesn't fade in
    int lit_left_ = 0;
    bool holds(int screen);
    int alone_ = 0;       // the top screen's pictures since the bottom one's latest
    bool veiled_ = false; // there has been a shade over all of the bottom screen, which comes under a window
    pica::gpu::Plan results(const pica::gpu::Flat &flat);
    pica::gpu::Plan battle(const pica::gpu::Flat &flat);
    Sight building_, published_;
    std::mutex lock_;
};

// A place for a finger: it touches the bottom screen, or holds a button
struct Spot {
    compose::Box place;   // on the console's screen
    compose::Box touches; // on the bottom one: the finger's place in `place`, there
    uint32_t button = 0;  // instead; frontend::Button
    bool zoom = false;    // instead: another size of the map
    int order = -1;       // the one of them it is
};
struct Arrangement {
    compose::Piece pieces[compose::PIECES];
    Spot spots[24];
    int piece_count = 0, spot_count = 0;
};
compose::Box touched(int order); // where an order is, on the bottom screen
// for the picture of the top screen under everything else, `overlay` over it: all there at `strength` 1, nothing at 0
void arrange(Overlay overlay, const Sight &sight, const Player &player, Arrangement *to, float strength = 1);
void progress(Arrangement *to, float share); // over that, along the lower edge: how far something has come

} // namespace hud
