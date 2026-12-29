#include "layout.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace layout {

const char *const SCENE_NAMES[SCENES] = {"other", "field", "cutscene", "menu", "backdrop", "battle", "dual"};
const char *const KIND_NAMES[KINDS] = {"inset", "top", "map", "controls", "large", "side", "classic"};

namespace {
constexpr float TOP_W = HEIGHT * 5.0f / 3, TOP_X = (WIDTH - TOP_W) / 2; // 907 of the 960 pixels
constexpr double MOVE = 0.16;                                          // seconds from one arrangement to another

float mix(float a, float b, float t) { return a + (b - a) * t; }

Rect corner(float share, bool bottom) { // the bottom screen at a share of the height
    float h = std::round(HEIGHT * share), w = std::round(h * 4 / 3);
    return {WIDTH - w - 8, bottom ? HEIGHT - h - 8 : 8, w, h};
}
} // namespace

bool View::operator==(const View &o) const {
    for (int s = 0; s < 2; s++) {
        const Rect &a = screen[s], &b = o.screen[s];
        if (a.x != b.x || a.y != b.y || a.w != b.w || a.h != b.h) return false;
    }
    return alpha == o.alpha && light == o.light;
}

// What Yo-kai Watch 2's bottom screen shows, by two textures that are always there and nowhere else
struct Pair {
    uint32_t a, b;
};
constexpr Pair PAD = {0x5325A30E, 0x5D13C3EC};    // behind all menus of the Yo-kai Pad. Its first page has 3D above
constexpr Pair MINIMAP = {0x2C6CE384, 0xFEB6DB66}; // every place's
constexpr Pair WINDOW = {0x63740802, 0x7D447076};  // a question and its answers, also in front of the map

static bool shows(const pica::SceneInfo &s, Pair p) {
    bool a = false, b = false;
    for (uint64_t t : s.bottom_textures) {
        uint32_t short_one = uint32_t(t ^ t >> 32);
        a |= short_one == p.a, b |= short_one == p.b;
    }
    return a && b;
}

Scene classify(const pica::SceneInfo &s) {
    if (shows(s, PAD)) return MENU;
    if (s.bottom_draws <= 1) return CUTSCENE; // nothing on the bottom screen
    if (s.top_3d_draws > 0) {
        // Numbers don't tell a battle from a map: 57 draws and 7 textures, then 4 and 3 for what it brought; a map
        // has up to 21 and 6. So whatever isn't known to be a map is large enough to be read and touched
        if (s.bottom_draws < 4) return CUTSCENE;
        return shows(s, MINIMAP) && !shows(s, WINDOW) ? FIELD : BATTLE;
    }
    if (s.top_draws <= 3 && s.bottom_draws >= 4) return BACKDROP;
    return s.bottom_draws >= 4 ? DUAL : OTHER;
}

View view_of(Kind kind) {
    View v;
    v.screen[0] = {TOP_X, 0, TOP_W, HEIGHT};
    switch (kind) {
    case INSET: v.screen[1] = corner(0.35f, true); break;
    case TOP_ONLY: break;
    case MAP: v.screen[1] = corner(0.32f, false), v.alpha = 0.92f; break;
    case CONTROLS: v.screen[1] = corner(0.56f, true), v.alpha = 0.94f; break;
    case LARGE: v.screen[1] = {(WIDTH - HEIGHT * 4.0f / 3) / 2, 0, HEIGHT * 4.0f / 3, HEIGHT}, v.light = 0.35f; break;
    case SIDE: v.screen[0] = {0, 128, 480, 288}, v.screen[1] = {480, 92, 480, 360}; break;
    default: v.screen[0] = {0, 80, 640, 384}, v.screen[1] = {640, 152, 320, 240}; break;
    }
    return v;
}

Kind Director::kind() const {
    if (large_) return LARGE;
    return away_ ? TOP_ONLY : kinds_[scene_];
}

void Director::go(double now) {
    View target = view_of(kind());
    if (target == target_) return;
    from_ = view(now), to_ = target_ = target, started_ = now;
    // a bottom screen that comes or goes fades where it is
    if (!from_.screen[1].w) from_.screen[1] = to_.screen[1], from_.alpha = 0;
    if (!to_.screen[1].w) to_.alpha = 0;
}

View Director::view(double now) {
    double t = started_ < 0 ? 1 : (now - started_) / MOVE;
    if (t >= 1 || t < 0) return to_;
    float k = float(t * t * (3 - 2 * t));
    View v = to_;
    bool leaves = !to_.screen[1].w;
    for (int s = 0; s < 2; s++) {
        const Rect &a = from_.screen[s], &b = s && leaves ? from_.screen[1] : to_.screen[s];
        v.screen[s] = {mix(a.x, b.x, k), mix(a.y, b.y, k), mix(a.w, b.w, k), mix(a.h, b.h, k)};
    }
    v.alpha = mix(from_.alpha, to_.alpha, k), v.light = mix(from_.light, to_.light, k);
    return v;
}

bool Director::follow(const pica::SceneInfo &scene, double now) {
    if (scene.serial == serial_) return false;
    serial_ = scene.serial;
    Scene s = classify(scene);
    if (s != candidate_) candidate_ = s, seen_ = 0, since_ = now;
    seen_++;
    if (s == scene_) return false;
    // A battle's bottom screen sometimes looks like something else for a moment, and between two scenes there
    // is often nothing at all. Two pictures a frame
    bool nothing = scene.top_draws <= 1 && scene.bottom_draws <= 1;
    double wait = nothing ? 3 : scene_ == BATTLE ? 1.5 : 0.15;
    if (seen_ < 4 || now - since_ < wait) return false;
    if (finger_ == GAME) return false; // not under the player's finger
    scene_ = s, large_ = away_ = false;
    go(now);
    return true;
}

Touch Director::touch(Finger f, double now) {
    if (!f.down) {
        finger_ = FREE;
        return {};
    }
    const Rect &r = target_.screen[1]; // where it is going, not on its way there
    if (finger_ == FREE) {
        Kind k = kind();
        bool small = k == MAP || k == INSET;
        if (!r.holds(f.x, f.y)) {
            finger_ = IGNORED;
            if (large_) large_ = false, go(now);
        } else if (small) {
            finger_ = IGNORED, large_ = true;
            go(now);
        } else finger_ = GAME;
    }
    if (finger_ != GAME || !r.w) return {};
    // the finger may slide off the picture: the game keeps it, at the edge
    int x = int((f.x - r.x) * 320 / r.w), y = int((f.y - r.y) * 240 / r.h);
    return {true, std::clamp(x, 0, 319), std::clamp(y, 0, 239)};
}

bool Director::flick(Flick f, double now) {
    switch (f) {
    case Flick::None: return false;
    case Flick::Down:
        large_ = kind() != LARGE, away_ = false; // where large is the scene's own, this can only do nothing
        break;
    case Flick::Up:
        away_ = kind() != TOP_ONLY, large_ = false;
        break;
    default: {
        int step = f == Flick::Right ? 1 : KINDS - 1;
        kinds_[scene_] = Kind((kinds_[scene_] + step) % KINDS);
        large_ = away_ = false;
        go(now);
        return true;
    }
    }
    go(now);
    return false;
}

std::string Director::choices() const {
    std::string s;
    for (int i = 0; i < SCENES; i++) s += std::string(SCENE_NAMES[i]) + "=" + KIND_NAMES[kinds_[i]] + "\n";
    return s;
}

void Director::choose(const std::string &lines) {
    std::istringstream in(lines);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        for (int i = 0; i < SCENES; i++)
            for (int k = 0; k < KINDS; k++)
                if (line == std::string(SCENE_NAMES[i]) + "=" + KIND_NAMES[k]) kinds_[i] = Kind(k);
    }
    to_ = target_ = view_of(kind()), started_ = -1;
}

} // namespace layout
