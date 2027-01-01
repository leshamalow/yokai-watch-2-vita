#include "hud.h"

#include "frontend/frontend.h"
#include "gxm/marks.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace hud {

using compose::Box;
using compose::Piece;
using pica::gpu::Flat;
using pica::gpu::Plan;

const char *const OVERLAY_NAMES[OVERLAYS] = {"none", "exploring", "fighting", "aiming", "touching", "panel", "results", "lens", "asking", "title", "menu"};

// ---- which draw is which ----

// textures, as pica::SceneInfo has them
constexpr uint32_t MAP_SIGNS = 0x2C6CE384;   // the arrow, pins
constexpr uint32_t MAP_FRAME = 0xFEB6DB66;   // the frame and the icons around the map
constexpr uint32_t FRAME_VERTICES = 54;      // of the frame itself: 9 rectangles, all in one draw
constexpr uint32_t WINDOWS = 0x63740802;     // windows with something to read, and the shade around them

// the icons, each a dome that the screen's lower edge cuts: the middle and the radius of the whole disc
struct Dome {
    float x, y, r;
};
constexpr Dome DOMES[ICONS] = {{40.2f, 231.0f, 31.5f}, {113.3f, 231.2f, 22.7f}, {177.3f, 230.4f, 22.7f}, {241.3f, 231.2f, 22.7f}}; // measured

// a battle's bottom screen: the wheel's faces and what is left of each one's soul, and the orders in its corners. Those in front first
struct Point {
    float x, y;
};
constexpr Point FACES[6] = {{86, 77}, {160, 34}, {234, 77}, {86, 163}, {160, 206}, {234, 163}};
constexpr Point SOULS[6] = {{58, 107}, {118.5f, 24.2f}, {220.5f, 35.2f}, {99.5f, 200.8f}, {201.5f, 211.8f}, {262, 129}};
constexpr Point CORNERS[4] = {{38.5f, 14.5f}, {284, 16.5f}, {40, 219.5f}, {278, 219.5f}}; // the names on them, as measured in French: Soultimate, Target, Purify, Item
// its top screen once it is won: the faces
constexpr Point CARDS[6] = {{18, 46}, {142, 26}, {266, 46}, {266, 142}, {142, 164}, {18, 142}};
// and before: under each one in front a name, a gauge and a soul, 122 pixels apart, down to its lower edge. They go up, off what
// comes below them now
constexpr float BAR_STEP = 122, BAR_TOP = 186, LIFT = 22;
// what the player is to do is written along the top screen's lower edge, from pixel 211 on. That band is made thinner
constexpr float THIN = 0.8f;
// Blasters' top screen: the player's own gauge in the left corner, and in the right one what three buttons do, each a disc of 26 pixels with
// the 3DS's letter at its lower right, 12 across. What can be done at once has a glow of 48 around it, and a light letter
constexpr Box LIFE = {12, 190, 102, 24};
constexpr struct {
    float x, y;
    marks::Mark key;
} MOVES[3] = {{322, 188, marks::SQUARE} /* the thing one holds */, {358, 188, marks::CIRCLE}, {340, 160, marks::TRIANGLE}};
constexpr float LETTER = 28, LETTER_R = 7.75f; // from the disc's corner to the letter's middle, less 8 down; half of the sign that covers it
// a menu's bottom screen: the band of help, what is written on it, the buttons
constexpr int BUSY = 6; // draws, besides the watch's dial: fewer are only its frame, as while something is seen above
constexpr float BAND_TOP = 173, BAND_H = 43, TEXT_TOP = 182, BUTTONS_TOP = 208;

Sight Tracker::sight() {
    std::lock_guard lk(lock_);
    return published_;
}

bool Tracker::wants(int screen) {
    if (started_[screen]) return true;
    started_[screen] = true;
    Overlay before = now_[screen];
    now_[screen] = overlay_;
    if (early_ && is_menu(published_.menu)) now_[screen] = published_.menu; // it is kept from being seen until it is there: no need to wait for the others
    if (!screen && before == SHEET && !is_menu(now_[0]) && !is_menu(published_.menu)) answered_ = held_ = early_ = 0; // out of a menu, the same way
    if (!is_menu(now_[screen])) return true;
    if (before != now_[screen]) turn_[screen] = 0, drawn_[screen] = page_[screen] = 0, bars_ = 0, bars_turn_ = -100;
    cleared_[screen] = false;
    int turn = turn_[screen]++;
    if (now_[screen] == TITLE) part_[screen] = !screen && turn % 2 == 0 ? GROUND : CONTENT; // lanterns swing there
    else if (!screen) part_[0] = turn % 240 == 0 || turn == 3 || turn == 8 || turn == 24 ? GROUND : CONTENT; // the first may be half faded in
    else {
        part_[1] = turn == 0 ? GROUND : turn == 1 ? STARS : turn == 2 || (bars_due_ && turn - bars_turn_ >= 3) ? BARS : CONTENT;
        if (part_[1] == BARS) bars_turn_ = turn;
    }
    return true;
}

static bool near_to(float a, float b, float by = 2) { return std::fabs(a - b) <= by; }

Plan Tracker::battle(const Flat &f) {
    float w = f.x1 - f.x0, h = f.y1 - f.y0, x = (f.x0 + f.x1) / 2, y = (f.y0 + f.y1) / 2;
    // the watch's dial, in six parts around the middle, there or not
    bool dial = !corners_ && f.vertices == 48 && f.x0 > 50 && f.x1 < 270 && f.y0 > 10 && f.y1 < 230;
    dial_ += dial, below_ += !dial, wheel_ |= f.vertices == 240 && near_to(f.x0, 42, 3) && near_to(f.y0, 2, 3) && near_to(f.x1, 278, 3) && near_to(f.y1, 238, 3);
    frame_ |= !corners_ && f.vertices == 42 && w > 318 && h > 238;
    // what is behind a game for the finger, from when it comes over the wheel until what came of it has been told, which can take three seconds
    if (f.vertices == 186 && w > 318 && h > 238) return round_ = true, covered_ = corners_ >= 4, Plan{};
    if (f.vertices == 6 && near_to(f.y0, 8, 3) && f.x0 > 228 && f.x1 < 318 && w > 70 && h > 24 && h < 34) building_.told = true; // what to do in it
    if (near_to(w, 95) && near_to(h, 120) && (near_to(f.x0, 0) || near_to(f.x1, 320)) && (near_to(f.y0, 1) || near_to(f.y0, 121))) corners_++;
    else if (corners_ >= 4 && w > 318 && h > 238) covered_ |= f.vertices != 3, building_.cover = building_.cover ? building_.cover : f.vertices; // a menu over it all, unless it is the black at the end of a battle
    else if (near_to(f.x0, 0) && near_to(f.y0, 193) && near_to(f.x1, 74) && near_to(f.y1, 239)) back_ = true; // a way back: an order is being given
    else if (near_to(f.x0, 83) && near_to(f.y0, 193) && near_to(f.x1, 237) && near_to(f.y1, 239)) pin_ = true;
    else if (corners_ >= 4 && near_to(w, 88) && near_to(h, 111) && std::fabs(x - 160) > 100) { // a line around it
        building_.chosen = (y > 120 ? 2 : 0) + (x > 160 ? 1 : 0);
        Plan plan;
        return plan.skip = now_[1] == FIGHTING, plan; // the player's own is shown
    } else if (f.vertices > 90 && (!corners_ || covered_ /* it comes over the wheel, and leaves so */) && near_to(f.x0, 48) && near_to(f.y0, 8) && near_to(f.x1, 272) && near_to(f.y1, 232)) round_ = true;
    else if (near_to(f.x0, 2) && near_to(f.y0, 208) && near_to(f.x1, 78) && near_to(f.y1, 240)) building_.lens_back = !corners_;
    else if (near_to(f.x0, 0) && near_to(f.y0, 0) && near_to(w, 120) && near_to(h, 78)) building_.ready = true;
    else if (corners_ >= 4 && near_to(f.x0, 110) && near_to(f.y0, 70) && near_to(f.x1, 210) && near_to(f.y1, 170)) building_.zero = true;
    else if (corners_ >= 4 && near_to(f.y0, 30, 1.5f) && near_to(f.y1, 62.8f, 1.5f) && (near_to(f.x0, 97) || near_to(f.x0, 160)) && (near_to(f.x1, 160) || near_to(f.x1, 223)))
        building_.unity[0] |= f.x0 < 120, building_.unity[1] |= f.x1 > 200; // the links between those in front
    else if (f.vertices == 6 && faces_ < 6 && corners_ >= 4 && w > 60 && w < 90 && near_to(w, h, 1)) { // 64 by 64, turned
        int best = 0;
        for (int i = 1; i < 6; i++)
            if (std::hypot(x - FACES[i].x, y - FACES[i].y) < std::hypot(x - FACES[best].x, y - FACES[best].y)) best = i;
        building_.turn[best] = f.turn, faces_++;
    }
    return {};
}

// Both the cards and what is behind them are wanted whole, to be put together at other sizes: every other picture has one of them alone
Plan Tracker::results(const Flat &f) {
    Plan plan;
    bool behind = f.x0 < 5 || f.y0 > 215; // or the sum in the lower corner
    if (!apart_) return plan.skip = !behind, plan;
    if (!begun_) begun_ = plan.clear = true, plan.area[2] = 400, plan.area[3] = 240;
    plan.skip = behind, plan.layer = true;
    return plan;
}

// What tells a menu, by where things are: a ground all over both screens, a bar with its name above, buttons below
void Tracker::look(const Flat &f) {
    const float w = f.x1 - f.x0, h = f.y1 - f.y0, wide = f.screen ? 320.0f : 400.0f;
    const bool full = f.x0 < 1 && f.y0 < 1 && f.x1 > wide - 1 && f.y1 > 239;
    is_ = NEITHER;
    if (full && f.vertices == 3) return void(is_ = BLACK);
    if (full && !past_[f.screen] && leads_[f.screen] < 2) {
        page_now_[f.screen] = page_now_[f.screen] * 31 + (f.texture ^ f.vertices);
        leads_[f.screen]++, is_ = LEAD;
        if (!f.screen) above_.book |= !above_.leads && f.vertices == 48 && near_to(f.x0, -16) && near_to(f.x1, 416), above_.leads++;
        return;
    }
    past_[f.screen] = true;
    if (!f.screen) {
        if (near_to(f.x0, 44) && near_to(f.y0, 22) && near_to(f.x1, 356) && near_to(f.y1, 214)) above_.logo = true, is_ = LOGO;
        else if (near_to(f.x0, 112) && near_to(f.x1, 288) && near_to(f.y0, 215) && near_to(f.y1, 232)) is_ = LOGO; // whose it is
        return;
    }
    if (!leads_[1]) return;
    compose::Box &over = building_.window;
    if (full && (f.texture == WINDOWS || header_)) { // what belongs to the page itself comes before its header
        building_.shade = true, over = {}, is_ = SHADE;
        return;
    }
    const bool button = f.y0 > 206 && f.y0 < 239 && near_to(h, 32) && w > 73 && w < 80; // they come from below, and leave that way
    if (!button && (building_.shade || over.w || (header_ && w > 290 && h > 150))) {
        // Over the rest (a list as large comes before the header): from here on nothing else is told from it but its buttons
        const float x0 = std::max(f.x0, 0.0f), y0 = std::max(f.y0, 0.0f), x1 = std::min(f.x1, 320.0f), y1 = std::min(f.y1, 240.0f);
        if (x1 <= x0 || y1 <= y0) return;
        if (!over.w) over = {x0, y0, x1 - x0, y1 - y0};
        if (over.w > 250) return; // that is its frame. A list within it goes on where nothing is seen of it
        const float right = std::max(over.x + over.w, x1), low = std::max(over.y + over.h, y1);
        over.x = std::min(over.x, x0), over.y = std::min(over.y, y0), over.w = right - over.x, over.h = low - over.y;
        return;
    }
    if ((f.y0 < 4 && f.y1 < 30) || (header_ && f.y1 < 24)) {
        const bool all = near_to(f.x0, 0) && near_to(f.x1, 320) && near_to(h, 24, 0.6f) && f.y0 < 0.6f; // it comes from above. What a battle brought has rows of 25
        header_ |= all, is_ = header_ ? BAR : NEITHER, building_.header_right |= header_ && (all ? f.vertices == 48 : f.x0 > 178 && f.x0 < 318);
    } else if (near_to(f.x0, 0) && near_to(f.x1, 320) && near_to(f.y0, 173) && near_to(f.y1, 216)) building_.band = true, is_ = BAR;
    else if (button) {
        is_ = BUTTON;
        if (building_.shade && !building_.answers) building_.slots = 0, building_.answers = true;
        for (int i = 0; i < 4; i++)
            if (near_to(f.x0, 2 + 80.0f * float(i))) building_.slots |= 1u << i;
    } else if (near_to(f.y0, 214) && near_to(f.y1, 240) && near_to(f.x0, 162)) building_.spare = true;
    if (is_ == BAR) bars_now_ = bars_now_ * 31 + (f.look ^ f.vertices ^ uint32_t(int(f.x0 + 64)) << 20 ^ uint32_t(int(f.y0 * 2 + 128)) << 10); // they slide in
    if (f.vertices == 78 && near_to(f.x0, 14) && near_to(w, 292) && near_to(h, 50)) rows_++;
    if (near_to(f.x0 + f.x1, 320, 3) && w > 150 && w < 212 && h > 30 && h < 64) choices_++;
}

Plan Tracker::menu(const Flat &f) {
    Plan plan;
    const int screen = f.screen;
    bool lead = is_ == LEAD;
    if (now_[screen] == TITLE && !screen) lead = is_ != LOGO; // lanterns, spirits, and the light over all of it
    const bool one = leads_[screen] == 1;
    switch (part_[screen]) {
    case GROUND: return plan.solid = f.vertices <= 36 && now_[screen] != TITLE /* else it would be seen coming */, plan.skip = is_ == BLACK || !lead || (now_[screen] != TITLE && !one), plan;
    case STARS: plan.skip = !lead || one; break;
    case BARS: plan.skip = is_ != BAR; break;
    case CONTENT: plan.skip = is_ == BLACK || is_ == SHADE /* the console's own goes over both halves */ || lead || (is_ == BAR && now_[screen] != TITLE);
    }
    auto empty = [&](float from, float to) { plan.clear = plan.first = true, plan.area[1] = from, plan.area[2] = screen ? 320.0f : 400.0f, plan.area[3] = to; };
    if (!cleared_[screen]) cleared_[screen] = true, empty(0, 240);
    else if (screen && part_[1] == CONTENT) { // a list goes on under the bars and the buttons, which won't be over it any more
        if (is_ == BAR && f.x1 - f.x0 > 318) f.y0 > 100 ? empty(BAND_TOP + 4, 240) : empty(0, 22);
        if (is_ == BUTTON && !buttons_) buttons_ = true, empty(BUTTONS_TOP, 240);
    }
    plan.layer = true;
    return plan;
}

Plan Tracker::draw(const Flat &f) {
    look(f);
    if (is_ != BLACK) more_[f.screen] = true;
    else {
        dark_[f.screen] = true;
        // only what is dimmed by it stays lit. Where there is nothing else it is the picture, and what may be written on it
        if ((answered_ < SOON || lit_) && !is_menu(now_[f.screen]) && (f.screen ? more_[1] : deep_)) {
            Plan none;
            return none.skip = true, none;
        }
    }
    if (f.fog && !f.screen && !is_menu(now_[0])) return {}; // the 3D scene's. The bottom screen has none: there it is what the game has left on, as after a battle
    Plan plan = signs(f); // whatever is shown
    return is_menu(now_[f.screen]) ? menu(f) : plan;
}

// A window: a shade over all that is there, a band from side to side, and on it what there is to say and the answers, each 164 by 41, or 54
// high for the first one of a game that is stopped, whose shade and the band's edges are one draw of four rectangles; of ten, with a frame around it, when
// it asks whether the player is sure. Whatever is all over the screen with that texture is such a shade
void Tracker::asks(const Flat &f) {
    const float x0 = std::max(f.x0, 0.0f), y0 = std::max(f.y0, 0.0f), x1 = std::min(f.x1, 320.0f), y1 = std::min(f.y1, 240.0f), w = x1 - x0, h = y1 - y0;
    Ask &a = building_.ask;
    if (is_ == BLACK) return;
    // the map can be larger than the screen: it is no shade, nor is its frame a window
    if ((f.vertices == 6 || f.texture == WINDOWS) && near_to(f.x0, 0) && near_to(f.y0, 0) && near_to(f.x1, 320) && near_to(f.y1, 240)) return veiled_ = true, a = {}, a.stopped = f.vertices == 24, void(a.dialog = f.vertices > 24);
    if (f.vertices == FRAME_VERTICES && w > 318 && h > 238) return veiled_ = false, void(a = {});
    // with nothing else on that screen, as after a battle, there is no shade: the band comes first
    if (!veiled_ && f.texture == WINDOWS && f.vertices == 18 && w > 318 && h > 60 && h < 230) veiled_ = true, a = {};
    if (!veiled_ || w <= 0 || h <= 0) return;
    auto join = [](compose::Box *to, float x0, float y0, float x1, float y1) {
        if (!to->w) return void(*to = {x0, y0, x1 - x0, y1 - y0});
        const float right = std::max(to->x + to->w, x1), low = std::max(to->y + to->h, y1);
        to->x = std::min(to->x, x0), to->y = std::min(to->y, y0), to->w = right - to->x, to->h = low - to->y;
    };
    if (w > 300 && h > 12) {
        if (a.loose) a.content = {}, a.loose = false; // the band comes first; what was there before is under it
        return join(&a.window, x0, y0, x1, y1);
    }
    if (w > 200 && h > 30) a.beside = {x0, y0, w, h}; // the window may come after it
    if (f.vertices == 72 && near_to(w, 164, 5) && h > 36 && h < 60 && a.count < Ask::MOST) a.answers[a.count++] = {x0, y0, w, h};
    a.loose = !a.window.w;
    if (a.loose || (y0 >= a.window.y - 2 && y1 <= a.window.y + a.window.h + 2)) join(&a.content, x0, y0, x1, y1);
    // without a band it can be the face of someone who talks on the top screen, 120 wide at most: that is no window
    a.there = a.loose ? a.count || (a.content.w > 180 && a.content.h > 40) : a.window.h > 40 && a.content.w > 0;
}

Plan Tracker::signs(const Flat &f) {
    Plan plan;
    if (f.screen) asks(f);
    if (f.screen == 0) {
        float w = f.x1 - f.x0, h = f.y1 - f.y0;
        for (const Point &p : CARDS)
            if (f.vertices == 6 && near_to(w, 64, 1) && near_to(h, 64, 1) && near_to(f.x0, p.x) && near_to(f.y0, p.y)) cards_++;
        if (f.vertices <= 54 && f.x0 > 5 && f.x0 < 30 && w > 340 && h > 50 && h < 100 && f.y0 > 140 && f.y1 <= 241) above_.talking = true; // 14,163 to 386,238, in three rectangles
        if (w > 425 && f.x0 < -10) {
            if (f.vertices == 36 && near_to(f.y0, 162) && near_to(f.y1, 240)) above_.message = true;
            if (f.vertices == 72 && near_to(f.y0, -8) && near_to(f.y1, 30)) above_.banner = true;
        }
        bool fast = f.vertices == 6 && near_to(f.x0, 350) && near_to(f.y0, 26) && near_to(f.x1, 385) && near_to(f.y1, 46);
        above_.fast |= fast;
        // nothing else in a battle is upright: 15 to 21 across and 27 to 107 down, with a face over it
        if (f.vertices <= 54 && w >= 3 && w < 26 && h >= 50 && h < 160 && f.x0 >= 0 && f.x1 < 60 && f.y0 >= 0 && f.y0 < 70) above_.boss = true;
        if (f.x1 < 80 && w < 40 && h > above_.edge.h && h < 230) above_.edge = {f.x0, f.y0, w, h};
        if (f.vertices >= 96 && f.vertices <= 180 && near_to(w, 92, 1) && near_to(h, 92, 1)) above_.gauge = true, above_.gauge_box = {f.x0, f.y0, w, h}; // 96, and six for each part that is lit
        if (f.vertices == 24 && near_to(f.x0, 0) && near_to(f.x1, 400) && near_to(f.y0, 211) && near_to(f.y1, 243)) objective_ = true;
        if (f.vertices == 12 && near_to(f.x0, LIFE.x) && near_to(f.y0, LIFE.y) && near_to(f.x1, LIFE.x + LIFE.w) && near_to(f.y1, LIFE.y + LIFE.h)) above_.life = true;
        if (above_.life && (f.vertices == 24 || f.vertices == 30)) // the console's button over that letter, as a part of the game's own picture
            for (const auto &m : MOVES) {
                const bool lit = f.vertices == 30;
                const float out = lit ? 11.0f : 0.0f;
                if (!near_to(f.x0, m.x - out) || !near_to(f.y0, m.y - out) || !near_to(f.x1, m.x + (lit ? 37 : 34)) || !near_to(f.y1, m.y + (lit ? 37 : 26))) continue;
                const Box from = marks::at(m.key);
                const float x = f.x0 + out + LETTER, y = f.y0 + out + LETTER - 8, wide = LETTER_R * 544 / 240 / 2.4f; // round on the console, where that screen is a little wider
                plan.sign = marks::picture(), plan.sign_light = lit ? 1 : 0.55f;
                plan.sign_from[0] = from.x, plan.sign_from[1] = from.y, plan.sign_from[2] = from.x + from.w, plan.sign_from[3] = from.y + from.h;
                plan.sign_to[0] = x - wide, plan.sign_to[1] = y - LETTER_R, plan.sign_to[2] = x + wide, plan.sign_to[3] = y + LETTER_R;
                return plan;
            }
        if (objective_ && f.y0 > 209) return plan.high = THIN, plan.foot = 240, plan.skip = talked_, plan; // and what is written on it; never over what someone says
        if (now_[0] == RESULTS) return results(f);
        if (now_[0] != FIGHTING && now_[0] != AIMING && now_[0] != TOUCHING && now_[0] != PANEL) return plan;
        if (fast) return plan.skip = now_[0] == FIGHTING, plan; // the HUD's own tells it there
        // the three bars, and whatever else goes with them. A message has its text there
        if (above_.message || f.y0 < BAR_TOP || f.y0 >= 240 || w > 125 || h > 46) return plan; // they leave by the lower edge now and then
        for (int i = 0; i < 3; i++)
            if (near_to(f.x0, 22 + BAR_STEP * float(i)) && near_to(w, 105) && near_to(h, 9)) above_.bars |= 1u << i;
        plan.dy = -LIFT;
        return plan;
    }
    if (near_to(f.x0, 242) && near_to(f.y0, 196) && near_to(f.x1, 318) && near_to(f.y1, 235)) {
        building_.ok = true;
        if (now_[1] == RESULTS) return plan.skip = true, plan; // the console's own goes elsewhere
    }
    if (!framed_) plan = battle(f);
    if (!framed_) {
        if (f.texture == MAP_SIGNS && f.vertices == 6) building_.arrow[0] = (f.x0 + f.x1) / 2, building_.arrow[1] = (f.y0 + f.y1) / 2; // the last one is the player
        if (f.texture == MAP_FRAME && f.vertices == FRAME_VERTICES) {
            building_.map = framed_ = true;
            // the icons are to stand on their own, without the frame under them
            if (now_[1] == EXPLORING) plan.clear = true, plan.area[0] = 0, plan.area[1] = 198, plan.area[2] = 320, plan.area[3] = 240;
        }
        return plan;
    }
    if (f.vertices == 6 && f.x0 < 1 && f.y0 < 1 && f.x1 > 319 && f.y1 > 239) building_.shaded = true;
    else if (f.texture == MAP_FRAME) {
        float x = (f.x0 + f.x1) / 2;
        if (near_to(f.x0, 296) && near_to(f.x1, 319)) (f.y0 < 100 ? building_.names : building_.area) = true;
        else if (near_to(f.x0, 3) && near_to(f.y0, 208) && near_to(f.x1, 79)) building_.area_open = true; // the way back from it
        else if (f.y1 > 230 && f.y0 > 190)
            for (int i = 0; i < ICONS; i++)
                if (x > DOMES[i].x - DOMES[i].r && x < DOMES[i].x + DOMES[i].r) building_.icons |= 1u << i;
    } else if (f.y1 < 24) building_.title[0] = std::min(building_.title[0], f.x0), building_.title[1] = std::max(building_.title[1], f.x1);
    plan.layer = now_[1] == EXPLORING;
    return plan;
}

bool Tracker::holds(int screen) {
    const bool more = more_[screen], menu = above_.leads && !deep_; // the ground of one, and no street
    if (!screen) above_.nothing = !more, above_.scenery = deep_;
    const bool dark = dark_[screen];
    more_[screen] = dark_[screen] = false;
    if (screen) return !is_menu(now_[1]) && (held_ || early_);
    deep_ = false;
    if (lit_ && (!dark || --lit_left_ < 0)) lit_ = false; // it has faded in
    if (expected_.exchange(false) && answered_ >= SOON) answered_ = SOON - 75;
    if (answered_ >= SOON) return false;
    answered_++;
    auto over = [&](bool lit) { return answered_ = NEVER, held_ = early_ = 0, lit_ = lit, lit_left_ = 40, false; };
    if (more && menu) return ++early_ > 20 ? over(false) : !is_menu(now_[0]); // a menu is shown once it is composed: layout::Waiting
    if (more) return held_ || early_ ? over(true) : false; // another place, or the same again: at once, too
    return ++held_ > LONGEST ? over(false) : true; // else it loads something larger
}

pica::gpu::Picture Tracker::done(int screen) {
    const bool hold = holds(screen);
    using pica::gpu::Picture;
    const bool menu = is_menu(now_[screen]);
    const Part part = part_[screen];
    Picture of_menu;
    of_menu.layer = part != GROUND;
    of_menu.coarse = part == STARS || (part == GROUND && screen);
    if (part != CONTENT) of_menu.kept = (part == GROUND ? screen ? compose::UNDER_BOTTOM : compose::UNDER_TOP : part == STARS ? compose::STARS : compose::BARS) - compose::UNDER_TOP;
    if (menu) {
        drawn_[screen] |= 1u << part;
        if (part == BARS) bars_ = bars_now_;
        if (screen) bars_due_ = bars_now_ != bars_;
        if (now_[screen] == TITLE) page_[screen] = 0; // its ground changes all the time
        else if (!page_[screen]) page_[screen] = page_now_[screen];
        else if (page_now_[screen] && page_now_[screen] != page_[screen]) page_[screen] = page_now_[screen], turn_[screen] = 0, drawn_[screen] = 0; // another one: from the start
    }
    started_[screen] = past_[screen] = false, page_now_[screen] = 0, leads_[screen] = screen ? leads_[1] : 0;
    if (screen != 1) {
        std::lock_guard lk(lock_);
        above_.results = cards_ >= 5, cards_ = 0;
        talked_ = above_.talking, objective_ = false;
        static_cast<Above &>(published_) = above_, above_ = {};
        if (++alone_ > 4) published_.ask = {}; // nothing is drawn on the bottom screen any more: what it asked has been answered
        bool cards = now_[0] == RESULTS && apart_ && begun_;
        apart_ = now_[0] == RESULTS && !apart_, begun_ = false;
        Picture is{cards};
        is.hold = hold;
        return menu ? of_menu : is;
    }
    bool layer = now_[1] == EXPLORING && framed_;
    alone_ = 0;
    building_.layer = layer;
    building_.orders = corners_ == 4 && faces_ == 6 && !covered_ && !back_;
    building_.aiming = !corners_ && back_ && pin_, building_.poking = back_ && frame_ && below_ == 2 && dial_ <= 6;
    building_.choosing = corners_ == 4 && faces_ == 6 && back_ && !covered_, building_.charging = round_;
    building_.task = (covered_ && !round_) || (back_ && !round_ && !building_.aiming && !building_.poking), building_.begun = building_.task && !covered_, building_.bare = building_.begun && !corners_;
    building_.busy = !building_.orders && (building_.task || back_ || (below_ >= BUSY && !wheel_)); // the wheel alone is a battle that ends
    building_.diaries = rows_ == 3;
    if (menu || (leads_[1] && published_.leads && !published_.scenery)) building_.ask = {}; // it has windows of its own
    if (Ask &a = building_.ask; !a.window.w || (a.beside.y < a.window.y + a.window.h - 2 && a.beside.y + a.beside.h > a.window.y + 2)) a.beside = {};
    veiled_ = false;
    if (leads_[1] && !framed_ && published_.leads) building_.menu = published_.logo ? choices_ ? TITLE : NONE : header_ || published_.book /* to save: that page above, and a question below without a name or buttons */ ? SHEET : NONE;
    const uint32_t all = 1u << CONTENT | 1u << GROUND, rest = 1u << STARS | 1u << BARS;
    if (building_.ask.there && (building_.ask.count || !building_.ask.loose)) answered_ = held_ = early_ = 0;
    building_.composed = menu && drawn_[0] == all && drawn_[1] == (now_[1] == TITLE ? 1u << CONTENT : all | rest);
    if (menu) building_.layer = true;
    if (building_.composed) answered_ = NEVER, held_ = early_ = 0;
    if (building_.title[0] >= building_.title[1]) building_.title[0] = 60, building_.title[1] = 260;
    {
        std::lock_guard lk(lock_);
        static_cast<Above &>(building_) = published_; // the other screen's
        published_ = building_;
    }
    building_ = {}, building_.title[0] = 320, building_.title[1] = 0;
    framed_ = covered_ = back_ = pin_ = frame_ = round_ = wheel_ = false, corners_ = faces_ = below_ = dial_ = leads_[1] = rows_ = choices_ = 0, header_ = buttons_ = false, bars_now_ = 0;
    Picture is{layer};
    is.hold = hold;
    return menu ? of_menu : is;
}

// ---- where each goes ----

namespace {
// One look for all of it. What is taken from the game has a white line around it and a thin dark one outside, to be told from
// light and dark grounds alike; what has no ground of its own lies on the same dark glass; the console's buttons are of one size, above on
// the left of what they press. Nothing comes closer to an edge than MARGIN, and all of it keeps to the sides
constexpr float MARGIN = 14, RING = 2.5f, RIM = 1.5f, STRENGTH = 0.94f, KEY = 24;
constexpr float RIGHT = compose::WIDTH - MARGIN, LOW = compose::HEIGHT - 8;
constexpr float GLASS[4] = {0.08f, 0.09f, 0.14f, 0.6f};
constexpr float ACROSS = 2.4f, DOWN = 544.0f / 240; // from the top screen's pixels to the console's

struct Builder {
    Arrangement &a;
    bool right = false; // each thing as far from the right edge as it would be from the left one, but not itself turned around
    Box side(Box to) const { return right ? Box{compose::WIDTH - to.x - to.w, to.y, to.w, to.h} : to; }
    Piece *piece(compose::Source source, Box from, Box to, float radius = 0, float alpha = STRENGTH) {
        if (a.piece_count >= compose::PIECES) return &a.pieces[compose::PIECES - 1];
        Piece &p = a.pieces[a.piece_count++];
        p = {};
        p.source = source, p.from = from, p.to = side(to), p.radius = radius, p.alpha = alpha;
        return &p;
    }
    // with the lines around it, the dark one outside of `to`
    Piece *framed(compose::Source source, Box from, Box to, float radius, float ring = RING) {
        float x = RIM * from.w / to.w, y = RIM * from.h / to.h;
        Piece *p = piece(source, {from.x - x, from.y - y, from.w + 2 * x, from.h + 2 * y}, {to.x - RIM, to.y - RIM, to.w + 2 * RIM, to.h + 2 * RIM}, radius + RIM);
        p->ring = ring, p->rim = RIM, p->light = 0.96f;
        return p;
    }
    Piece *disc(Box from, float x, float y, float r, float ring = RING) { return framed(compose::BOTTOM, from, {x - r, y - r, 2 * r, 2 * r}, r, ring); }
    void mark(marks::Mark m, float x, float y, float high = KEY, float alpha = 1) { // around a point
        float wide = high * marks::width(m);
        piece(compose::MARKS, marks::at(m), {x - wide / 2, y - high / 2, wide, high}, 0, alpha);
    }
    void key_of(marks::Mark m, float x, float y, float r) { mark(m, x - r * 0.74f, y - r * 0.74f); } // for a disc
    Piece *band(Box to, float radius, float r, float g, float b, float alpha) {
        Piece *p = piece(compose::MARKS, marks::at(marks::PLAIN), to, radius, alpha);
        p->tint[0] = r, p->tint[1] = g, p->tint[2] = b;
        return p;
    }
    void glass(Box to, float radius, float strength = 1) {
        band(to, radius, GLASS[0], GLASS[1], GLASS[2], GLASS[3] * strength);
        framed(compose::MARKS, marks::nothing(), to, radius)->alpha *= strength;
    }
    Spot *spot(Box place, Box touches) {
        if (a.spot_count >= int(std::size(a.spots))) return &a.spots[std::size(a.spots) - 1];
        a.spots[a.spot_count] = {side(place), touches};
        return &a.spots[a.spot_count++];
    }
    void key(Box place, uint32_t button) { spot(place, {})->button = button; }
};

// ---- exploring ----

// The radar, day or night, and the objective are the top screen's own already: above on the right, and along the lower edge
// when the player stands still
void exploring(const Sight &s, const Player &player, Builder b) {
    if (!s.map || s.shaded) return;
    // the map in the lower corner above the objective, or above the player's own gauge, the place's name over it between L and R, which turn the camera
    constexpr float BAR = 26, EDGE = 4;
    const Box PANEL = {MARGIN, player.raised ? 264.0f : 334.0f, 232, 150};
    const Box WINDOW = {PANEL.x + EDGE, PANEL.y + BAR, PANEL.w - 2 * EDGE, PANEL.h - BAR - EDGE};
    b.framed(compose::BOTTOM, {160, 27, 0.01f, 0.01f}, PANEL, 12); // the color of the frame there
    // around the player, as large as they want it; while the whole area's is above, what is in the middle of this one
    float enlarged = s.area_open ? 1.0f : player.zoom, w = std::min(WINDOW.w / enlarged, 296.0f), h = std::min(WINDOW.h / enlarged, 164.0f);
    float x = std::clamp((s.area_open ? 160 : s.arrow[0]) - w / 2, 8.0f, std::max(8.0f, 296 - w)), y = std::clamp((s.area_open ? 115 : s.arrow[1]) - h / 2, 32.0f, std::max(32.0f, 197 - h));
    b.piece(compose::BOTTOM, {x, y, w, h}, WINDOW, 8);
    float room = PANEL.w - 2 * 32, wide = std::max(s.title[1] - s.title[0] + 4, 20.0f), times = std::min(1.2f, room / wide);
    b.piece(compose::BOTTOM, {(s.title[0] + s.title[1] - wide) / 2, 2, wide, 16}, {PANEL.x + (PANEL.w - wide * times) / 2, PANEL.y + BAR / 2 - 8 * times + 1, wide * times, 16 * times}, 0, 1);
    // its two switches, on its right side: the names of places, and the whole area's map above
    const float SIDE = WINDOW.x + WINDOW.w - 17;
    constexpr struct {
        float x, y, down;
    } SWITCHES[2] = {{307.5f, 47.5f, 18}, {307.5f, 183.5f, 52}};
    for (int i = 0; i < 2; i++) {
        if (!(i ? s.area : s.names)) continue;
        const auto &it = SWITCHES[i];
        b.disc({it.x - 11, it.y - 11, 22, 22}, SIDE, WINDOW.y + it.down, 12);
        b.spot({SIDE - 17, WINDOW.y + it.down - 17, 34, 34}, {it.x - 4, it.y - 4, 8, 8});
    }

    if (s.area_open) { // the whole area's map above: a finger slides it, and there is a way back
        constexpr float TIMES = 1.3f;
        const Box back = {PANEL.x + PANEL.w + 16, PANEL.y + PANEL.h - 31 * TIMES, 76 * TIMES, 31 * TIMES};
        b.framed(compose::BOTTOM, {3, 208, 76, 31}, back, 12);
        b.mark(marks::CROSS, back.x + 2, back.y + 2);
        b.spot(back, {14, 216, 50, 16}), b.spot({0, 0, compose::WIDTH, PANEL.y - 6}, {30, 44, 250, 120});
        return;
    }
    // the icons, small, one below the other under the radar; whole discs again: under the screen's edge their last row goes on
    struct Bubble {
        Icon icon;
        marks::Mark key;
    };
    static constexpr Bubble BUBBLES[] = {{PAD, marks::TRIANGLE}, {RADAR, marks::PAD_UP}, {LENS, marks::SQUARE}, {BIKE, marks::PAD_DOWN}};
    constexpr float R = 29, X = RIGHT - R, FIRST = 184, APART = 69;
    float down = FIRST;
    float places[ICONS] = {};
    for (const Bubble &u : BUBBLES) {
        if (!(s.icons >> u.icon & 1)) continue;
        const Dome &d = DOMES[u.icon];
        float r = u.icon == PAD ? 35.5f : d.r; // its name is wider than its dome: from 10 to 69 in French
        b.disc({d.x - r, d.y - r, 2 * r, 2 * r}, X, down, R, u.icon == PAD ? 3.5f : RING);
        b.spot({X - R - 4, down - R - 4, 2 * R + 8, 2 * R + 8}, {d.x - 12, d.y - 14, 24, 20});
        places[u.icon] = down, down += APART;
    }
    for (const Bubble &u : BUBBLES)
        if (s.icons >> u.icon & 1) b.key_of(u.key, X, places[u.icon], R);
    b.mark(marks::KEY_L, PANEL.x + 17, PANEL.y + BAR / 2 + 1, 22), b.spot({PANEL.x, PANEL.y - 6, 46, 32}, {2, 1, 26, 18});
    b.mark(marks::KEY_R, PANEL.x + PANEL.w - 17, PANEL.y + BAR / 2 + 1, 22), b.spot({PANEL.x + PANEL.w - 46, PANEL.y - 6, 46, 32}, {292, 1, 26, 18});
    b.mark(marks::PAD_LEFT, WINDOW.x + 16, WINDOW.y + WINDOW.h - 15), b.mark(marks::ZOOM, WINDOW.x + 40, WINDOW.y + WINDOW.h - 15);
    b.spot({WINDOW.x, WINDOW.y + 6, WINDOW.w - 42, WINDOW.h - 6}, {})->zoom = true;
}

// Through the lens: all of it is the top screen's, but for the way back. While something hidden is being found, the gauge around the glass is
// also where the radar is otherwise, larger: a finger that moves the lens is over it
void lens(const Sight &s, const Player &player, Builder b) {
    if (player.gauge > 0.01f) {
        constexpr float R = 60;
        b.framed(compose::TOP, player.gauge_box, {RIGHT - 2 * R, MARGIN, 2 * R, 2 * R}, R)->alpha = player.gauge;
    }
    if (!s.lens_back) return;
    constexpr float TIMES = 1.3f;
    constexpr Box BACK = {MARGIN, LOW - 31 * TIMES, 75 * TIMES, 31 * TIMES};
    b.framed(compose::BOTTOM, {2.5f, 208.5f, 75, 31}, BACK, 12);
    b.mark(marks::CROSS, BACK.x + 3, BACK.y + 3);
    b.spot(BACK, {14, 216, 50, 16});
}

// Something to answer, in the middle of the scene, above what is being said there: the game's own window, cut down to what is on it
void asking(const Sight &s, Builder b) {
    Ask a = s.ask;
    if (!a.there || s.layer) return; // that picture still is of signs alone
    if (a.loose) a.window = {0, 0, 320, 240};
    constexpr float SIDE = 20, ABOVE = 10, HIGHEST = 312, WIDEST = 640, MIDDLE = 186; // the box of what is said begins at 370
    Box from = a.content;
    from.x -= SIDE, from.w += 2 * SIDE, from.y -= ABOVE, from.h += 2 * ABOVE;
    const float right = std::min(from.x + from.w, 320.0f), low = std::min(from.y + from.h, a.window.y + a.window.h);
    from.x = std::max(from.x, 0.0f), from.y = std::max(from.y, a.window.y), from.w = right - from.x, from.h = low - from.y;
    if (from.w < 40 || from.h < 20) return;
    const float times = std::min({1.95f, HIGHEST / from.h, WIDEST / from.w});
    const Box to = {std::round(compose::WIDTH / 2.0f - from.w * times / 2), std::round(std::max((a.stopped || (a.dialog && !s.talking) ? compose::HEIGHT / 2.0f : MIDDLE) - from.h * times / 2, 26.0f)), std::round(from.w * times), std::round(from.h * times)};
    b.band({to.x - 4, to.y + 5, to.w + 8, to.h + 6}, 24, 0, 0, 0, 0.35f);
    b.framed(compose::BOTTOM, from, to, 20)->alpha = 1;
    b.mark(marks::CIRCLE, to.x + to.w - 26, to.y + to.h + 1, 30);
    if (a.count > 1 || a.dialog) b.mark(marks::CROSS, to.x + 26, to.y + to.h + 1, 30);
    if (a.dialog && !a.count) return void(b.spot(to, from)); // the game knows what is there
    for (int i = 0; i < a.count; i++) {
        const Box &k = a.answers[i];
        b.spot({to.x + (k.x - from.x) * times, to.y + (k.y - from.y) * times, k.w * times, k.h * times}, {k.x + 12, k.y + 8, k.w - 24, k.h - 16});
    }
    if (!a.count) b.key(to, frontend::BTN_A); // to be read: a finger anywhere on it goes on
}

// ---- a battle ----

// The orders at the side, one below the other, each a pill cut out of the corner that has its name; the Zero Button below them, between what
// stops the battle and what makes it faster. All of it is on one side: on the right while a large one's gauge is on the left (Player::right)
constexpr Box DOCK = {MARGIN, 92, 133, 44}; // the first
constexpr float DOCK_STEP = 49, ZERO_R = 27, LAST_ROW = DOCK.y + 4 * DOCK_STEP + 3 + ZERO_R, SMALL_R = 19;
constexpr float PAUSE_X = DOCK.x + 13, FAST_X = DOCK.x + DOCK.w - 14;

Box order_box(const Sight &s, int i) {
    if (i == ZERO) return {DOCK.x + DOCK.w / 2 - ZERO_R, DOCK.y + 4 * DOCK_STEP + 3, 2 * ZERO_R, 2 * ZERO_R};
    if (i == SOULTIMATE && s.ready) return {DOCK.x, DOCK.y - 31, DOCK.w, DOCK.h + 31}; // FIGHT!, which is larger
    return {DOCK.x, DOCK.y + DOCK_STEP * float(i), DOCK.w, DOCK.h};
}
Box order_picture(const Sight &s, int i) {
    if (i == ZERO) return {110, 70, 100, 100};
    if (i == SOULTIMATE && s.ready) return {3, 6, 94, 53};
    return {CORNERS[i].x - 39, CORNERS[i].y - 13, 78, 25.8f};
}

// In three steps, so that what comes from one picture stays together: the ground, the orders, the console's buttons
struct Dock {
    const Sight &s;
    int count, pick;
    Dock(const Sight &sight, const Player &player) : s(sight), count(s.zero ? int(ORDERS) : int(ZERO)), pick(std::min(player.pick, count - 1)) {}
    Box place(int i) const { // the one picked comes forward, larger
        Box p = order_box(s, i);
        return i == pick ? Box{p.x + (i == ZERO ? -3 : 5), p.y - 2, p.w + (i == ZERO ? 6 : 8), p.h + 4} : p;
    }
    void ground(Builder b) const {
        const Box first = order_box(s, 0), chosen = place(pick);
        b.band({first.x - 7, first.y - 7, DOCK.w + 14, LAST_ROW + ZERO_R - first.y + 14}, 20, GLASS[0], GLASS[1], GLASS[2], 0.36f);
        b.band({chosen.x - 6, chosen.y - 6, chosen.w + 12, chosen.h + 12}, (pick == ZERO ? chosen.h / 2 : 17) + 6, 1, 0.93f, 0.55f, 0.85f);
    }
    void orders(Builder b) const {
        for (int k = 0; k < count; k++) { // the one picked last, over its neighbors
            int i = k == count - 1 ? pick : k < pick ? k : k + 1;
            Box to = place(i);
            b.framed(compose::BOTTOM, order_picture(s, i), to, i == ZERO ? to.h / 2 : 17, i == pick ? 3.5f : RING);
        }
        for (int i = 0; i < count; i++) {
            Spot *at = b.spot(order_box(s, i), touched(i));
            at->order = i, at->button = i == SOULTIMATE && s.ready ? uint32_t(frontend::BTN_A) : 0u; // the game doesn't take a touch for FIGHT!
        }
    }
    void keys(Builder b) const {
        const Box chosen = place(pick), last = order_box(s, count - 1);
        b.mark(marks::CIRCLE, chosen.x + chosen.w + 1, chosen.y + chosen.h / 2);
        if (s.zero) b.mark(marks::SQUARE, last.x + 5, last.y + 5);
    }
};

// Those in front, each before the name and the gauge that the top screen has. A Unity, which the wheel shows as a link between two of a
// tribe, is a halo around both, of the link's color
constexpr float FACE = 28; // of a face on the wheel, without what is around it
void face(const Sight &s, Builder b, int place, float x, float y, float r) {
    const Point &p = FACES[place];
    int link = place > 0 && place < 3 && s.unity[place - 1] ? place - 1 : place < 2 && s.unity[place] ? place : -1;
    if (link >= 0) b.piece(compose::BOTTOM, {link ? 191.0f : 128.0f, 46, 1, 1}, {x - r - 6, y - r - 6, 2 * r + 12, 2 * r + 12}, r + 6);
    b.disc({p.x - FACE, p.y - FACE, 2 * FACE, 2 * FACE}, x, y, r)->turn = s.turn[place];
}
void in_front(const Sight &s, Builder b, bool touch = false) {
    for (int i = 0; i < 3; i++)
        if (s.bars >> i & 1) {
            float x = (26 + BAR_STEP * float(i)) * ACROSS - 23, y = (226 - LIFT) * DOWN;
            face(s, b, i, x, y, 23);
            if (touch) b.spot({x - 23, y - 23, 46, 46}, {FACES[i].x - 10, FACES[i].y - 10, 20, 20});
        }
}

// The names and gauges of the three in front are the top screen's own (Tracker lifts them a little)
void fighting(const Sight &s, const Player &player, Builder b) {
    if (!s.orders || !(s.bars || s.ready)) return; // the game takes the bars away for what isn't to be missed, and once it is won
    // those behind between L and R, which turn the wheel: in the middle of the lower edge. Before the fight those in front too, and all of
    // it above the message
    constexpr float R = 17, STEP = 48, HIGH = 40;
    const bool all = !s.bars;
    const float row = s.message ? 162 * DOWN - HIGH / 2 - 10 : LOW - HIGH / 2, wide = STEP * float(all ? 6 : 3) + (all ? 26 : 10), left = compose::WIDTH / 2.0f - wide / 2;
    b.glass({left, row - HIGH / 2, wide, HIGH}, HIGH / 2);
    if (all) b.band({compose::WIDTH / 2.0f - 1, row - 12, 2, 24}, 1, 0.9f, 0.9f, 0.96f, 0.5f);
    const Dock dock(s, player);
    Builder d = b;
    d.right = player.right;
    dock.ground(d);
    auto small = [&](float x, float r) { return Box{x - r, LAST_ROW - r, 2 * r, 2 * r}; };
    if (!s.ready) {
        if (s.fast) d.band(small(FAST_X, SMALL_R + 4), SMALL_R + 4, 1, 0.55f, 0.2f, 0.9f);
        d.glass(small(FAST_X, SMALL_R), SMALL_R);
    }
    d.glass(small(PAUSE_X, SMALL_R), SMALL_R);

    in_front(s, b, true);
    auto x_of = [&](int place) { return left + (all ? 13 : 5) + STEP * (float(all ? place : place - 3) + 0.5f) + (all ? place < 3 ? -4 : 4 : 0); };
    for (int i = all ? 0 : 3; i < 6; i++) face(s, b, i, x_of(i), row, R), b.spot({x_of(i) - 20, row - 20, 40, 40}, {FACES[i].x - 10, FACES[i].y - 10, 20, 20});
    for (int i = all ? 0 : 3; i < 6; i++) {
        const Point &p = SOULS[i];
        b.piece(compose::BOTTOM, {p.x - 11, p.y - 11, 22, 22}, {x_of(i) - 24, row + 1, 18, 18}, 9);
    }
    dock.orders(d);

    dock.keys(d);

    b.mark(marks::KEY_L, left - 17, row), b.key({left - 42, row - 26, 41, 50}, frontend::BTN_L);
    b.mark(marks::KEY_R, left + wide + 17, row), b.key({left + wide + 1, row - 26, 41, 50}, frontend::BTN_R);
    if (!s.ready) {
        d.mark(marks::FAST, FAST_X + 1, LAST_ROW + 1, 24), d.mark(marks::TRIANGLE, FAST_X + 12, LAST_ROW - 17, 22);
        d.key({FAST_X - 22, LAST_ROW - 29, 50, 58}, frontend::BTN_X);
    }
    d.mark(marks::PAUSE, PAUSE_X, LAST_ROW + 1, 22, 0.95f), d.mark(marks::KEY_START, PAUSE_X, LAST_ROW - 20, 17);
    d.key({0, LAST_ROW - 29, 50, 58}, frontend::BTN_START);
}

// Aiming at an enemy: the sight and whom it is on are the top screen's. The bottom one's two buttons, below the gauges. A finger
// anywhere else moves the sight (layout::LensHand)
void aiming(const Sight &s, Builder b) {
    if (!s.aiming && !s.poking) return;
    constexpr Box BACK = {330.0f, LOW - 38, 72, 38}, PIN = {330.0f + 88, LOW - 38, 150, 38};
    in_front(s, b);
    b.framed(compose::BOTTOM, {1, 197, 72, 38}, BACK, 14), b.spot(BACK, {8, 200, 58, 32});
    if (s.aiming) b.framed(compose::BOTTOM, {85, 197, 150, 38}, PIN, 14), b.spot(PIN, {93, 200, 134, 32});
    b.mark(marks::CROSS, BACK.x + 1, BACK.y + 3);
}

// What an order asks of the finger, at the side over the fight: the round of the watch, cut out of the bottom screen. Whom it is for, on the
// wheel, or a game: to trace, to turn, to touch
void touching(const Sight &s, const Player &player, Builder b) {
    if (!s.choosing && !s.charging && !s.busy) return; // what comes after these stays in the round, until there is a better place for it
    constexpr float R = 158, X = MARGIN + R, Y = 16 + R; // down to where the first gauge begins
    float r = s.charging ? 113.0f : 119.0f;
    in_front(s, b);
    b.right = player.right;
    b.disc({160 - r, 120 - r, 2 * r, 2 * r}, X, Y, R, 4)->alpha = 1;
    constexpr float TIMES = 1.2f;
    constexpr Box BACK = {X + R - 34, Y + R - 46 * TIMES, 74 * TIMES, 46 * TIMES}, LABEL = {X + R - 46, 16, 86 * TIMES, 32 * TIMES};
    if (s.charging && s.told) b.framed(compose::BOTTOM, {231, 6, 86, 32}, LABEL, 12); // what to do
    b.framed(compose::BOTTOM, {0, 193, 74, 46}, BACK, 14), b.mark(marks::CROSS, BACK.x + 3, BACK.y + 3);
    b.spot(BACK, {8, 200, 58, 32});
    b.spot({X - R, Y - R, 2 * R, 2 * R}, {160 - r, 120 - r, 2 * r, 2 * r});
}

// Whatever else a battle has on the bottom screen, all of it in a window over the fight, as large as the round above and where that is:
// the things to use, what is new and what nobody has seen yet. The console never leaves the fight for it
void panel(const Sight &s, const Player &player, Builder b) {
    if (!s.busy) return;
    constexpr float TIMES = 1.4f;
    constexpr Box PLACE = {MARGIN, MARGIN, 320 * TIMES, 240 * TIMES};
    in_front(s, b);
    b.right = player.right;
    b.framed(compose::BOTTOM, {0, 0, 320, 240}, PLACE, 16)->alpha = 1;
    b.spot(PLACE, {0, 0, 320, 240});
}

// What a battle brought. The title above on the left and the sum below on the right stay where the top screen has them
void results(const Sight &s, Builder b) {
    // the ground has a dark hole for the sign, which isn't there any more: what is beside it goes over that
    b.piece(compose::TOP, {268, 91, 130, 58}, {137 * ACROSS, 91 * DOWN, 130 * ACROSS, 58 * DOWN}, 0, 1);
    // the six cards around the sign, smaller, on the left
    constexpr Box FRIENDS = {8, 18, 380, 218};
    constexpr float TIMES = 1.56f;
    b.piece(compose::CARDS, FRIENDS, {8, 112, FRIENDS.w * TIMES, FRIENDS.h * TIMES}, 0, 1);
    // the bottom screen: experience, money, things
    b.framed(compose::BOTTOM, {0, 0, 320, 240}, {RIGHT - 338, 122, 338, 253.5f}, 16)->alpha = 1;
    if (!s.ok) return;
    constexpr Box OK = {530, 456, 106, 53};
    b.piece(compose::MARKS, marks::at(marks::KEY_OK), OK, 0, 1);
    b.spot(OK, {262, 206, 36, 20});
}

// ---- menus ----

// Both screens side by side, half the console's each: the top one on the left, the bottom one on the right, on one ground. The bar with the
// menu's name goes along the upper edge, the line of help and the buttons below them along the lower one, from side to side, each with the
// console's own button on it. What is between them keeps one size and one place in every menu, so that nothing jumps from one to the next

constexpr float HALF = compose::WIDTH / 2.0f, WIDE_ = compose::WIDTH, HIGH_ = compose::HEIGHT;
constexpr float NAME = 46;                          // the upper bar's height, from 24 pixels
constexpr float BIG = 1.8f, BUTTON_W = 78 * BIG, BUTTON_H = 32 * BIG, BUTTON_Y = HIGH_ - BUTTON_H;
constexpr float TILE = 128;                         // the pattern's, which is the same again after that

struct Lay { // from the bottom screen to the console's
    float x, y, times;
    Box operator()(const Box &b) const { return {x + b.x * times, y + b.y * times, b.w * times, b.h * times}; }
};
constexpr Lay RIGHT_HALF = {HALF + 8, 86, 1.45f};

// the pattern, going slowly over the ground: windows of it, each within one picture wherever it has come to
void pattern(Builder b, const Player &player, float x, float w) {
    constexpr float TIMES = 2.6f;
    const int across = w > HALF ? 2 : 1;
    const float wide = w / float(across), high = HIGH_ / 2;
    for (int i = 0; i < 2 * across; i++) {
        float left = float(i % across) * wide, up = float(i / across) * high;
        b.piece(compose::STARS, {std::fmod(left / TIMES + player.drift, TILE), std::fmod(up / TIMES + player.drift, TILE), wide / TIMES, high / TIMES}, {x + left, up, wide, high}, 0, 1);
    }
}
void part(Builder b, compose::Source source, Box from, const Lay &lay) { b.piece(source, from, lay(from), 0, 1); }

// one of the four places for a button below: 0 and 3 in the corners, the others beside the middle
void button(Builder b, int place, float x, float times, bool works) {
    const Box from = {1 + 80 * float(place), BUTTONS_TOP, 78, 32}, to = {x, HIGH_ - 32 * times, 78 * times, 32 * times};
    b.piece(compose::BOTTOM, from, to, 0, 1);
    if (works) b.spot({to.x - 6, to.y - 6, to.w + 12, to.h + 6}, {from.x + 8, from.y + 6, 62, 20});
}
void button_key(Builder b, int place, float x, float times) {
    static constexpr marks::Mark KEYS[4] = {marks::CROSS, marks::SQUARE, marks::TRIANGLE, marks::CIRCLE};
    b.mark(KEYS[place], x + 13.7f * times, HIGH_ - 13.5f * times, 23 * times);
}

void title(const Sight &s, Builder b) {
    b.piece(compose::UNDER_TOP, {0, 0, 400, 240}, {0, 0, WIDE_, HIGH_}, 0, 1);
    constexpr float LOGO = 1.57f, CHOICE = 1.82f;
    b.piece(compose::CARDS, {40, 18, 320, 198}, {31, 79, 320 * LOGO, 198 * LOGO}, 0, 1);
    b.piece(compose::CARDS, {104, 214, 192, 20}, {WIDE_ / 2 - 192, 486, 384, 40}, 0, 1);
    const Box all = {54, 20, 212, 216};
    constexpr Lay CHOICES = {752 - 160 * CHOICE, 60 - 28 * CHOICE, CHOICE};
    if (!s.window.w) return part(b, compose::BOTTOM, all, CHOICES), void(b.spot(CHOICES(all), all));
    b.band({0, 0, WIDE_, HIGH_}, 0, 0, 0, 0, 0.5f); // something to read or to answer
    part(b, compose::BOTTOM, s.window, RIGHT_HALF), b.spot(RIGHT_HALF(s.window), s.window);
}

void sheet(const Sight &s, const Player &player, Builder b) {
    const bool book = s.book; // its page is all of the left half; the other half has a ground of its own
    const float left = book ? HALF : 0, wide = WIDE_ - left;
    b.piece(book ? compose::UNDER_BOTTOM : compose::UNDER_TOP, {0, 0, book ? 320.0f : 400.0f, 240}, {left, 0, wide, HIGH_}, 0, 1);
    pattern(b, player, left, wide);
    // the bars, their ends and what is in the middle as wide as it was drawn
    constexpr float TALL = NAME / 24;
    if (book) b.piece(compose::BARS, {0, 0, HALF / TALL, 24}, {HALF, 0, HALF, NAME}, 0, 1);
    else {
        constexpr float NAME_W = 160, MONEY = 176, AFTER = 307; // whole pixels: no seams
        const float end = s.header_right ? 684 : WIDE_;
        b.piece(compose::BARS, {0, 0, NAME_W, 24}, {0, 0, AFTER, NAME}, 0, 1);
        b.piece(compose::BARS, {NAME_W, 0, s.header_right ? 14.0f : 320 - NAME_W, 24}, {AFTER, 0, end - AFTER, NAME}, 0, 1);
        if (s.header_right) b.piece(compose::BARS, {MONEY, 0, 320 - MONEY, 24}, {end, 0, WIDE_ - end, NAME}, 0, 1);
    }
    const float low = s.window.y + s.window.h; // of what lies over the rest
    const bool help = s.band && low < TEXT_TOP, buttons = s.slots && low < BUTTONS_TOP + 4;
    constexpr float HELP = 1.6f;
    const Lay line = {left + wide / 2 - 160 * (book ? 1.45f : HELP), 455 - 194.5f * HELP, book ? 1.45f : HELP};
    if (s.band) {
        Box core = line({6, BAND_TOP, 308, BAND_H});
        core = {std::round(core.x), std::round(core.y), std::round(core.w), std::round(core.h)};
        b.piece(compose::BARS, {2, BAND_TOP, 4, BAND_H}, {left, core.y, core.x - left, core.h}, 0, 1);
        b.piece(compose::BARS, {6, BAND_TOP, 308, BAND_H}, core, 0, 1);
        b.piece(compose::BARS, {314, BAND_TOP, 4, BAND_H}, {core.x + core.w, core.y, WIDE_ - core.x - core.w, core.h}, 0, 1);
    }
    // on the left
    if (book) {
        // As high as the console's screen, but what is written keeps its shape: line by line, each where the page's own line has come to
        constexpr float TIMES = 1.277f, EDGE = 12, DOWN_ = HIGH_ / 240;
        b.piece(compose::UNDER_TOP, {EDGE, 0, 400 - 2 * EDGE, 240}, {0, 0, HALF, HIGH_}, 0, 1);
        struct Row {
            float top, bottom, line, x, w;
        };
        static constexpr Row ROWS[] = {{14, 40, 37.8f, 12, 206}, {44, 66, 62.4f, 12, 206}, {30, 71, 58, 218, 150}, {71, 92, 88.7f, 12, 376}, {94, 119, 114.4f, 12, 376}, {121, 171, 157, 12, 376}, {174, 197, 192.4f, 12, 376}, {200, 223, 218.7f, 12, 376}};
        for (const Row &r : ROWS) b.piece(compose::CARDS, {r.x, r.top, r.w, r.bottom - r.top}, {(r.x - EDGE) * TIMES, r.line * DOWN_ - (r.line - r.top) * TIMES, r.w * TIMES, (r.bottom - r.top) * TIMES}, 0, 1);
    }
    auto others = [&] { b.piece(compose::CARDS, {0, 0, 400, 240}, {0, 90, HALF, 288}, 0, 1); };
    const bool lit = s.shade && s.answers; // what a choice is about stays bright
    if (!book && !lit) others();
    // on the right
    const bool diaries = s.diaries && !s.window.w;
    if (diaries) {
        constexpr float TIMES = 1.5f, FIRST = 123, STEP = 106.5f;
        for (int i = 0; i < 3; i++) {
            const Box from = {0, 24 + 50 * float(i), 320, 50}, to = {HALF, FIRST + STEP * float(i) - 25 * TIMES, 320 * TIMES, 50 * TIMES};
            b.piece(compose::BOTTOM, from, to, 0, 1), b.spot({to.x, to.y - 12, to.w, to.h + 24}, from);
        }
    }
    const Box all = {0, 0, 320, help ? TEXT_TOP : buttons || low > BUTTONS_TOP ? BUTTONS_TOP - 1 : 240};
    if (!diaries) part(b, compose::BOTTOM, all, RIGHT_HALF);
    if (help) part(b, compose::BOTTOM, {6, TEXT_TOP, 308, BUTTONS_TOP - 1 - TEXT_TOP}, line);
    if (s.spare && !(s.slots & 4) && buttons) b.piece(compose::BOTTOM, {162, 213, 78, 27}, {WIDE_ - 16 - 78 * 1.42f - (help ? 110 : 160), help ? 382.0f : 500.0f, 78 * 1.42f, 27 * 1.42f}, 0, 1);
    auto action_bar = [&](bool works) {
        const float times = book ? 1.65f : BIG, w = 78 * times, middle = left + wide / 2;
        const bool two = (s.slots & 6) == 6;
        const float places[4] = {left + (book ? 6 : 14), middle - w - (two || !book ? 4 : -w / 2), middle + (two || !book ? 4 : -w / 2), WIDE_ - w - (book ? 6 : 14)};
        for (int i = 0; i < 4; i++)
            if (s.slots >> i & 1) button(b, i, places[i], times, works);
        for (int i = 0; i < 4; i++)
            if (s.slots >> i & 1) button_key(b, i, places[i], times);
    };
    if (buttons && !lit) action_bar(!s.shade);
    if (s.window.w) {
        const float end = std::min(low, buttons ? BUTTONS_TOP - 1 : 240.0f);
        const Box over = {s.window.x, s.window.y, s.window.w, end - s.window.y};
        if (s.shade) b.band({0, 0, WIDE_, HIGH_}, 0, 0, 0, 0, 0.5f);
        if (!book && lit) others();
        part(b, compose::BOTTOM, over, RIGHT_HALF), b.spot(RIGHT_HALF(over), over);
    }
    if (buttons && lit) action_bar(true);
    if (s.shade) return; // nothing else can be touched
    if (!diaries) b.spot(RIGHT_HALF(all), all);
}
} // namespace

Box touched(int i) {
    if (i == ZERO) return {150, 110, 20, 20};
    return {CORNERS[i].x - 14, CORNERS[i].y - 7, 28, 14};
}

void progress(Arrangement *to, float share) {
    Builder b{*to};
    constexpr float HIGH = 5;
    b.band({0, compose::HEIGHT - HIGH, compose::WIDTH, HIGH}, 0, 0.05f, 0.05f, 0.12f, 0.8f);
    b.band({0, compose::HEIGHT - HIGH, compose::WIDTH * std::clamp(share, 0.0f, 1.0f), HIGH}, 0, 1.0f, 0.79f, 0.24f, 1);
}

void arrange(Overlay overlay, const Sight &sight, const Player &player, Arrangement *to, float strength) {
    to->piece_count = to->spot_count = 0;
    Builder b{*to};
    if (overlay == TITLE) return title(sight, b);
    if (overlay == SHEET) return sheet(sight, player, b);
    b.piece(compose::TOP, {0, 0, 400, 240}, {0, 0, compose::WIDTH, compose::HEIGHT}, 0, 1); // all of the console's screen
    if (overlay == EXPLORING) exploring(sight, player, b);
    if (overlay == LENS_OPEN) lens(sight, player, b);
    if (overlay == ASKING) asking(sight, b);
    if (overlay == FIGHTING) fighting(sight, player, b);
    if (overlay == AIMING) aiming(sight, b);
    if (overlay == TOUCHING) touching(sight, player, b);
    if (overlay == PANEL) panel(sight, player, b);
    if (overlay == RESULTS) results(sight, b);
    for (int i = 1; i < to->piece_count && strength < 1; i++) to->pieces[i].alpha *= strength;
}

} // namespace hud
