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

enum Overlay { NONE, EXPLORING, FIGHTING, AIMING, RESULTS };
extern const char *const OVERLAY_NAMES[5];

enum Icon { PAD, LENS, RADAR, BIKE, ICONS };

struct Sight { // what the latest pictures of the two screens have shown
    bool layer = false;      // the bottom one was drawn as signs without their background
    bool talking = false;    // a box of text along the lower edge of the top one, where the signs would be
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
    bool poking = false;     // the same with Model Zero: a frame and the way back, nothing else but the watch's dial
    bool ready = false;      // before it starts: FIGHT! in the place of the first
    bool zero = false;       // the Zero Button in the middle of the wheel, which turns the watch into Model Zero and back
    int chosen = -1;         // which of the orders the game's cursor is on: Soultimate, Target, Purify, Item
    float turn[6] = {};      // how far each face is turned
    bool unity[2] = {};      // the first in front and the second are of one tribe; the second and the third
    bool results = false;    // what it brought: six friends around a sign above, the rest below
    bool ok = false;         // and the button that goes on
    uint32_t bars = 0;       // the names and gauges of those in front that show on the top screen, one bit each
};

class Tracker : public pica::gpu::Observer {
public:
    void show(Overlay overlay) { overlay_ = overlay; } // what the console shows from now on. Any thread
    Sight sight();
    bool wants(int screen) override;
    bool wants_texture(int screen, uint32_t vertices) override { return screen == 1 && !corners_ && (framed_ || vertices == 6 || vertices == 54); } // the map's
    // What is seen must never depend on what is shown, or the two would chase each other
    uint32_t most_vertices(int screen) override { return screen == 0 ? 4096 : 240; }
    pica::gpu::Plan draw(const pica::gpu::Flat &flat) override;
    bool done(int screen) override;

private:
    std::atomic<Overlay> overlay_{NONE};
    Overlay now_[2] = {}; // for the pictures being drawn
    bool started_[2] = {}, framed_ = false;
    int corners_ = 0, faces_ = 0, cards_ = 0, below_ = 0, dial_ = 0;
    uint32_t bars_ = 0; // of the top screen's picture: the two may be drawn in any order
    bool covered_ = false, talking_ = false, back_ = false, pin_ = false, frame_ = false;
    bool apart_ = false, begun_ = false; // results: this picture has the cards, the next one what is behind them; it has a draw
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
    bool other = false;   // instead: shows the other screen whole
};
struct Arrangement {
    compose::Piece pieces[compose::PIECES];
    Spot spots[24];
    int piece_count = 0, spot_count = 0;
};
constexpr compose::Box ZERO = {150, 110, 20, 20}; // where the Zero Button is touched, on the bottom screen
// for the picture of the top screen under everything else, `overlay` over it: all there at `strength` 1, nothing at 0
void arrange(Overlay overlay, const Sight &sight, Arrangement *to, float strength = 1);

} // namespace hud
