#include "layout.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>

namespace layout {

const char *const SCENE_NAMES[SCENES] = {"other", "field", "cutscene", "lens", "menu", "backdrop", "battle", "result", "question", "dual"};
const char *const SCREEN_NAMES[2] = {"top", "bottom"};

// The screen the game's buttons act on in each scene, which is also the one it starts with, but for battles
constexpr Screen ACTS_ON[SCENES] = {TOP, TOP, TOP, TOP, BOTTOM, BOTTOM, BOTTOM, TOP, TOP, BOTTOM}; // a question: over the scene, see overlay()

// What Yo-kai Watch 2's bottom screen shows, by two textures that are always there and nowhere else
struct Pair {
    uint32_t a, b;
};
constexpr Pair PAD = {0x5325A30E, 0x5D13C3EC};     // behind all menus of the Yo-kai Pad. Its first page has 3D above
constexpr Pair MINIMAP = {0x2C6CE384, 0xFEB6DB66}; // every place's
constexpr Pair WINDOW = {0x63740802, 0x7D447076};  // a question and its answers, also in front of the map

constexpr uint32_t WATCH = 0x171B7A65;             // the Yo-kai Watch, below while its lens is used

static bool shows(const pica::SceneInfo &s, uint32_t texture) {
    return std::any_of(s.bottom_textures.begin(), s.bottom_textures.end(), [=](uint64_t t) { return uint32_t(t ^ t >> 32) == texture; });
}
static bool shows(const pica::SceneInfo &s, Pair p) { return shows(s, p.a) && shows(s, p.b); }

Scene classify(const pica::SceneInfo &s) {
    if (shows(s, PAD)) return MENU;
    if (s.bottom_draws <= 1) return CUTSCENE; // nothing on the bottom screen
    if (shows(s, MINIMAP) && !shows(s, WINDOW.a)) return FIELD; // even with nothing above yet: the whole area's map comes there
    if (s.top_3d_draws > 0) {
        if (shows(s, WINDOW)) return QUESTION;
        if (shows(s, MINIMAP)) return FIELD;
        if (s.bottom_draws < 12 && shows(s, WINDOW.a)) return QUESTION; // no answers, but it has to be closed all the same
        if (shows(s, WATCH)) return LENS;
        // A battle has 57 draws below, and 35 or more in 3D above; what it brought, 4 to 10 and 6, with some 20 flat ones above
        if (s.bottom_draws < 12 && s.top_3d_draws < 15 && s.top_draws - s.top_3d_draws >= 15) return RESULT;
        return s.bottom_draws < 4 ? CUTSCENE : BATTLE;
    }
    if (s.top_draws <= 3 && s.bottom_draws >= 4) return BACKDROP;
    return s.bottom_draws >= 4 ? DUAL : OTHER;
}

View view_of(Screen screen) {
    // the top one all over, a little wider than it is on a 3DS (6 in 100); the bottom one as high as the console's screen
    if (screen == TOP) return {TOP, {0, 0, WIDTH, HEIGHT}};
    constexpr float W = HEIGHT * 4.0f / 3;
    return {BOTTOM, {(WIDTH - W) / 2, 0, W, HEIGHT}};
}

Director::Director() {
    std::copy(ACTS_ON, ACTS_ON + SCENES, home_);
    home_[BATTLE] = TOP; // with its orders over it, or the bottom screen while they aren't there: see home()
}

bool Director::follow(const pica::SceneInfo &scene, double now) {
    if (scene.serial == serial_) return false;
    serial_ = scene.serial, below_ = scene.bottom_draws;
    Scene s = classify(scene);
    if (scene_ == BATTLE && s == CUTSCENE && scene.bottom_draws >= 2) s = BATTLE; // an order that needs a finger may have little to it
    if (results_) s = RESULT; // seen for what it is, however many draws it has
    if (hud::is_menu(sight_.menu)) s = MENU; // the same: their textures change with the color the player has chosen for the Yo-kai Pad
    if (s != candidate_) candidate_ = s, seen_ = 0, since_ = now;
    seen_++;
    if (s == scene_) return false;
    // A battle's bottom screen sometimes looks like something else for a moment, and between two scenes there
    // is often nothing at all. Two pictures a frame
    bool nothing = scene.top_draws <= 1 && scene.bottom_draws <= 1;
    double wait = nothing ? 3 : scene_ == BATTLE && !results_ ? 1.5 : hud::is_menu(sight_.menu) ? 0.05 : 0.15; // a menu is known by where all of it is
    if (seen_ < 4 || now - since_ < wait) return false;
    if (finger_ == GAME) return false; // not under the player's finger
    scene_ = s;
    if (s == BATTLE) player_.pick = hud::SOULTIMATE, wheeled_ = false, battle_ = ORDERS, battle_next_ = battle_, /* they come, or see() finds out that they don't */ orders_since_ = now;
    // SELECT holds for the scene it was pressed in: for a battle, until it is over, whatever comes in between
    for (int i = 0; i < SCENES; i++)
        if (i != BATTLE || s == FIELD) chosen_[i] = 0;
    return true;
}

constexpr float ZOOMS[3] = {0.78f, 1.3f, 2.1f}; // all of the bottom screen's map; around the player; near them

void Director::see(const hud::Sight &sight, double now) {
    if (sight.ready && !sight_.ready) player_.pick = hud::SOULTIMATE; // FIGHT! has come: nothing else is asked for
    sight_ = sight, seen_once_ = true;
    auto next = sight.orders ? ORDERS : sight.aiming || (sight.poking && below_ <= 8) ? AIMING : sight.choosing || sight.charging ? TOUCHING : TASK;
    wheeled_ |= next != TASK || sight.task;
    const bool no_battle = !wheeled_ && sight.busy && !sight.results; // nothing to wait for: all of the bottom screen is for the player, as a machine to turn
    if (scene_ == RESULT ? results_ || sight.results : scene_ != BATTLE || wheeled_) whole_ = false;
    else whole_ |= sight.ask.there && sight.ask.beside.w > 0;
    if (next == battle_ || next != battle_next_) orders_since_ = now, battle_next_ = next;
    // Not for what comes between two of them, nor for a won battle's last moments. But what follows an order at once is its own, whatever it looks like:
    // whom it is for, a game for the finger, a list. The player waits for that
    // The frame of 42 vertices also comes over the wheel for half a second before the ring to aim with
    else if (now - orders_since_ > (given_ >= 0 && (next != TASK || sight.busy) ? 0.02 : next != TASK ? 0.1 : no_battle ? 0.15 : sight.begun ? (sight.bare ? 1.0 : 0.6) : sight.task ? (sight.cover == 42 ? 0.7 : 0.3) : 2.5)) {
        battle_ = next, waited_ = now - orders_since_;
        if (battle_ == ORDERS) given_ = -1; // it is done
        // an order that needs the bottom screen whole: it opens, even if the player preferred to watch the last time
        if (battle_ == TASK && chosen_[BATTLE] == TOP + 1) chosen_[BATTLE] = 0;
    }
    if (scene_ != BATTLE || (battle_ == ORDERS && sight.orders && now - given_ > 2)) given_ = -1; // nothing has come of it
    const bool results = sight.results && !hud::is_menu(sight.menu); // the Yo-kai Pad has the same six cards above
    if (results == results_) results_since_ = now;
    else if (now - results_since_ > 0.12) results_ = results;
    if (sight.talking) talked_ = now;
    talking_ = now - talked_ < 0.4; // from one line to the next the box may be gone for a moment
    if (overlay() == hud::NONE || (overlay() == hud::EXPLORING && (!sight.map || sight.shaded))) without_ = now;
    strength_ = float(std::clamp((now - without_) / 0.15, 0.0, 1.0));
    // the map's size goes there in a fifth of a second
    float share = 1 - std::exp(-float(std::clamp(now - eased_, 0.0, 0.1)) / 0.06f);
    eased_ = now;
    player_.zoom += (ZOOMS[zoom_] - player_.zoom) * share;
    // Away from a large one's gauge, from when it is there until the battle is over, whatever hides it meanwhile
    if (scene_ != BATTLE || !sight.boss) upright_ = -1;
    else if (upright_ < 0) upright_ = now;
    if (side_ != AUTO) player_.right = side_ == RIGHT;
    else if (upright_ >= 0 && now - upright_ > 0.1 && finger_ != GAME) player_.right = true;
    else if (scene_ == FIELD || scene_ == MENU || scene_ == RESULT) player_.right = false;
    if (sight.life) life_ = now;
    player_.raised = now - life_ < 2; // it may be hidden for a moment
    player_.gauge += ((sight.gauge ? 1.0f : 0.0f) - player_.gauge) * share;
    if (sight.gauge) player_.gauge_box = sight.gauge_box;
    player_.drift = float(std::fmod(now * 6.2, 128)); // as fast as the game has it
}

// Whether there is something to answer over what else is there: its window goes over the scene, never the whole of the bottom screen
bool Director::asked() const {
    if (whole_ && !sight_.ask.count && !sight_.ask.dialog) return false;
    return hud_ && seen_once_ && sight_.ask.there && scene_ != MENU && scene_ != BACKDROP && ((scene_ != BATTLE && scene_ != DUAL) || sight_.ask.count > 0 || sight_.ask.dialog) &&
           (scene_ == QUESTION || sight_.ask.count > 0 || !sight_.ask.loose);
}

Screen Director::home() const {
    if (((scene_ == BATTLE && home_[BATTLE] == TOP) || scene_ == DUAL) && asked()) return TOP;
    // out of a menu: what comes next is above, whatever it is. Not the whole bottom screen until that is known
    if (scene_ == MENU && hud_ && seen_once_ && !hud::is_menu(sight_.menu) && candidate_ != MENU) return TOP;
    if (scene_ == BATTLE && hud_ && seen_once_ && home_[BATTLE] == TOP) return TOP; // whatever is below comes over the fight: overlay()
    return scene_ == BATTLE ? BOTTOM : home_[scene_];
}

hud::Overlay Director::overlay() const {
    if (scene_ == MENU && hud_ && shown() == BOTTOM) return sight_.menu; // or none yet
    if (shown() == TOP && asked()) return hud::ASKING;
    if (!hud_ || !seen_once_ || shown() != TOP || talking_) return hud::NONE;
    if (whole_ && sight_.busy) return hud::PANEL;
    if (scene_ == BATTLE) return battle_ == ORDERS ? hud::FIGHTING : battle_ == AIMING ? hud::AIMING : battle_ == TOUCHING ? hud::TOUCHING : sight_.busy ? hud::PANEL : hud::NONE;
    return scene_ == FIELD ? hud::EXPLORING : scene_ == LENS ? hud::LENS_OPEN : scene_ == RESULT && results_ ? hud::RESULTS : hud::NONE;
}

View Director::view() const {
    View v = view_of(shown());
    v.overlay = overlay(), v.strength = hud::is_menu(v.overlay) ? 1 : strength_, v.player = player_;
    return v;
}

// (what a battle brought goes on with CIRCLE, and OK is what the bottom screen has for it)
bool Director::all_act() const { return shown() == ACTS_ON[scene_] || scene_ == QUESTION || scene_ == RESULT || overlay() == hud::ASKING || (scene_ == BATTLE && (overlay() != hud::NONE || (hud_ && battle_ == TASK && home_[BATTLE] == TOP))); }

bool Director::opens(const frontend::Input &game) const { return scene_ == FIELD && !talking_ && !asked() && !player_.raised /* Blasters has a move there */ && ((game.buttons & (frontend::BTN_X | frontend::BTN_START)) || game.touching); }

void Director::pick(int by) {
    int count = sight_.zero ? hud::ORDERS : int(hud::ZERO);
    player_.pick = (std::min(player_.pick, count - 1) + by + count) % count;
}

// to aim, and to change the watch, something else comes first: a way back alone
void Director::give(int order, double now) { given_ = order == hud::TARGET || order == hud::ZERO ? -1 : now; }

void Director::flip() {
    chosen_[scene_] = uint8_t(!shown() + 1);
    finger_ = finger_ == FREE ? FREE : IGNORED;
}

// ---- the lens ----

// as measured in the game: below 43 of 156 the stick does nothing, then each 15.4 more is a pixel a picture, to 7 of them
constexpr float STILL = 43, A_PIXEL = 15.4f, FASTEST = 7;
constexpr float PEN = 1.556f; // how many of the top screen's pixels the lens goes for each of the finger's on the bottom one

static float towards(double *at, double now, float seconds) { // how much of the way is done since `at`, when most takes that long
    float dt = float(std::clamp(now - *at, 0.0, 0.1));
    *at = now;
    return now > 0 ? 1 - std::exp(-dt / seconds) : 1;
}

void LensHand::stick(frontend::Input *in, double now) {
    float x = in->circle_x, y = in->circle_y, r = std::hypot(x, y);
    float t = std::clamp((r - 20) / 130, 0.0f, 1.0f), speed = FASTEST * t * std::sqrt(t); // finer near the middle
    float share = towards(&stick_at_, now, speed > 0 ? 0.06f : 0.03f);
    x_ += ((r > 0 ? speed * x / r : 0) - x_) * share, y_ += ((r > 0 ? speed * y / r : 0) - y_) * share;
    float now_ = std::hypot(x_, y_), push = now_ < 0.15f ? 0 : (STILL + A_PIXEL * now_) / now_;
    in->circle_x = int16_t(std::clamp(x_ * push, -156.0f, 156.0f)), in->circle_y = int16_t(std::clamp(y_ * push, -156.0f, 156.0f));
}

void LensHand::finger(frontend::Input *in, Finger f, double now) {
    if (!down_) down_ = true, from_ = f, pen_x_ = 160, pen_y_ = 120, told_x_ = 160, told_y_ = 120, finger_at_ = now;
    float share = towards(&finger_at_, now, 0.03f);
    pen_x_ += (160 + (f.x - from_.x) * 400 / WIDTH / PEN - pen_x_) * share, pen_y_ += (120 + (f.y - from_.y) * 240 / HEIGHT / PEN - pen_y_) * share;
    // a finger that rests isn't quite still: a pixel only changes once most of the next one is there
    if (std::fabs(pen_x_ - float(told_x_)) > 0.65f) told_x_ = int(std::lround(pen_x_));
    if (std::fabs(pen_y_ - float(told_y_)) > 0.65f) told_y_ = int(std::lround(pen_y_));
    in->touching = true;
    in->touch_x = uint16_t(std::clamp(told_x_, 1, 318)), in->touch_y = uint16_t(std::clamp(told_y_, 1, 238));
}

bool Director::act(frontend::Input *in, Finger f, double now) {
    using namespace frontend;
    Screen before = shown();
    uint32_t held = in->buttons, pressed = held & ~held_;
    held_ = held;
    if (pressed & BTN_SELECT) flip();

    in->touching = false;
    uint32_t by_finger = 0;
    bool lens = shown() == TOP && (scene_ == LENS || overlay() == hud::AIMING) && overlay() != hud::ASKING;
    if (!f.down) finger_ = FREE;
    else if (finger_ == LENS_FINGER && !lens) finger_ = IGNORED;
    else if (finger_ == FREE) { // what is it on?
        finger_ = IGNORED;
        const Rect whole = view_of(BOTTOM).place;
        if (shown() == BOTTOM && overlay() == hud::NONE) {
            if (whole.holds(f.x, f.y)) finger_ = GAME, spot_ = {{whole.x, whole.y, whole.w, whole.h}, {0, 0, 320, 240}};
        } else if (overlay() != hud::NONE) {
            hud::arrange(overlay(), sight_, player_, &places_);
            for (int i = 0; i < places_.spot_count && finger_ != GAME; i++) {
                const compose::Box &p = places_.spots[i].place;
                if (Rect{p.x, p.y, p.w, p.h}.holds(f.x, f.y)) finger_ = GAME, spot_ = places_.spots[i];
            }
            if (finger_ == GAME && spot_.zoom) zoom_ = (zoom_ + 1) % int(std::size(ZOOMS)), finger_ = IGNORED;
            if (finger_ == GAME && spot_.order >= 0) player_.pick = spot_.order, give(spot_.order, now);
        }
        // something is said, and the game waits: a finger anywhere goes on, as A does
        if (finger_ == IGNORED && scene_ == QUESTION && overlay() != hud::ASKING && shown() == TOP) finger_ = GAME, spot_ = {}, spot_.button = BTN_A;
        if (finger_ == IGNORED && lens) finger_ = LENS_FINGER;
    }
    if (finger_ == LENS_FINGER) hand_.finger(in, f, now);
    else hand_.lift();
    if (finger_ == GAME && spot_.button) by_finger = spot_.button;
    else if (finger_ == GAME) { // it may slide off: the game keeps it, at the edge
        const compose::Box &p = spot_.place, &t = spot_.touches;
        float x = t.x + (f.x - p.x) * t.w / p.w, y = t.y + (f.y - p.y) * t.h / p.h;
        in->touching = true;
        in->touch_x = uint16_t(std::clamp(x, t.x, t.x + t.w - 1)), in->touch_y = uint16_t(std::clamp(y, t.y, t.y + t.h - 1));
    }

    uint32_t allowed = all_act() ? ~uint32_t(BTN_SELECT) : 0;
    // The orders at the side: up and down pick one, CIRCLE gives it, and SQUARE is the Zero Button from anywhere. The game has them in the
    // corners and the middle of its own screen, so an order is given by touching it there. L and R turn the wheel meanwhile; a
    // finger that is down comes first
    bool orders = scene_ == BATTLE && battle_ == ORDERS && sight_.orders;
    // the stick that has led into a battle is still held as it begins: it only picks once it has been let go
    const float up = in->circle_y;
    const bool tilts = std::fabs(up) > (tilted_ ? 50 : 100) && std::fabs(up) > std::fabs(float(in->circle_x));
    if (!orders || overlay() != hud::FIGHTING) tilted_ = tilts;
    if (orders && overlay() == hud::FIGHTING) {
        if (pressed & BTN_UP || (tilts && !tilted_ && up > 0)) pick(-1);
        if (pressed & BTN_DOWN || (tilts && !tilted_ && up < 0)) pick(1);
        tilted_ = tilts;
        bool fight = sight_.ready && player_.pick == hud::SOULTIMATE; // FIGHT! is there: that is the button's own
        if (!fight && (pressed & BTN_A)) tapped_ = now, tapped_order_ = player_.pick, give(player_.pick, now);
        allowed &= ~uint32_t(BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT | (fight ? 0u : uint32_t(BTN_A)));
        in->circle_x = in->circle_y = 0;
    }
    if (orders && sight_.zero) {
        if (pressed & BTN_Y) tapped_ = now, tapped_order_ = hud::ZERO;
        allowed &= ~uint32_t(BTN_Y);
    }
    if (orders && tapped_ >= 0 && now - tapped_ < 0.12 && !in->touching && !by_finger) {
        const compose::Box at = hud::touched(tapped_order_);
        in->touching = true, in->touch_x = uint16_t(at.x + at.w / 2), in->touch_y = uint16_t(at.y + at.h / 2);
    } else tapped_ = -1;
    // exploring: left is another size of the map, right the lens, as SQUARE is. The game has nothing on them
    if (overlay() == hud::EXPLORING) {
        if (pressed & BTN_LEFT) zoom_ = (zoom_ + 1) % int(std::size(ZOOMS));
        if (held & BTN_RIGHT) held |= BTN_Y;
        allowed &= ~uint32_t(BTN_LEFT | BTN_RIGHT);
    }

    if (!allowed && scene_ == BATTLE) allowed = BTN_L | BTN_R | BTN_X; // turning the Yo-kai Wheel and speeding up are seen above as well
    stale_ = (stale_ | ~allowed) & held;
    in->buttons = (held & ~stale_) | by_finger;
    if (!all_act()) in->circle_x = in->circle_y = 0;
    if (lens && shown() == TOP) hand_.stick(in, now);
    return shown() != before;
}

void Director::choose(const std::string &lines) {
    std::istringstream in(lines);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        for (int i = 0; i < SCENES; i++)
            for (int k = 0; k < 2; k++)
                if (line == std::string(SCENE_NAMES[i]) + "=" + SCREEN_NAMES[k]) home_[i] = Screen(k);
        if (line == "hud=off") hud_ = false;
        if (line == "orders=left" || line == "orders=right") side_ = line == "orders=left" ? LEFT : RIGHT;
    }
}

} // namespace layout
