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

const char *const OVERLAY_NAMES[5] = {"none", "exploring", "fighting", "aiming", "results"};

// ---- which draw is which ----

// textures, as pica::SceneInfo has them
constexpr uint32_t MAP_SIGNS = 0x2C6CE384;   // the arrow, pins
constexpr uint32_t MAP_FRAME = 0xFEB6DB66;   // the frame and the icons around the map
constexpr uint32_t FRAME_VERTICES = 54;      // of the frame itself: 9 rectangles, all in one draw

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
constexpr Point ORDERS[4] = {{38.5f, 14.5f}, {284, 16.5f}, {40, 219.5f}, {278, 219.5f}}; // the names on them, as measured in French: Soultimate, Target, Purify, Item
// its top screen once it is won: the faces
constexpr Point CARDS[6] = {{18, 46}, {142, 26}, {266, 46}, {266, 142}, {142, 164}, {18, 142}};
// and before: under each one in front a name, a gauge and a soul, 122 pixels apart, down to its lower edge. They go up, off what
// comes below them now
constexpr float BAR_STEP = 122, BAR_TOP = 186, LIFT = 38;

Sight Tracker::sight() {
    std::lock_guard lk(lock_);
    return published_;
}

bool Tracker::wants(int screen) {
    if (!started_[screen]) now_[screen] = overlay_, started_[screen] = true;
    return true;
}

static bool near_to(float a, float b, float by = 2) { return std::fabs(a - b) <= by; }

Plan Tracker::battle(const Flat &f) {
    float w = f.x1 - f.x0, h = f.y1 - f.y0, x = (f.x0 + f.x1) / 2, y = (f.y0 + f.y1) / 2;
    // the watch's dial, in six parts around the middle, there or not
    bool dial = !corners_ && f.vertices == 48 && f.x0 > 50 && f.x1 < 270 && f.y0 > 10 && f.y1 < 230;
    dial_ += dial, below_ += !dial, frame_ |= !corners_ && f.vertices == 42 && w > 318 && h > 238;
    if (near_to(w, 95) && near_to(h, 120) && (near_to(f.x0, 0) || near_to(f.x1, 320)) && (near_to(f.y0, 1) || near_to(f.y0, 121))) corners_++;
    else if (corners_ >= 4 && w > 318 && h > 238) covered_ = true; // a menu over it all
    else if (near_to(f.x0, 0) && near_to(f.y0, 193) && near_to(f.x1, 74) && near_to(f.y1, 239)) back_ = true; // a way back: an order is being given
    else if (near_to(f.x0, 83) && near_to(f.y0, 193) && near_to(f.x1, 237) && near_to(f.y1, 239)) pin_ = true;
    else if (corners_ >= 4 && near_to(w, 88) && near_to(h, 111) && std::fabs(x - 160) > 100) building_.chosen = (y > 120 ? 2 : 0) + (x > 160 ? 1 : 0); // a line around it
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

Plan Tracker::draw(const Flat &f) {
    Plan plan;
    if (f.screen == 0) {
        float w = f.x1 - f.x0, h = f.y1 - f.y0;
        for (const Point &p : CARDS)
            if (f.vertices == 6 && near_to(w, 64, 1) && near_to(h, 64, 1) && near_to(f.x0, p.x) && near_to(f.y0, p.y)) cards_++;
        if (f.vertices <= 54 && f.x0 > 5 && f.x0 < 30 && w > 340 && h > 50 && h < 100 && f.y0 > 140 && f.y1 <= 241) talking_ = true; // 14,163 to 386,238, in three rectangles
        if (now_[0] == RESULTS) return results(f);
        if (now_[0] != FIGHTING && now_[0] != AIMING) return plan;
        // the three bars, and whatever else goes with them
        if (f.y0 < BAR_TOP || f.y0 >= 240 || w > 125 || h > 46) return plan; // they leave by the lower edge now and then
        for (int i = 0; i < 3; i++)
            if (near_to(f.x0, 22 + BAR_STEP * float(i)) && near_to(w, 105) && near_to(h, 9)) bars_ |= 1u << i;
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

bool Tracker::done(int screen) {
    started_[screen] = false;
    if (screen != 1) {
        std::lock_guard lk(lock_);
        published_.bars = bars_, bars_ = 0;
        published_.results = cards_ >= 5, cards_ = 0;
        published_.talking = talking_, talking_ = false;
        bool cards = now_[0] == RESULTS && apart_ && begun_;
        apart_ = now_[0] == RESULTS && !apart_, begun_ = false;
        return cards;
    }
    bool layer = now_[1] == EXPLORING && framed_;
    building_.layer = layer;
    building_.orders = corners_ == 4 && faces_ == 6 && !covered_ && !back_;
    building_.aiming = !corners_ && back_ && pin_, building_.poking = back_ && frame_ && below_ == 2 && dial_ <= 6;
    building_.task = covered_ || (back_ && !building_.aiming && !building_.poking), building_.begun = building_.task && !covered_, building_.bare = building_.begun && !corners_;
    if (building_.title[0] >= building_.title[1]) building_.title[0] = 60, building_.title[1] = 260;
    {
        std::lock_guard lk(lock_);
        building_.bars = published_.bars, building_.results = published_.results, building_.talking = published_.talking; // the other screen's
        published_ = building_;
    }
    building_ = {}, building_.title[0] = 320, building_.title[1] = 0;
    framed_ = covered_ = back_ = pin_ = frame_ = false, corners_ = faces_ = below_ = dial_ = 0;
    return layer;
}

// ---- where each goes ----

namespace {
// One look for all of it. What is taken from the game has a white line around it and a thin dark one outside, to be told from
// light and dark grounds alike; what has no ground of its own lies on the same dark glass; the console's buttons are of one size, above on
// the left of what they press. Nothing comes closer to an edge than MARGIN
constexpr float MARGIN = 14, RING = 2.5f, RIM = 1.5f, STRENGTH = 0.94f, KEY = 26;
constexpr float RIGHT = compose::WIDTH - MARGIN, LOW = compose::HEIGHT - MARGIN + 2;
constexpr float GLASS[4] = {0.08f, 0.09f, 0.14f, 0.6f};

struct Builder {
    Arrangement &a;
    Piece *piece(compose::Source source, Box from, Box to, float radius = 0, float alpha = STRENGTH) {
        if (a.piece_count >= compose::PIECES) return &a.pieces[compose::PIECES - 1];
        Piece &p = a.pieces[a.piece_count++];
        p = {};
        p.source = source, p.from = from, p.to = to, p.radius = radius, p.alpha = alpha;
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
    void key_of(marks::Mark m, float x, float y, float r) { mark(m, x - r * 0.72f, y - r * 0.72f); } // for a disc
    Piece *band(Box to, float radius, float r, float g, float b, float alpha) {
        Piece *p = piece(compose::MARKS, marks::at(marks::PLAIN), to, radius, alpha);
        p->tint[0] = r, p->tint[1] = g, p->tint[2] = b;
        return p;
    }
    void glass(Box to, float radius) {
        band(to, radius, GLASS[0], GLASS[1], GLASS[2], GLASS[3]);
        framed(compose::MARKS, marks::nothing(), to, radius);
    }
    void spot(Box place, Box touches) {
        if (a.spot_count < int(std::size(a.spots))) a.spots[a.spot_count++] = {place, touches};
    }
    void key(Box place, uint32_t button) {
        if (a.spot_count < int(std::size(a.spots))) a.spots[a.spot_count++] = {place, {}, button};
    }
};

// Exploring. The radar, day or night, and the objective are the top screen's own already: above on the right, and along the
// lower edge when the player stands still
void exploring(const Sight &s, Builder b) {
    if (!s.map || s.shaded) return;
    // the map, with the place's name over it, on the left above the objective
    constexpr Box PANEL = {MARGIN, 286, 258, 184};
    constexpr float BAR = 28, EDGE = 4;
    const Box window = {PANEL.x + EDGE, PANEL.y + BAR, PANEL.w - 2 * EDGE, PANEL.h - BAR - EDGE};
    b.framed(compose::BOTTOM, {160, 27, 0.01f, 0.01f}, PANEL, 12); // the color of the frame there
    // around the player; while the whole area's is above, what is in the middle of this one
    float enlarged = s.area_open ? 1.0f : 1.3f, w = window.w / enlarged, h = window.h / enlarged;
    float x = std::clamp((s.area_open ? 160 : s.arrow[0]) - w / 2, 8.0f, 294 - w), y = std::clamp((s.area_open ? 115 : s.arrow[1]) - h / 2, 32.0f, 198 - h);
    b.piece(compose::BOTTOM, {x, y, w, h}, window, 8);
    float room = PANEL.w - 12, wide = std::max(s.title[1] - s.title[0] + 4, 20.0f), times = std::min(1.4f, room / wide);
    b.piece(compose::BOTTOM, {(s.title[0] + s.title[1] - wide) / 2, 2, wide, 16}, {PANEL.x + (PANEL.w - wide * times) / 2, PANEL.y + BAR / 2 - 8 * times + 1, wide * times, 16 * times}, 0, 1);
    // its two switches, on its right side: the names of places, and the whole area's map above
    const float side = window.x + window.w - 21;
    constexpr struct {
        float x, y, down;
    } SWITCHES[2] = {{307.5f, 47.5f, 55}, {307.5f, 183.5f, 92}};
    for (int i = 0; i < 2; i++) {
        if (!(i ? s.area : s.names)) continue;
        const auto &it = SWITCHES[i];
        b.disc({it.x - 11, it.y - 11, 22, 22}, side, window.y + it.down, 14);
        b.spot({side - 18, window.y + it.down - 18, 36, 36}, {it.x - 4, it.y - 4, 8, 8});
    }

    if (s.area_open) { // the whole area's map above: a finger slides it, and there is a way back
        constexpr float TIMES = 1.4f;
        const Box back = {PANEL.x + PANEL.w + 16, PANEL.y + PANEL.h - 32 * TIMES, 76 * TIMES, 32 * TIMES};
        b.framed(compose::BOTTOM, {3, 208, 76, 31}, back, 12);
        b.mark(marks::CROSS, back.x + 2, back.y + 2);
        b.spot(back, {14, 216, 50, 16}), b.spot({0, 0, compose::WIDTH, PANEL.y - 6}, {30, 44, 250, 120});
        return;
    }
    // the icons under the radar, whole discs again: under the screen's edge their last row goes on
    struct Bubble {
        Icon icon;
        float x, y;
        marks::Mark key;
    };
    constexpr float R = 38, APART = 86;
    static constexpr Bubble BUBBLES[] = {{RADAR, RIGHT - R - 2 * APART, 208, marks::PAD_UP}, {LENS, RIGHT - R - APART, 208, marks::SQUARE}, {PAD, RIGHT - R, 208, marks::TRIANGLE}, {BIKE, RIGHT - R, 208 + APART + 2, marks::PAD_DOWN}};
    for (const Bubble &u : BUBBLES) {
        if (!(s.icons >> u.icon & 1)) continue;
        const Dome &d = DOMES[u.icon];
        float r = u.icon == PAD ? 35.5f : d.r; // its name is wider than its dome: from 10 to 69 in French
        b.disc({d.x - r, d.y - r, 2 * r, 2 * r}, u.x, u.y, R, u.icon == PAD ? 4 : RING);
        b.spot({u.x - R, u.y - R, 2 * R, 2 * R}, {d.x - 12, d.y - 14, 24, 20});
    }
    // the console's buttons. L and R turn the camera; the names of the bottom screen's icons aren't covered
    for (const Bubble &u : BUBBLES)
        if (s.icons >> u.icon & 1) b.key_of(u.key, u.x, u.y, R);
    b.mark(marks::KEY_L, window.x + 18, window.y + 17), b.spot({window.x, window.y, 44, 35}, {2, 1, 26, 18});
    b.mark(marks::KEY_R, side, window.y + 17), b.spot({side - 23, window.y, 44, 35}, {292, 1, 26, 18});
    b.mark(marks::KEY_SELECT, window.x + 30, window.y + window.h - 15);
    b.spot({window.x, window.y + 38, window.w - 44, window.h - 38}, {}), b.a.spots[b.a.spot_count - 1].other = true;
}

// A battle. The names and gauges of the three in front are the top screen's own (Tracker lifts them)
void fighting(const Sight &s, Builder b) {
    if (!s.orders || !(s.bars || s.ready)) return; // the game takes the bars away for what isn't to be missed, and once it is won
    constexpr float ACROSS = 2.4f, DOWN = 544.0f / 240; // from the top screen's pixels to the console's
    constexpr float FACE = 28;                          // of a face on the wheel, without what is around it
    constexpr float ORDER = 33, ROW = LOW - ORDER;      // all that is along the lower edge has its middle there
    auto face = [&](int place, float x, float y, float r) {
        const Point &p = FACES[place];
        b.disc({p.x - FACE, p.y - FACE, 2 * FACE, 2 * FACE}, x, y, r)->turn = s.turn[place];
        b.spot({x - r, y - r, 2 * r, 2 * r}, {p.x - 10, p.y - 10, 20, 20});
    };
    // those behind, on glass between L and R, which turn the wheel. And glass for the two signs above
    constexpr float MIDDLE = 409, STEP = 82, BACK = 23, KEYS = 146, UP = MARGIN + 22;
    constexpr float FAST_X = RIGHT - 22 - 68, PAUSE_X = RIGHT - 22;
    b.glass({MIDDLE - 128, ROW - 29, 256, 58}, 29);
    b.band({MIDDLE - 104, ROW - 1, 208, 2}, 1, 0.9f, 0.9f, 0.96f, 0.35f);
    if (!s.ready) b.glass({FAST_X - 22, UP - 22, 44, 44}, 22);
    b.glass({PAUSE_X - 22, UP - 22, 44, 44}, 22);
    int halo = b.a.piece_count;
    b.band({}, 40, 1, 1, 0.85f, 0); // behind the order that is chosen: placed below
    for (int i = 0; i < 3; i++) face(3 + i, MIDDLE + STEP * float(i - 1), ROW, BACK);
    for (int i = 0; i < 3; i++) {
        const Point &p = SOULS[3 + i];
        b.piece(compose::BOTTOM, {p.x - 12, p.y - 12, 24, 24}, {MIDDLE + STEP * float(i - 1) - 35, ROW - 2, 24, 24}, 12);
    }
    // those in front, each before its name. A Unity, which the wheel shows as a link between two of a tribe, is a halo around both, of the link's color
    for (int i = 0; i < 3; i++) {
        if (!(s.bars >> i & 1)) continue;
        float x = (26 + BAR_STEP * float(i)) * ACROSS - 23, y = (226 - LIFT) * DOWN;
        int link = i > 0 && s.unity[i - 1] ? i - 1 : i < 2 && s.unity[i] ? i : -1;
        if (link >= 0) b.piece(compose::BOTTOM, {link ? 191.0f : 128.0f, 46, 1, 1}, {x - 33, y - 33, 66, 66}, 33);
        face(i, x, y, 25);
    }
    // the orders. One that can't be given now is dark, as the game has it
    constexpr float APART = 72;
    for (int i = 0; i < 4; i++) {
        bool fight = i == 0 && s.ready, chosen = s.chosen == i;
        Point p = fight ? Point{51, 35} : ORDERS[i];
        float r = fight ? 46.0f : 36.0f, x = RIGHT - ORDER - APART * float(3 - i);
        if (chosen) b.a.pieces[halo].to = {x - ORDER - 7, ROW - ORDER - 7, 2 * ORDER + 14, 2 * ORDER + 14}, b.a.pieces[halo].alpha = 0.6f;
        b.disc({p.x - r, p.y - r, 2 * r, 2 * r}, x, ROW, ORDER, chosen ? 4 : RING);
        b.spot({x - ORDER, ROW - ORDER, 2 * ORDER, 2 * ORDER}, {p.x - 14, p.y - 7, 28, 14});
    }
    // and the Zero Button before them, a little larger: Soultimate and Target become M Skill and Poke while it is on
    constexpr float ZERO_R = 36, ZERO_X = RIGHT - ORDER - 3 * APART - 76, ZERO_Y = LOW - ZERO_R;
    if (s.zero) b.disc({110, 70, 100, 100}, ZERO_X, ZERO_Y, ZERO_R), b.spot({ZERO_X - ZERO_R, ZERO_Y - ZERO_R, 2 * ZERO_R, 2 * ZERO_R}, ZERO);

    b.mark(marks::KEY_L, MIDDLE - KEYS, ROW), b.key({MIDDLE - KEYS - 22, ROW - 28, 39, 56}, frontend::BTN_L);
    b.mark(marks::KEY_R, MIDDLE + KEYS, ROW), b.key({MIDDLE + KEYS - 17, ROW - 28, 39, 56}, frontend::BTN_R);
    if (s.zero) b.key_of(marks::SQUARE, ZERO_X, ZERO_Y, ZERO_R);
    if (!s.ready) b.mark(marks::FAST, FAST_X + 1, UP, 27), b.key_of(marks::TRIANGLE, FAST_X, UP, 26), b.key({FAST_X - 32, 4, 62, 62}, frontend::BTN_X);
    b.mark(marks::PAUSE, PAUSE_X, UP, 32), b.mark(marks::KEY_START, PAUSE_X - 4, UP + 34), b.key({PAUSE_X - 32, 4, 62, 78}, frontend::BTN_START);
}

// Aiming at an enemy: the sight and whom it is on are the top screen's. The bottom one's two buttons, below the gauges. A finger
// anywhere else moves the sight (layout::LensHand)
void aiming(const Sight &s, Builder b) {
    if (!s.aiming && !s.poking) return;
    constexpr float TIMES = 1.25f, Y = LOW - 46 * TIMES;
    constexpr Box BACK = {262, Y, 74 * TIMES, 46 * TIMES}, PIN = {372, Y, 154 * TIMES, 46 * TIMES};
    b.framed(compose::BOTTOM, {0, 193, 74, 46}, BACK, 14), b.spot(BACK, {8, 200, 58, 32});
    if (s.aiming) b.framed(compose::BOTTOM, {83, 193, 154, 46}, PIN, 14), b.spot(PIN, {93, 200, 134, 32});
    b.mark(marks::CROSS, BACK.x + 3, BACK.y + 3);
}

// What a battle brought. The title above on the left and the sum below on the right stay where the top screen has them
void results(const Sight &s, Builder b) {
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
} // namespace

void arrange(Overlay overlay, const Sight &sight, Arrangement *to, float strength) {
    to->piece_count = to->spot_count = 0;
    Builder b{*to};
    b.piece(compose::TOP, {0, 0, 400, 240}, {0, 0, compose::WIDTH, compose::HEIGHT}, 0, 1); // all of the console's screen
    if (overlay == EXPLORING) exploring(sight, b);
    if (overlay == FIGHTING) fighting(sight, b);
    if (overlay == AIMING) aiming(sight, b);
    if (overlay == RESULTS) results(sight, b);
    for (int i = 1; i < to->piece_count && strength < 1; i++) to->pieces[i].alpha *= strength;
}

} // namespace hud
