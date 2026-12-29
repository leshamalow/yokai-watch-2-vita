#include "layout.h"

#include "frontend/frontend.h"

#include <algorithm>
#include <sstream>

namespace layout {

const char *const SCENE_NAMES[SCENES] = {"other", "field", "cutscene", "lens", "menu", "backdrop", "battle", "result", "question", "dual"};
const char *const SCREEN_NAMES[2] = {"top", "bottom"};

// The screen the game's buttons act on in each scene, which is also the one it starts with
constexpr Screen ACTS_ON[SCENES] = {TOP, TOP, TOP, TOP, BOTTOM, BOTTOM, BOTTOM, TOP, BOTTOM, BOTTOM};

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
    float w = screen == TOP ? HEIGHT * 5.0f / 3 : HEIGHT * 4.0f / 3; // as high as the console's screen
    return {screen, {(WIDTH - w) / 2, 0, w, HEIGHT}};
}

Director::Director() { std::copy(ACTS_ON, ACTS_ON + SCENES, home_); }

bool Director::follow(const pica::SceneInfo &scene, double now) {
    if (scene.serial == serial_) return false;
    serial_ = scene.serial;
    Scene s = classify(scene);
    if (scene_ == BATTLE && s == CUTSCENE && scene.bottom_draws >= 2) s = BATTLE; // an order that needs a finger may have little to it
    if (s != candidate_) candidate_ = s, seen_ = 0, since_ = now;
    seen_++;
    if (s == scene_) return false;
    // A battle's bottom screen sometimes looks like something else for a moment, and between two scenes there
    // is often nothing at all. Two pictures a frame
    bool nothing = scene.top_draws <= 1 && scene.bottom_draws <= 1;
    double wait = nothing ? 3 : scene_ == BATTLE ? 1.5 : 0.15;
    if (seen_ < 4 || now - since_ < wait) return false;
    if (finger_ == GAME) return false; // not under the player's finger
    scene_ = s;
    // SELECT holds for the scene it was pressed in: for a battle, until it is over, whatever comes in between
    for (int i = 0; i < SCENES; i++)
        if (i != BATTLE || s == FIELD) flipped_[i] = false;
    return true;
}

uint32_t Director::allowed() const {
    using namespace frontend;
    if (shown() == ACTS_ON[scene_]) return ~uint32_t(BTN_SELECT);
    return scene_ == BATTLE ? BTN_L | BTN_R | BTN_X : 0; // turning the Yo-kai Wheel and speeding up are seen above as well
}

uint32_t Director::buttons(uint32_t held) {
    uint32_t pressed = held & ~held_;
    held_ = held;
    if (pressed & frontend::BTN_SELECT) {
        flipped_[scene_] = !flipped_[scene_];
        if (finger_ == GAME) finger_ = IGNORED;
    }
    stale_ = (stale_ | ~allowed()) & held;
    return held & ~stale_;
}

bool Director::stick() const { return shown() == ACTS_ON[scene_]; }

Touch Director::touch(Finger f) {
    if (!f.down) {
        finger_ = FREE;
        return {};
    }
    const Rect r = view_of(BOTTOM).place;
    if (finger_ == FREE) finger_ = shown() == BOTTOM && r.holds(f.x, f.y) ? GAME : IGNORED;
    if (finger_ != GAME) return {};
    // the finger may slide off the picture: the game keeps it, at the edge
    int x = int((f.x - r.x) * 320 / r.w), y = int((f.y - r.y) * 240 / r.h);
    return {true, std::clamp(x, 0, 319), std::clamp(y, 0, 239)};
}

void Director::choose(const std::string &lines) {
    std::istringstream in(lines);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        for (int i = 0; i < SCENES; i++)
            for (int k = 0; k < 2; k++)
                if (line == std::string(SCENE_NAMES[i]) + "=" + SCREEN_NAMES[k]) home_[i] = Screen(k);
    }
}

} // namespace layout
