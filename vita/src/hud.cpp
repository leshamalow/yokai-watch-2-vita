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

const char *const OVERLAY_NAMES[OVERLAYS] = {"none", "exploring", "fighting", "aiming", "touching", "results", "lens"};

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
constexpr Point CORNERS[4] = {{38.5f, 14.5f}, {284, 16.5f}, {40, 219.5f}, {278, 219.5f}}; // the names on them, as measured in French: Soultimate, Target, Purify, Item
// its top screen once it is won: the faces
constexpr Point CARDS[6] = {{18, 46}, {142, 26}, {266, 46}, {266, 142}, {142, 164}, {18, 142}};
// and before: under each one in front a name, a gauge and a soul, 122 pixels apart, down to its lower edge. They go up, off what
// comes below them now
constexpr float BAR_STEP = 122, BAR_TOP = 186, LIFT = 22;
// what the player is to do is written along the top screen's lower edge, from pixel 211 on. That band is made thinner
constexpr float THIN = 0.8f;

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
    else if (corners_ >= 4 && near_to(w, 88) && near_to(h, 111) && std::fabs(x - 160) > 100) { // a line around it
        building_.chosen = (y > 120 ? 2 : 0) + (x > 160 ? 1 : 0);
        Plan plan;
        return plan.skip = now_[1] == FIGHTING, plan; // the player's own is shown
    } else if (f.vertices > 90 && !corners_ && near_to(f.x0, 48) && near_to(f.y0, 8) && near_to(f.x1, 272) && near_to(f.y1, 232)) round_ = true;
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

Plan Tracker::draw(const Flat &f) {
    Plan plan;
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
        if (f.vertices >= 96 && f.vertices <= 180 && near_to(w, 92, 1) && near_to(h, 92, 1)) above_.gauge = true, above_.gauge_box = {f.x0, f.y0, w, h}; // 96, and six for each part that is lit
        if (f.vertices == 24 && near_to(f.x0, 0) && near_to(f.x1, 400) && near_to(f.y0, 211) && near_to(f.y1, 243)) objective_ = true;
        if (objective_ && f.y0 > 209) return plan.high = THIN, plan.foot = 240, plan.skip = talked_, plan; // and what is written on it; never over what someone says
        if (now_[0] == RESULTS) return results(f);
        if (now_[0] != FIGHTING && now_[0] != AIMING && now_[0] != TOUCHING) return plan;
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

bool Tracker::done(int screen) {
    started_[screen] = false;
    if (screen != 1) {
        std::lock_guard lk(lock_);
        above_.results = cards_ >= 5, cards_ = 0;
        talked_ = above_.talking, objective_ = false;
        static_cast<Above &>(published_) = above_, above_ = {};
        bool cards = now_[0] == RESULTS && apart_ && begun_;
        apart_ = now_[0] == RESULTS && !apart_, begun_ = false;
        return cards;
    }
    bool layer = now_[1] == EXPLORING && framed_;
    building_.layer = layer;
    building_.orders = corners_ == 4 && faces_ == 6 && !covered_ && !back_;
    building_.aiming = !corners_ && back_ && pin_, building_.poking = back_ && frame_ && below_ == 2 && dial_ <= 6;
    building_.choosing = corners_ == 4 && faces_ == 6 && back_ && !covered_, building_.charging = round_ && !corners_;
    building_.task = covered_ || (back_ && !building_.aiming && !building_.poking), building_.begun = building_.task && !covered_, building_.bare = building_.begun && !corners_;
    if (building_.title[0] >= building_.title[1]) building_.title[0] = 60, building_.title[1] = 260;
    {
        std::lock_guard lk(lock_);
        static_cast<Above &>(building_) = published_; // the other screen's
        published_ = building_;
    }
    building_ = {}, building_.title[0] = 320, building_.title[1] = 0;
    framed_ = covered_ = back_ = pin_ = frame_ = round_ = false, corners_ = faces_ = below_ = dial_ = 0;
    return layer;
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
        a.spots[a.spot_count] = {place, touches};
        return &a.spots[a.spot_count++];
    }
    void key(Box place, uint32_t button) { spot(place, {})->button = button; }
};

// ---- exploring ----

// The radar, day or night, and the objective are the top screen's own already: above on the right, and along the lower edge
// when the player stands still
void exploring(const Sight &s, const Player &player, Builder b) {
    if (!s.map || s.shaded) return;
    // the map in the lower corner above the objective, the place's name over it between L and R, which turn the camera
    constexpr float BAR = 26, EDGE = 4;
    constexpr Box PANEL = {MARGIN, 334, 232, 150};
    constexpr Box WINDOW = {PANEL.x + EDGE, PANEL.y + BAR, PANEL.w - 2 * EDGE, PANEL.h - BAR - EDGE};
    b.framed(compose::BOTTOM, {160, 27, 0.01f, 0.01f}, PANEL, 12); // the color of the frame there
    // around the player, as large as they want it; while the whole area's is above, what is in the middle of this one
    float enlarged = s.area_open ? 1.0f : player.zoom, w = std::min(WINDOW.w / enlarged, 296.0f), h = std::min(WINDOW.h / enlarged, 164.0f);
    float x = std::clamp((s.area_open ? 160 : s.arrow[0]) - w / 2, 8.0f, std::max(8.0f, 296 - w)), y = std::clamp((s.area_open ? 115 : s.arrow[1]) - h / 2, 32.0f, std::max(32.0f, 197 - h));
    b.piece(compose::BOTTOM, {x, y, w, h}, WINDOW, 8);
    float room = PANEL.w - 2 * 32, wide = std::max(s.title[1] - s.title[0] + 4, 20.0f), times = std::min(1.2f, room / wide);
    b.piece(compose::BOTTOM, {(s.title[0] + s.title[1] - wide) / 2, 2, wide, 16}, {PANEL.x + (PANEL.w - wide * times) / 2, PANEL.y + BAR / 2 - 8 * times + 1, wide * times, 16 * times}, 0, 1);
    // its two switches, on its right side: the names of places, and the whole area's map above
    constexpr float SIDE = WINDOW.x + WINDOW.w - 17;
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

// ---- a battle ----

// The orders at the side, one below the other, each a pill cut out of the corner that has its name; the Zero Button below them
constexpr Box DOCK = {MARGIN, 92, 133, 44}; // the first
constexpr float DOCK_STEP = 49, ZERO_R = 27;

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
        const Box first = order_box(s, 0), last = order_box(s, count - 1), chosen = place(pick);
        b.band({first.x - 7, first.y - 7, DOCK.w + 14, last.y + last.h - first.y + 14}, 20, GLASS[0], GLASS[1], GLASS[2], 0.36f);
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
        if (s.zero) b.mark(marks::SQUARE, last.x - 2, last.y + 8);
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
    // the two in the upper corner: they go below a line of text
    constexpr float H = 32, FAST_W = 74, PAUSE_W = 84;
    const float up = MARGIN + player.drop;
    const Box fast = {RIGHT - FAST_W, up, FAST_W, H}, pause = {s.ready ? RIGHT - PAUSE_W : fast.x - 8 - PAUSE_W, up, PAUSE_W, H};
    if (!s.ready) {
        if (s.fast) b.band({fast.x - 4, fast.y - 4, fast.w + 8, fast.h + 8}, H / 2 + 4, 1, 0.55f, 0.2f, 0.9f);
        b.glass(fast, H / 2);
    }
    b.glass(pause, H / 2, 0.8f);
    const Dock dock(s, player);
    dock.ground(b);

    in_front(s, b, true);
    auto x_of = [&](int place) { return left + (all ? 13 : 5) + STEP * (float(all ? place : place - 3) + 0.5f) + (all ? place < 3 ? -4 : 4 : 0); };
    for (int i = all ? 0 : 3; i < 6; i++) face(s, b, i, x_of(i), row, R), b.spot({x_of(i) - 20, row - 20, 40, 40}, {FACES[i].x - 10, FACES[i].y - 10, 20, 20});
    for (int i = all ? 0 : 3; i < 6; i++) {
        const Point &p = SOULS[i];
        b.piece(compose::BOTTOM, {p.x - 11, p.y - 11, 22, 22}, {x_of(i) - 24, row + 1, 18, 18}, 9);
    }
    dock.orders(b);

    dock.keys(b);

    b.mark(marks::KEY_L, left - 17, row), b.key({left - 42, row - 26, 41, 50}, frontend::BTN_L);
    b.mark(marks::KEY_R, left + wide + 17, row), b.key({left + wide + 1, row - 26, 41, 50}, frontend::BTN_R);
    if (!s.ready) {
        b.mark(marks::TRIANGLE, fast.x + 17, up + H / 2), b.mark(marks::FAST, fast.x + 48, up + H / 2, 26);
        b.key({fast.x - 3, up - 10, fast.w + 6, H + 20}, frontend::BTN_X);
    }
    b.mark(marks::KEY_START, pause.x + 30, up + H / 2, 22), b.mark(marks::PAUSE, pause.x + pause.w - 17, up + H / 2, 24, 0.9f);
    b.key({pause.x - 3, up - 10, pause.w + 5, H + 20}, frontend::BTN_START);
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
void touching(const Sight &s, Builder b) {
    if (!s.choosing && !s.charging) return;
    constexpr float R = 158, X = MARGIN + R, Y = 16 + R; // down to where the first gauge begins
    float r = s.charging ? 113.0f : 119.0f;
    in_front(s, b);
    b.disc({160 - r, 120 - r, 2 * r, 2 * r}, X, Y, R, 4)->alpha = 1;
    constexpr float TIMES = 1.2f;
    constexpr Box BACK = {X + R - 34, Y + R - 46 * TIMES, 74 * TIMES, 46 * TIMES}, LABEL = {X + R - 46, 16, 86 * TIMES, 32 * TIMES};
    if (s.charging) b.framed(compose::BOTTOM, {231, 6, 86, 32}, LABEL, 12); // what to do
    b.framed(compose::BOTTOM, {0, 193, 74, 46}, BACK, 14), b.mark(marks::CROSS, BACK.x + 3, BACK.y + 3);
    b.spot(BACK, {8, 200, 58, 32});
    b.spot({X - R, Y - R, 2 * R, 2 * R}, {160 - r, 120 - r, 2 * r, 2 * r});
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
} // namespace

Box touched(int i) {
    if (i == ZERO) return {150, 110, 20, 20};
    return {CORNERS[i].x - 14, CORNERS[i].y - 7, 28, 14};
}

void arrange(Overlay overlay, const Sight &sight, const Player &player, Arrangement *to, float strength) {
    to->piece_count = to->spot_count = 0;
    Builder b{*to};
    b.piece(compose::TOP, {0, 0, 400, 240}, {0, 0, compose::WIDTH, compose::HEIGHT}, 0, 1); // all of the console's screen
    if (overlay == EXPLORING) exploring(sight, player, b);
    if (overlay == LENS_OPEN) lens(sight, player, b);
    if (overlay == FIGHTING) fighting(sight, player, b);
    if (overlay == AIMING) aiming(sight, b);
    if (overlay == TOUCHING) touching(sight, b);
    if (overlay == RESULTS) results(sight, b);
    for (int i = 1; i < to->piece_count && strength < 1; i++) to->pieces[i].alpha *= strength;
}

} // namespace hud
