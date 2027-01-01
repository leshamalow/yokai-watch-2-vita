// Runs a game on a PC the way the Vita does (32-bit, paged guest memory, software rasterizer), with no
// window, to look into what goes wrong on the console. Build and run it with run_headless.bat.
//   headless <dump> <data folder> <seconds> [gpu=on|verify] [compare=<s>] [check=<draws>] [slow=<n>] [profile=<s>] [draws=<s>] [<second>:<button bits in hex> ...]
// gpu: draw with vita/src/gxm on Direct3D, or with both renderers and compare
// (compare: from second s on); check: random draws first.
// <second>:w<degrees>,<length> holds the stick that way (0: right, 90: up). compare=fog, compare=stencil, slowfog=<n>: from the
// first fog on. scenes: lists what layout.h goes by. sources=<folder>: see gxm::prepare_listed.
// boot: from the title into the first game by itself. detail=2: the top screen at twice the size. giveup=<n>: seconds for each goal; reach=<n>: how near is there; +<second>:draws: as draws=. roam=<second>: walks around by itself from then on, its way depending on seed=<n>, first
// to each goal=<x>,<z> given
// search: after the last goal, A here and around it until the game shows something else than the map; +<second>:...
// then counts from there, and battle+<second>:<buttons> from the battle that follows. sweep: from there on, the stick takes the Yo-kai Lens to what is hidden.
// +<second>:w<degrees>,<length>[,<how far, of 156>] is the stick, after the last goal.
// <second>:t<x>,<y>,<length> is a finger on the Vita's screen, 960 by 544.
// Presses last 0.3 s, 0.12 for a direction. slow: the game's own code is held up n ms for each ms or two it runs, to get the
// timing of a slow processor, while the clocks and the drawing keep their pace. profile: from second s on,
// notes where each guest thread is, 500 times a second, in <data folder>\profile.txt (see profile.py).
// draws: at second s, lists the draws of 8 frames in <data folder>\draws<s> (numbers only, no pictures).
// SCRIPT=1 notes what the game's menu scripts ask, and BLASTERS=<s> plays Blasters alone: see them below.
// Says every 5 s whether the game still draws; when it stops, lists its threads and writes what they
// last did to <data folder>\recent.txt.
#include "game_module.h"
#include "languages.h"
#include "memory_paged.h"
#include "frontend/frontend.h"
#include "frontend/games.h"
#include "frontend/settings.h"
#include "dump.h"
#include "game_code.h"
#include "gxm/renderer.h"
#include "compose_pc.h"
#include "gxm/marks.h"
#include "layout.h"
#include "png.h"
#include "kernel/kernel.h"
#include "loader.h"
#include "log.h"
#include "memory.h"
#include "mods.h"
#include "perf_vita.h"
#include "platform.h"
#include "presses.h"
#include "video/internal.h"
#include "video/pica.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#include <mmsystem.h>

namespace backend {
extern const std::atomic<float> *camera; // backend_d3d11.cpp
}

namespace {
std::filesystem::path data;
std::string dump_path;
const auto started = std::chrono::steady_clock::now();
double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count(); }
struct Press {
    double at;
    uint32_t buttons;
    double angle = 0, walk = 0; // seconds of the stick, or 0
    double reach = 150;         // how far it is pushed
    double length() const { return buttons & 0xF0 ? 0.12 : 0.3; } // a menu takes a direction held longer for two
};
std::atomic<bool> compare_at_fog{false};
bool compare_at_stencil = false;
std::atomic<int> slow_at_fog{0};
int roam_from = 0;
std::atomic<int> heading{-1}; // of roam(), in eighths of a turn
std::atomic<uint32_t> roam_buttons{0};
std::vector<std::pair<double, double>> goals;
bool search = false, halt = false;
std::atomic<bool> stencil_seen{false}; 
int reach = 24, give_up = 40; // seconds on the way to a goal
std::vector<double> draws_after, draws_in_battle;
std::atomic<double> found{0}; // when search ended, or 0
std::vector<Press> presses, after, in_battle;
bool booting = false; // START, then A, until the player can walk, however slow this is
std::atomic<bool> explored{false}, in_menus{false};
std::vector<double> quads_at, quads_after, quads_in_battle, compose_at, compose_after, compose_in_battle;
std::atomic<double> battle{0}; // when the one the lens has led to began
struct Tap { // of a finger on the Vita's screen, through the arrangement of the screens (layout.h)
    double at;
    float x, y;
    double length;
};
std::vector<Tap> taps, taps_after, taps_in_battle;
bool list_scenes = false;
layout::Director director;
void note_part(const pica::gpu::Flat &f);
struct Told : hud::Tracker { // TELL=<signs>: every flat draw while those are shown ("results"), and what becomes of it, for a few pictures
    pica::gpu::Plan draw(const pica::gpu::Flat &f) override;
    pica::gpu::Picture done(int screen) override;
} tracker;
std::mutex director_lock;
std::atomic<uint32_t> picture[2]; // a hash of each screen's latest picture
std::atomic<int> lit[2];          // how many of its pixels in 100 aren't black
std::atomic<int> plain{0}, most_plain{0}; // how much of the top screen in 100 has no detail at all
std::atomic<long long> samples{0};
std::atomic<bool> audible{false};

pica::gpu::Mode gpu_mode = pica::gpu::Mode::Off;
int check_draws = 0, compare_from = 0;
std::vector<uint32_t> from_gpu[2]; // Verify: each screen's picture, to compare with the other renderer's
std::atomic<long long> screen_pixels{0}, screen_different{0};

void note_picture(int screen, const uint8_t *rgba, int width, int height) {
    int pixels = width * height;
    uint32_t h = 2166136261u;
    int n = 0;
    for (int i = 0; i < pixels * 4; i += 4) {
        uint32_t c = rgba[i] | rgba[i + 1] << 8 | rgba[i + 2] << 16;
        h = (h ^ c) * 16777619u, n += c != 0;
    }
    picture[screen] = h, lit[screen] = n * 100 / pixels;
    if (screen) return;
    // squares of 16 by 16 without any detail: nothing is drawn there, or next to nothing
    int blocks = 0, empty = 0;
    for (int y = 0; y + 16 <= height; y += 16)
        for (int x = 0; x + 16 <= width; x += 16) {
            int low[3] = {255, 255, 255}, high[3] = {0, 0, 0};
            for (int n = 0; n < 256; n++)
                for (int c = 0; c < 3; c++) {
                    int v = rgba[4 * ((y + n / 16) * width + x + n % 16) + c];
                    low[c] = std::min(low[c], v), high[c] = std::max(high[c], v);
                }
            blocks++, empty += high[0] - low[0] < 8 && high[1] - low[1] < 8 && high[2] - low[2] < 8;
        }
    plain = blocks ? empty * 100 / blocks : 0, most_plain = std::max(most_plain.load(), plain.load());
    static const bool every = std::getenv("EVERY_PICTURE"); // one line a picture: how plain it is, its middle's color, what draws it
    if (every && std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() > 38) {
        const uint8_t *m = rgba + 4 * (height / 2 * width + width / 4);
        pica::SceneInfo s = pica::scene_info();
        hud::Sight t = tracker.sight();
        LOG("picture %.2f: %d%% plain, %02x%02x%02x; top %d draws, %d 3D; bottom %d; map %d icons %x; %s", seconds(), plain.load(), m[0], m[1], m[2], s.top_draws, s.top_3d_draws, s.bottom_draws, t.map, t.icons,
            layout::SCENE_NAMES[director.scene()]);
    }
}

// <second>:compose, also after + and battle+: puts the console's picture together from the game's, measures it, and with
// pictures=<folder> writes it there, for the one who plays to look at
std::atomic<int> compose_wanted{0};
std::string pictures_folder;
languages::Menu language_menu(1); // with director_lock
backend::Image *latest_image[2], *cards_image;
} // namespace
namespace backend {
bool alive(const Image *i); // backend_d3d11.cpp
}
namespace {
void compose_now() {
    static backend::Image *sources[compose::SOURCES];
    sources[0] = latest_image[0], sources[1] = latest_image[1], sources[2] = marks::picture(), sources[3] = cards_image;
    for (int k = 0; k < pica::gpu::KEPT; k++) sources[compose::UNDER_TOP + k] = pica::gpu::kept(k);
    if (!sources[0] || !sources[1]) return;
    compose_wanted--;
    static hud::Arrangement a;
    hud::Sight sight = tracker.sight();
    layout::View v;
    {
        std::lock_guard lk(director_lock);
        v = director.view();
    }
    if (v.screen == layout::TOP || hud::is_menu(v.overlay)) hud::arrange(v.overlay, sight, v.player, &a, v.strength);
    else a.piece_count = 1, a.spot_count = 0, a.pieces[0] = {}, a.pieces[0].source = compose::BOTTOM, a.pieces[0].from = {0, 0, 320, 240}, a.pieces[0].to = {v.place.x, v.place.y, v.place.w, v.place.h};
    { // as frontend_vita.cpp has it
        static backend::Image *const picture = backend::create(backend::Kind::Target, languages::WINDOW.w, languages::WINDOW.h);
        languages::Menu now = languages::Menu(0);
        bool title;
        {
            std::lock_guard lk(director_lock);
            now = language_menu, title = director.overlay() == hud::TITLE;
        }
        if (now.look(title)) {
            int stride;
            uint32_t *p = backend::pixels(picture, &stride);
            now.draw({p, languages::WINDOW.w, languages::WINDOW.h, stride}), backend::written(picture);
            const languages::Place at = now.open() ? now.window() : languages::BUTTON;
            compose::Piece &one = a.pieces[a.piece_count++] = {};
            sources[one.source = compose::OWN] = picture, one.from = {0, 0, float(at.w), float(at.h)}, one.to = {float(at.x), float(at.y), float(at.w), float(at.h)};
        }
        LOG("language: %.1f s, %s", seconds(), now.open() ? "the menu" : now.look(title) ? "its button" : "nothing");
    }
    std::vector<uint32_t> rows, below(320 * 240);
    int draws = compose_pc(a, sources, &rows);
    LOG("compose: %.1f s, %s screen, signs %s: %d pieces in %d draws; map %d at %.0f %.0f, title %.0f-%.0f, icons %x; orders %d ready %d chosen %d bars %x; results %d ok %d", seconds(), layout::SCREEN_NAMES[v.screen],
        hud::OVERLAY_NAMES[v.overlay], a.piece_count, draws, sight.map, sight.arrow[0], sight.arrow[1], sight.title[0], sight.title[1], sight.icons, sight.orders, sight.ready, sight.chosen, sight.bars, sight.results, sight.ok);
    LOG("compose: faces turned %.0f %.0f %.0f, %.0f %.0f %.0f degrees", sight.turn[0] * 57.3, sight.turn[1] * 57.3, sight.turn[2] * 57.3, sight.turn[3] * 57.3, sight.turn[4] * 57.3, sight.turn[5] * 57.3);
    if (sight.layer && backend::width(sources[1]) == 320) { // how the icons' domes really are: the widest run of covered pixels in some rows
        backend::read(sources[1], below.data());
        for (int middle : {39, 112, 176, 240}) {
            std::string line;
            for (int y = 199; y < 240; y += 5) {
                int x0 = middle, x1 = middle;
                while (x0 > 0 && below[size_t(y) * 320 + x0 - 1] >> 24 > 127) x0--;
                while (x1 < 319 && below[size_t(y) * 320 + x1 + 1] >> 24 > 127) x1++;
                char n[40];
                std::snprintf(n, sizeof n, " %d:%d-%d", y, x0, x1), line += below[size_t(y) * 320 + middle] >> 24 > 127 ? n : "";
            }
            LOG("compose: icon at %d, rows%s", middle, line.c_str());
        }
    }
    if (v.overlay == hud::FIGHTING && backend::width(sources[1]) == 320) { // where the orders' names are: the brightest pixels of each corner
        backend::read(sources[1], below.data());
        for (int i = 0; i < 4; i++) {
            int left = i & 1 ? 226 : 2, top = i & 2 ? 190 : 4, most = 0, box[4] = {999, 999, -1, -1};
            auto light = [&](int x, int y) { uint32_t c = below[size_t(y) * 320 + x]; return int(std::min({c & 255, c >> 8 & 255, c >> 16 & 255})); };
            for (int y = top; y < top + 46; y++) for (int x = left; x < left + 92; x++) most = std::max(most, light(x, y));
            for (int y = top; y < top + 46; y++)
                for (int x = left; x < left + 92; x++)
                    if (light(x, y) > most * 9 / 10) box[0] = std::min(box[0], x), box[1] = std::min(box[1], y), box[2] = std::max(box[2], x), box[3] = std::max(box[3], y);
            LOG("compose: order %d, its name within %d,%d-%d,%d (light %d)", i, box[0], box[1], box[2], box[3], most);
        }
    }
    if (hud::is_menu(v.overlay)) { // what it was seen to have; the colors of its ground from top to bottom; how much of each layer there is, by rows of 24
        LOG("menu: %s, ground of %d, header %d, slots %x, band %d, spare %d, diaries %d, window %.0f,%.0f %.0f by %.0f, shade %d; %d spots; %d in 3D above", hud::OVERLAY_NAMES[v.overlay], sight.leads, sight.header_right, sight.slots, sight.band,
            sight.spare, sight.diaries, sight.window.x, sight.window.y, sight.window.w, sight.window.h, sight.shade, a.spot_count, pica::scene_info().top_3d_draws);
        for (int k : {int(compose::UNDER_TOP), int(compose::UNDER_BOTTOM), int(compose::STARS), int(compose::BARS), int(compose::CARDS), int(compose::BOTTOM)}) {
            if (!sources[k]) continue;
            const int w = int(backend::width(sources[k])), h = int(backend::height(sources[k]));
            std::vector<uint32_t> p(size_t(w) * h);
            backend::read(sources[k], p.data());
            std::string line;
            const bool colors = k == compose::UNDER_TOP || k == compose::UNDER_BOTTOM;
            for (int row = 0; row < 240; row += colors ? 30 : 24) {
                char n[40];
                if (colors) {
                    uint32_t c = p[size_t(row * h / 240) * w + w / 2], e = p[size_t(row * h / 240) * w + 2];
                    std::snprintf(n, sizeof n, " %02x%02x%02x/%02x%02x%02x", c & 255, c >> 8 & 255, c >> 16 & 255, e & 255, e >> 8 & 255, e >> 16 & 255);
                } else {
                    double sum = 0;
                    for (int y = row * h / 240; y < (row + 24) * h / 240; y++)
                        for (int x = 0; x < w; x++) sum += p[size_t(y) * w + x] >> 24;
                    std::snprintf(n, sizeof n, " %.0f", sum / 2.55 / (double(w) * h / 10));
                }
                line += n;
            }
            static const char *const NAMES[] = {"top", "bottom", "marks", "left", "ground above", "ground below", "pattern", "bars"};
            LOG("menu: %s%s:%s", NAMES[k], colors ? ", colors" : ", covered %", line.c_str());
        }
    }
    if (hud::is_menu(v.overlay) && sources[3]) { // a model on the left has to cover what is behind it: how much is all there, how much only partly
        const int w = int(backend::width(sources[3])), h = int(backend::height(sources[3]));
        std::vector<uint32_t> p(size_t(w) * h);
        backend::read(sources[3], p.data());
        std::string line;
        for (int column = 0; column < 8; column++) {
            int whole = 0, part = 0;
            for (int y = h * 100 / 240; y < h * 200 / 240; y++)
                for (int x = column * w / 8; x < (column + 1) * w / 8; x++) (p[size_t(y) * w + x] >> 24 > 250 ? whole : part) += p[size_t(y) * w + x] >> 24 > 4;
            char n[32];
            std::snprintf(n, sizeof n, " %d/%d", whole * 100 / (w * h * 100 / 240 / 8), part * 100 / (w * h * 100 / 240 / 8)), line += n;
        }
        LOG("menu: left, rows 100 to 200, by columns of 50, %% all there/partly:%s", line.c_str());
    }
    if (hud::is_menu(v.overlay) && sight.slots && backend::width(sources[1]) == 320) { // where each button has the sign of its key: a white disc on its left
        backend::read(sources[1], below.data());
        for (int i = 0; i < 4; i++) {
            if (!(sight.slots >> i & 1)) continue;
            std::string line;
            for (int y = 212; y < 240; y += 3) {
                int best = 0, from = 0;
                for (int x = 80 * i + 3, run = 0; x < 80 * i + 34; x++) {
                    uint32_t c = below[size_t(y) * 320 + x];
                    run = std::min({c & 255, c >> 8 & 255, c >> 16 & 255}) > 235 ? run + 1 : 0;
                    if (run > best) best = run, from = x - run + 1 - 80 * i;
                }
                char n[32];
                std::snprintf(n, sizeof n, " %d:%d-%d", y - 208, from, from + best), line += n;
            }
            LOG("menu: button %d, white in rows%s", i, line.c_str());
        }
    }
    static int number = 0;
    if (!pictures_folder.empty()) write_png(pictures_folder + "/" + std::to_string(number++) + "-" + layout::SCENE_NAMES[director.scene()] + ".png", rows.data(), compose::WIDTH, compose::HEIGHT);
}

// FILM=<from>-<to>, in seconds: each picture the console would show then, as frontend_vita.cpp decides it, by how light its left and right
// halves are, how much of it is plain black or white, and how long the one before it stayed
void film(int screen) {
    static double from = -1, to = -1;
    static const bool wanted = [] { const char *f = std::getenv("FILM"); return f && std::sscanf(f, "%lf-%lf", &from, &to) == 2; }();
    if (!wanted || screen) return;
    static backend::Image *before = nullptr, *cards_before = nullptr;
    static layout::View view_before;
    static double last = 0;
    static layout::Waiting waiting;
    const double now = seconds();
    if (now < from || now > to) return;
    layout::View v;
    layout::Scene scene;
    const hud::Sight sight = tracker.sight();
    {
        std::lock_guard lk(director_lock);
        director.see(sight, now), v = director.view(), scene = director.scene(); // the view is of that, as on the console
    }
    const bool same = v.screen == view_before.screen && v.overlay == view_before.overlay;
    if (same && latest_image[0] == before && cards_image == cards_before) return;
    const bool layers[2] = {latest_image[0] && pica::gpu::is_layer(latest_image[0]), latest_image[1] && pica::gpu::is_layer(latest_image[1])};
    if (waiting.wait(v, sight, layers, cards_image, latest_image[0], now)) return;
    before = latest_image[0], cards_before = cards_image, view_before = v;
    static backend::Image *sources[compose::SOURCES];
    sources[0] = latest_image[0], sources[1] = latest_image[1], sources[2] = marks::picture(), sources[3] = cards_image;
    for (int k = 0; k < pica::gpu::KEPT; k++) sources[compose::UNDER_TOP + k] = pica::gpu::kept(k);
    if (!sources[0] || !sources[1]) return;
    static hud::Arrangement a;
    if (v.screen == layout::TOP || hud::is_menu(v.overlay)) hud::arrange(v.overlay, sight, v.player, &a, v.strength);
    else a.piece_count = 1, a.spot_count = 0, a.pieces[0] = {}, a.pieces[0].source = compose::BOTTOM, a.pieces[0].from = {0, 0, 320, 240}, a.pieces[0].to = {v.place.x, v.place.y, v.place.w, v.place.h};
    static std::vector<uint32_t> rows;
    compose_pc(a, sources, &rows);
    double light[2] = {};
    int black = 0, white = 0, all = 0;
    for (int y = 0; y < compose::HEIGHT; y += 4)
        for (int x = 0; x < compose::WIDTH; x += 4) {
            const uint32_t c = rows[size_t(y) * compose::WIDTH + x];
            const int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;
            light[x >= compose::WIDTH / 2] += (r + g + b) / 3.0, black += r + g + b < 24, white += r + g + b > 738, all++;
        }
    LOG("film: %.2f, %3.0f ms, %s scene, %s, signs %s: light %.0f and %.0f, %d%% black, %d%% white", now, (now - last) * 1000, layout::SCENE_NAMES[scene], layout::SCREEN_NAMES[v.screen], hud::OVERLAY_NAMES[v.overlay],
        light[0] * 2 / all, light[1] * 2 / all, black * 100 / all, white * 100 / all);
    last = now;
}

void shown(int screen, backend::Image *image) {
    if (!screen && pica::gpu::is_layer(image)) {
        cards_image = image;
        if (compose_wanted > 0 && hud::is_menu(tracker.sight().menu) && tracker.sight().composed) compose_now();
        film(screen);
        return;
    }
    latest_image[screen] = image;
    if (!screen && compose_wanted > 0) compose_now();
    film(screen);
    // BLIND: hardly any looking at the pictures, which is faster. But now and then: until then Direct3D keeps all it has been given
    if (static const bool blind = std::getenv("BLIND"); blind && perf_vita::frames[screen]++ % 16) return;
    auto &p = from_gpu[screen];
    p.resize(size_t(backend::width(image)) * backend::height(image));
    backend::read(image, p.data());
    if (gpu_mode == pica::gpu::Mode::Verify) return; // frontend::present comes next
    perf_vita::frames[screen]++;
    note_picture(screen, reinterpret_cast<uint8_t *>(p.data()), backend::width(image), backend::height(image));
}

pica::gpu::Plan Told::draw(const pica::gpu::Flat &f) {
    pica::gpu::Plan p = Tracker::draw(f);
    note_part(f);
    static const char *const tell = std::getenv("TELL");
    static int left = 400;
    static const double from = std::getenv("TELL_FROM") ? std::atof(std::getenv("TELL_FROM")) : 0; // and from which second on
    if (tell && left > 0 && seconds() >= from && (!std::strcmp(tell, hud::OVERLAY_NAMES[director.overlay()]) || !std::strcmp(tell, layout::SCENE_NAMES[director.scene()])))
        left--, LOG("told: screen %d, %u vertices, %.0f,%.0f-%.0f,%.0f%s%s; %.0f %.0f, high %.2f", f.screen, f.vertices, f.x0, f.y0, f.x1, f.y1, p.skip ? ", skipped" : "", p.layer ? ", as a layer" : "", p.dx, p.dy, p.high);
    return p;
}

// PARTS=<from>: from that second on, during battles: what each screen's flat draws are, whenever that is another set than any before
std::string parts[2];
bool fogged = false; // the bottom one, which has no scenery
void note_part(const pica::gpu::Flat &f) {
    static const double from = std::getenv("PARTS") ? std::atof(std::getenv("PARTS")) : 1e9;
    if (seconds() < from || (f.fog && !f.screen) || parts[f.screen].size() > 6000) return;
    fogged |= f.fog;
    char line[96];
    std::snprintf(line, sizeof line, " %u:%.0f,%.0f-%.0f,%.0f", f.vertices, f.x0, f.y0, f.x1, f.y1), parts[f.screen] += line;
}
pica::gpu::Picture Told::done(int screen) {
    const bool below = screen == 1;
    static std::map<std::string, int> known[2];
    std::string now;
    now.swap(parts[below]);
    pica::gpu::Picture p = Tracker::done(screen);
    if (now.empty() || (director.scene() != layout::BATTLE && (!below || director.scene() == layout::FIELD || director.scene() == layout::MENU))) return p;
    std::string kind; // places to 12 pixels: what moves a little is the same
    std::map<std::string, int> once;
    for (size_t at = 0; at < now.size();) {
        unsigned v = 0;
        float b[4] = {};
        std::sscanf(now.c_str() + at, " %u:%f,%f-%f,%f", &v, b, b + 1, b + 2, b + 3);
        char one[64];
        std::snprintf(one, sizeof one, "%u:%d,%d;", v, int((b[2] - b[0]) / 12), int((b[3] - b[1]) / 12)), once[one]++;
        at = now.find(' ', at + 1);
        if (at == std::string::npos) break;
    }
    for (auto &[k, n] : once) kind += k;
    if (known[below].size() < 400 && !known[below][kind]++) {
        hud::Sight s = sight();
        if (below && fogged) now = " (in fog)" + now;
        fogged = false;
        LOG("parts: %.2f s, %s, orders %d task %d begun %d bare %d aiming %d choosing %d charging %d poking %d covered-by %s:%s", seconds(), below ? "bottom" : "top", s.orders, s.task, s.begun, s.bare, s.aiming, s.choosing, s.charging, s.poking,
            hud::OVERLAY_NAMES[director.overlay()], now.c_str());
    }
    return p;
}

// <second>:quads, also after + and battle+: what both screens' flat draws are made of, for two frames, in
// <data folder>\quads<n>.txt: each rectangle's place in the screen's pixels and in its texture. No pictures
std::atomic<int> quads_wanted{0};
int quads_state = 0, quads_file = 0;
uint64_t quads_from = 0;
std::string quads;
void note_triangle(uint32_t, uint32_t height, const float *a, const float *b, const float *c) {
    using namespace pica;
    if (quads_state != 2 || (height != 320 && height != 400) || quads.size() > 4000000) return;
    if (!(regs[LIGHTING_OFF] & 1) || (regs[DEPTH_COLOR_MASK] & 1)) return; // solid
    static uint32_t last_height = 0;
    static const void *last_data = nullptr;
    static uint32_t last_first = ~0u;
    Texture t = load_texture(0);
    uint64_t h = (uint64_t(t.width) << 40) ^ (uint64_t(t.height) << 24) ^ t.format;
    for (uint32_t i = 0; t.data && i < std::min<uint32_t>(t.bytes, 256); i++) h = (h ^ t.data[i]) * 0x100000001b3ull;
    char line[256];
    uint32_t first = regs[INDEX_BUFFER] ^ regs[ATTR_LOADER] * 31 ^ regs[VERTEX_COUNT] * 77 ^ regs[VERTEX_OFFSET];
    if (height != last_height || t.data != last_data || first != last_first) {
        std::snprintf(line, sizeof line, "D %s f%llu tex %08x %ux%u fmt %u blend %08x alpha %x scissor %x %x-%x stage %08x %08x %08x n %u\n", height == 400 ? "top" : "bottom",
                      (unsigned long long)(scene_info().frames - quads_from), uint32_t(h ^ h >> 32), t.width, t.height, t.format, regs[COLOR_OP] >> 8 & 1 ? regs[BLEND_FUNC] : 0, regs[ALPHA_TEST],
                      regs[SCISSOR_MODE] & 3, regs[SCISSOR_MIN], regs[SCISSOR_MAX], regs[0x0C0], regs[0x0C1], regs[0x0C2], regs[VERTEX_COUNT]);
        quads += line, last_height = height, last_data = t.data, last_first = first;
    }
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f, wide = float(height);
    for (const float *v : {a, b, c}) {
        float w = v[POS + 3], x = (v[POS + 1] / w + 1) / 2 * wide, y = (1 - v[POS] / w) / 2 * 240, u = v[TEX0] * float(t.width), s = (1 - v[TEX0 + 1]) * float(t.height);
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y), u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, s), v1 = std::max(v1, s);
    }
    std::snprintf(line, sizeof line, "T %.1f %.1f %.1f %.1f uv %.0f %.0f %.0f %.0f c %.2f %.2f %.2f %.2f\n", x0, y0, x1, y1, u0, v0, u1, v1, a[COLOR], a[COLOR + 1], a[COLOR + 2], a[COLOR + 3]);
    quads += line;
}
void quads_step() { // once a picture, from the thread that watches
    if (quads_state == 0 && quads_wanted > 0) quads_wanted--, quads.clear(), pica::gpu::leave_shapes(), quads_from = pica::scene_info().frames, quads_state = 1;
    else if (quads_state == 1 && pica::scene_info().frames >= quads_from + 2) quads_from = pica::scene_info().frames, quads_state = 2;
    else if (quads_state == 2 && pica::scene_info().frames >= quads_from + 3) {
        quads_state = 0, pica::gpu::leave_shapes(false);
        std::ofstream(data / ("quads" + std::to_string(quads_file) + ".txt")) << quads;
        LOG("quads: %.1f s, written to quads%d.txt", seconds(), quads_file++);
    }
}

LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    auto *r = e->ExceptionRecord;
    std::fprintf(stderr, "crash %08lx at %p, access to %p\n", r->ExceptionCode, r->ExceptionAddress,
                 r->NumberParameters > 1 ? reinterpret_cast<void *>(r->ExceptionInformation[1]) : nullptr);
    std::fflush(stderr);
    std::_Exit(3);
}

// guest threads and the host threads they run on, as slow_down() needs them: added to, never removed
struct Host {
    std::atomic<kernel::Thread *> guest{nullptr};
    HANDLE handle = nullptr;
} hosts[64];
std::atomic<int> host_count{0};

// called from game_code::functions(), which every guest thread goes through to find its entry point
void register_host() {
    thread_local bool done = false;
    if (done) return;
    done = true;
    int i = host_count++;
    if (i >= 64) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &hosts[i].handle, 0, FALSE, DUPLICATE_SAME_ACCESS);
    hosts[i].guest = kernel::k().current;
}

void slow_down(int factor);

// CPU time of each guest thread since the last call, in ms per second or per frame: what the game costs
// besides drawing. The thread that waits for the GPU's interrupts (7 in these games) also draws
void report_cpu(double seconds, uint64_t frames) {
    static uint64_t before[64];
    std::string line;
    for (int i = 0; i < 64 && i < host_count; i++) {
        FILETIME a, b, k, u;
        if (!hosts[i].guest || !GetThreadTimes(hosts[i].handle, &a, &b, &k, &u)) continue;
        uint64_t now = (uint64_t(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (uint64_t(u.dwHighDateTime) << 32 | u.dwLowDateTime);
        double ms = double(now - before[i]) / 1e4;
        before[i] = now;
        char one[64];
        std::snprintf(one, sizeof one, " %d:%.0f", i + 1, ms);
        if (ms >= 1) line += one;
    }
    static int64_t raster = 0, vertices = 0, count = 0;
    int64_t r = pica::time_raster, v = pica::time_vertices, c = pica::vertex_count;
    pica::SceneInfo s = pica::scene_info();
    double f = double(frames ? frames : 1);
    LOG("  cpu ms in %.1f s by guest thread:%s", seconds, line.c_str());
    LOG("  a frame: raster %.1f ms, %.0f vertices in %.2f ms; top %d draws (%d 3D), bottom %d", double(r - raster) / 1e6 / f,
        double(c - count) / f, double(v - vertices) / 1e6 / f, s.top_draws, s.top_3d_draws, s.bottom_draws);
    raster = r, vertices = v, count = c;
    if (gpu_mode == pica::gpu::Mode::Off) return;
    pica::gpu::Report g = pica::gpu::take_report();
    if (g.gpu_draws) LOG("  gpu: %.1f draws a picture, %.1f let nothing through, %.1f in two steps, %.1f out of sight, %d by a stand-in, %d textures dropped, %.1f MB left", g.gpu_draws / f, g.covering / f, g.twice / f, g.unseen / f, g.stand_ins, g.dropped, double(backend::room_left()) / 1048576);
    if ((g.stencils || g.reasons & 4) && !stencil_seen.exchange(true)) {
        LOG("STENCIL from about %.1f s on", ::seconds());
        if (!halt) found = ::seconds(); // else it is when the player came to a halt
        if (compare_at_stencil) {
            gpu_mode = pica::gpu::Mode::Verify;
            pica::gpu::compare_from_now_on();
            LOG("comparing the two renderers from here on");
        }
    }
    if (g.foggy)
        if (int slow = slow_at_fog.exchange(0)) std::thread(slow_down, slow).detach(), LOG("fog: slow from here on");
    if (g.foggy && compare_at_fog.exchange(false)) {
        gpu_mode = pica::gpu::Mode::Verify;
        pica::gpu::compare_from_now_on();
        LOG("fog: comparing the two renderers from here on");
    }
    std::string why;
    for (int i = 0; const char *name = pica::gpu::reason_name(i); i++)
        if (g.reasons >> i & 1) why += std::string(" ") + name;
    LOG("  gpu: %d draws (%d with their vertices, %d with fog, %d with a stencil), %d left to the processor (%s ), %d left out, %d loads, %d readbacks, %d copies by itself, %d textures; a frame: textures %.2f + %.2f ms, copies %.2f ms, waits %.2f ms",
        g.gpu_draws, g.shapes, g.foggy, g.stencils, g.cpu_draws, why.c_str(), g.left_out, g.loads, g.readbacks, g.copied, g.textures, double(g.hash_us) / 1000 / f, double(g.texture_us) / 1000 / f,
        double(g.copy_us) / 1000 / f, double(g.wait_us) / 1000 / f);
    LOG("  plain: %d%% of the top screen, %d%% at most; camera at %.0f %.0f %.0f", plain.load(), most_plain.exchange(0), pica::gpu::eye[0].load(), pica::gpu::eye[1].load(), pica::gpu::eye[2].load());
    LOG("  vertices: %d of %d draws with those of earlier pictures, %d of them changed without notice", g.kept, g.shapes, g.stale_meshes);
    LOG("  textures read again: %.0f KB a frame, %d changed without notice; fills put off: %d, done: %d", double(g.checked_kb) / f, g.unannounced, g.fills, g.filled);
    if (gpu_mode == pica::gpu::Mode::Verify)
        LOG("  verify: %.3f%% of %lld target pixels differ, %.4f%% in patches, worst by %d; %.3f%% of %lld on the screens", 100.0 * double(g.different) / double(g.compared ? g.compared : 1),
            g.compared, 100.0 * double(g.patches) / double(g.compared ? g.compared : 1), g.worst, 100.0 * double(screen_different) / double(screen_pixels ? screen_pixels.load() : 1), screen_pixels.load());
    screen_pixels = screen_different = 0;
}

void profile(double from) {
    timeBeginPeriod(1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    while (seconds() < from) Sleep(10);
    uint64_t first = pica::scene_info().serial;
    std::vector<uint32_t> samples; // thread, address, thread, address...
    samples.reserve(8000000);
    double end = seconds() + 20;
    while (seconds() < end) {
        Sleep(2);
        for (int i = 0; i < 64 && i < host_count; i++) {
            if (!hosts[i].guest || SuspendThread(hosts[i].handle) == DWORD(-1)) continue;
            CONTEXT c{};
            c.ContextFlags = CONTEXT_CONTROL;
            BOOL got = GetThreadContext(hosts[i].handle, &c);
            ResumeThread(hosts[i].handle);
            if (got && samples.size() + 2 <= samples.capacity()) samples.push_back(uint32_t(i + 1)), samples.push_back(c.Eip);
        }
    }
    uint64_t frames = pica::scene_info().serial - first;
    if (std::FILE *f = std::fopen((data / "profile.txt").string().c_str(), "w")) {
        std::fprintf(f, "frames %llu seconds 20\n", (unsigned long long)frames);
        for (size_t i = 0; i < samples.size(); i += 2) std::fprintf(f, "%u %x\n", samples[i], samples[i + 1]);
        std::fclose(f);
    }
    LOG("profile written, %llu frames", (unsigned long long)frames);
}

// The guest thread that is running is suspended most of the time. It may be holding a lock: nothing here
// may take one meanwhile
void slow_down(int factor) {
    timeBeginPeriod(1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;;) {
        Sleep(1);
        kernel::Thread *t = kernel::k().current;
        HANDLE h = nullptr;
        for (Host &host : hosts)
            if (t && host.guest == t) h = host.handle; // the latest: an ended thread's address may be used again
        if (!h || SuspendThread(h) == DWORD(-1)) continue;
        Sleep(DWORD(factor));
        ResumeThread(h);
    }
}

// The Yo-kai Lens. Its glass is a small picture of its own, 72 pixels wide, with a projection moved to where the
// lens is; what is hidden is drawn with a stencil test, to be seen in the glass alone. So both places are known
std::atomic<bool> hidden_seen{false};
std::atomic<float> lens_at[2], hidden_at[2]; // up and to the right, -1 to 1
void watch_lens(uint32_t width, bool stencil, const float (*c)[4]) {
    // GPU_SLOW=<ms>: every picture takes the thread that draws that much longer, from the street on
    static const int behind = std::getenv("GPU_SLOW") ? std::atoi(std::getenv("GPU_SLOW")) : 0;
    static uint64_t late = 0;
    if (uint64_t now = pica::scene_info().frames; behind && explored && now != late) late = now, Sleep(DWORD(behind));
    if (c[3][2] != -1) return; // flat
    if (width == 72) {
        lens_at[0] = c[0][2] * 0.3f, lens_at[1] = c[1][2] * 0.3f; // it magnifies 3.33 times
        // LENS_TRACE: a line a picture, for its speed
        static const bool trace = std::getenv("LENS_TRACE");
        static uint64_t traced = 0;
        if (uint64_t now = pica::scene_info().frames; trace && now != traced) traced = now, LOG("glass %.3f %llu: %.4f %.4f", seconds(), (unsigned long long)now, lens_at[0].load(), lens_at[1].load());
        if (found > 0 && !hidden_seen.exchange(true)) LOG("lens: %.1f s, something is hidden here", seconds());
    } else if (width == 480 && stencil) {
        // LENS_SLOW=<ms>: as if this draw took that long, which it did on the console while the processor made it
        static const int slow = std::getenv("LENS_SLOW") ? std::atoi(std::getenv("LENS_SLOW")) : 0;
        static uint64_t frame = 0;
        if (uint64_t now = pica::scene_info().frames; slow && now != frame) frame = now, Sleep(slow);
        float eye[3];
        for (int i = 0; i < 3; i++) eye[i] = c[4 + i][0] * c[8][3] + c[4 + i][1] * c[9][3] + c[4 + i][2] * c[10][3] + c[4 + i][3];
        if (eye[2] < 0) hidden_at[0] = c[0][1] * eye[1] / -eye[2], hidden_at[1] = c[1][0] * eye[0] / -eye[2];
    }
}

// Moves the lens over what is hidden, if anything is, and keeps it there
std::atomic<float> stick[2], pen[2];
std::atomic<bool> pen_down{false};
bool sweeping = false;
void sweep() {
    double since = seconds(), said = 0, pressed = 0, moved = seconds();
    float last[2] = {};
    int message = 0;
    while (sweeping && (hidden_seen ? director.scene() != layout::FIELD : seconds() < since + 6)) {
        Sleep(30);
        // a message on the bottom screen: nothing goes on until it is closed. PRESS=<ms>: how long A is held for that
        bool open = false;
        for (uint64_t t : pica::scene_info().bottom_textures) open |= uint32_t(t ^ t >> 32) == 0x63740802;
        message = open ? message + 1 : 0;
        if (!hidden_seen) { // it may come before anything is seen
            if (message > 20 && seconds() > pressed + 1.5) LOG("lens: %.1f s, A for the first message", pressed = since = seconds()), roam_buttons = 1, Sleep(200), roam_buttons = 0;
            continue;
        }
        // LENS_QUADS: as :quads, every other second while the lens looks for it
        if (static double noted = 0; std::getenv("LENS_QUADS") && seconds() > noted + 2) noted = seconds(), quads_wanted++;
        if (lens_at[0] != last[0] || lens_at[1] != last[1]) last[0] = lens_at[0], last[1] = lens_at[1], moved = seconds();
        int below = pica::scene_info().bottom_draws;
        if (below >= 40) { // caught, and it fights
            LOG("lens: %.1f s, a battle", seconds());
            battle = seconds();
            break;
        }
        // or it has been caught, and talks on the top screen
        if ((message > 40 || seconds() > moved + 3) && seconds() > pressed + 2) {
            static const int length = std::getenv("PRESS") ? std::atoi(std::getenv("PRESS")) : 200;
            LOG("lens: %.1f s, A for the message %s, %d ms", pressed = seconds(), message ? "below" : "above", length);
            roam_buttons = 1, Sleep(length), roam_buttons = 0;
        }
        // its middle is somewhat above its feet, by how much depends on what it is
        float up = hidden_at[0] + 0.05f * float(int(seconds() / 3) % 6) - lens_at[0], right = hidden_at[1] - lens_at[1], far_ = std::hypot(up, right);
        if (static const bool by_stick = std::getenv("SWEEP_STICK"); by_stick) {
            float push = far_ < 0.02f ? 0 : std::clamp(far_ * 500, 50.0f, 150.0f);
            stick[0] = push * right / std::max(far_, 0.001f), stick[1] = push * up / std::max(far_, 0.001f);
        } else { // a finger that takes the lens along: a part of the way each time
            float x = pen[0] + right * 480 * 0.3f, y = pen[1] - up * 272 * 0.3f;
            if (!pen_down || x < 30 || x > 930 || y < 20 || y > 480) pen_down = false, Sleep(60), pen[0] = 480, pen[1] = 272, pen_down = true;
            else pen[0] = x, pen[1] = y;
        }
        if (seconds() > said + 2) said = seconds(), LOG("lens: %.1f s, at %.2f %.2f, what is hidden at %.2f %.2f", said, lens_at[0].load(), lens_at[1].load(), hidden_at[0].load(), hidden_at[1].load());
    }
    stick[0] = stick[1] = 0, pen_down = false;
}

// SHOPS: A every now and then on the way; what comes of it is recorded as by :quads, with A again up to four times, then left by B
void look_into() {
    static double last = 0;
    static const double apart = std::max(std::atof(std::getenv("SHOPS")), 1.6); // SHOPS=<s>: how often
    if (seconds() < last + apart || battle > 0) return;
    int before = heading;
    roam_buttons = 1, Sleep(150), roam_buttons = 0, Sleep(500);
    last = seconds();
    layout::Scene s = director.scene();
    if (s == layout::FIELD) return;
    heading = -1;
    for (int i = 0; i < 5; i++) {
        Sleep(1300);
        s = director.scene();
        LOG("shops: %.1f s, %s at %.0f %.0f, step %d", seconds(), layout::SCENE_NAMES[s], pica::gpu::eye[0].load(), pica::gpu::eye[2].load(), i);
        if (s == layout::FIELD || s == layout::LENS) break;
        if (s == layout::DUAL || s == layout::BACKDROP || s == layout::MENU) quads_wanted++, compose_wanted++, Sleep(900);
        if (battle > 0) return void(heading = -1); // it has come to that
        roam_buttons = 1, Sleep(150), roam_buttons = 0;
    }
    for (int i = 0; i < 14 && director.scene() != layout::FIELD; i++) roam_buttons = 2, Sleep(150), roam_buttons = 0, Sleep(500);
    heading = before, last = seconds() + 2;
}

// Walks by the camera's position: to each goal in turn, around the walls it runs into, then wherever it
// hasn't been yet
void roam(unsigned seed) {
    constexpr int SIDE = 512; // squares of 8 by 8, the game's (0, 0) in the middle
    static uint8_t wall[SIDE][SIDE], seen[SIDE][SIDE];
    static int16_t far_[SIDE][SIDE]; // steps to the goal
    while (seconds() < roam_from || (booting && !explored)) Sleep(50);
    if (booting) Sleep(1500);
    std::minstd_rand random(seed);
    auto square = [](float v) { return std::clamp(int(std::floor(v / 8)) + SIDE / 2, 1, SIDE - 2); };
    static const int DX[8] = {1, 1, 0, -1, -1, -1, 0, 1}, DZ[8] = {0, -1, -1, -1, 0, 1, 1, 1};
    float x = pica::gpu::eye[0], z = pica::gpu::eye[2];
    size_t next = 0;
    double goal[2] = {}, wandering = 0;
    bool wander = true;
    int still = 0;
    while (true) {
        Sleep(200);
        if (std::getenv("BATTLER") && battle > 0) { // that is the battler's
            heading = -1, roam_buttons = 0;
            continue;
        }
        float nx = pica::gpu::eye[0], nz = pica::gpu::eye[2];
        float moved = std::hypot(nx - x, nz - z);
        if (moved > 400) { // another place: not straight back through the door
            std::memset(wall, 0, sizeof wall);
            heading = -1, Sleep(1200), x = pica::gpu::eye[0], z = pica::gpu::eye[2];
            continue;
        }
        x = nx, z = nz;
        static int turn = 0;
        if (++turn % 3 == 0) LOG("way %.1f %.0f %.0f %.0f", seconds(), x, pica::gpu::eye[1].load(), z);
        if (plain >= 8) LOG("roam: %.1f s, %d%% plain at %.0f %.0f", seconds(), plain.load(), x, z);
        if (static const bool shops = std::getenv("SHOPS"); shops) look_into();
        int cx = square(x), cz = square(z), h = heading;
        for (int a = -2; a <= 2; a++)
            for (int b = -2; b <= 2; b++) seen[std::clamp(cz + a, 0, SIDE - 1)][std::clamp(cx + b, 0, SIDE - 1)] = 1;
        still = h >= 0 && moved < 1.5f ? still + 1 : 0;
        if (still >= 2) wall[cz + DZ[h]][cx + DX[h]] = 1; // the first time may be the way it turns
        roam_buttons = still > 12 && still & 1 ? 2 : 0; // someone is talking. B goes on, and doesn't start again
        if (still > 40) std::memset(wall, 0, sizeof wall), still = 0;
        bool there = std::hypot(goal[0] - x, goal[1] - z) < reach;
        if (wander && next < goals.size()) goal[0] = goals[next].first, goal[1] = goals[next].second, wander = false, next++, wandering = seconds();
        else if (there || seconds() - wandering > (wander ? 8 : give_up)) {
            LOG("roam: %.1f s, %s %.0f %.0f, at %.0f %.0f", seconds(), there ? "reached" : "gave up", goal[0], goal[1], x, z);
            // in another place altogether, on the other side of a door: to the door again
            static int again = 0;
            if (!there && !wander && next >= 2 && std::hypot(goal[0] - x, goal[1] - z) > 900 && again++ < 4) goals.insert(goals.begin() + long(next), {goals[next - 2], goals[next - 1]});
            if (next < goals.size()) goal[0] = goals[next].first, goal[1] = goals[next].second, next++;
            else if (halt) { // the player stands there, and + options begin
                heading = -1, found = seconds();
                return;
            } else if (search && !found) { // A here and all around, until the game shows something else
                double since = seconds();
                for (int i = 0; seconds() < since + 20 && !found; i++) {
                    heading = int(random() % 8), Sleep(i % 3 ? 250 : 500), heading = -1, Sleep(250);
                    roam_buttons = 1, Sleep(200), roam_buttons = 0, Sleep(900);
                    std::unique_lock lk(director_lock);
                    if (director.scene() != layout::FIELD) {
                        lk.unlock();
                        LOG("search: %.1f s, something else than the map at %.0f %.0f", seconds(), pica::gpu::eye[0].load(), pica::gpu::eye[2].load());
                        found = seconds();
                    }
                }
                if (found && sweeping) { // nothing there, or it got away: out again, and on
                    sweep();
                    if (pica::scene_info().bottom_draws >= 40) return;
                    for (int i = 0; i < 12 && director.scene() != layout::FIELD; i++) roam_buttons = 2, Sleep(200), roam_buttons = 0, Sleep(300);
                    LOG("search: %.1f s, on", seconds());
                    found = 0, hidden_seen = false;
                }
                if (found) return;
                wander = true, wandering = 0;
            } else { // the nearest of a few places it hasn't seen
                double best = 1e9;
                for (int i = 0; i < 40; i++) {
                    double gx = x + double(random() % 800) - 400, gz = z + double(random() % 800) - 400, d = std::hypot(gx - x, gz - z);
                    if (!seen[square(float(gz))][square(float(gx))] && d < best) best = d, goal[0] = gx, goal[1] = gz;
                }
                wander = true;
            }
            wandering = seconds();
        }
        // how far each square is from the goal, by what is known of the walls
        std::memset(far_, 0x7F, sizeof far_);
        std::vector<std::pair<int, int>> line{{square(float(goal[0])), square(float(goal[1]))}};
        far_[line[0].second][line[0].first] = 0;
        for (size_t i = 0; i < line.size() && far_[cz][cx] == 0x7F7F; i++)
            for (int d = 0; d < 8; d++) {
                int sx = line[i].first + DX[d], sz = line[i].second + DZ[d];
                if (sx < 1 || sz < 1 || sx > SIDE - 2 || sz > SIDE - 2 || wall[sz][sx] || far_[sz][sx] != 0x7F7F) continue;
                far_[sz][sx] = int16_t(far_[line[i].second][line[i].first] + 1), line.push_back({sx, sz});
            }
        int best = 0x7FFF, way = int(random() % 8);
        for (int d = 0; d < 8; d++) {
            int f = far_[cz + DZ[d]][cx + DX[d]] * 4 + (d & 1) + (d == h ? 0 : 1);
            if (!wall[cz + DZ[d]][cx + DX[d]] && f < best) best = f, way = d;
        }
        heading = way;
    }
}

void game_main() {
    open_dump(dump_path);
    const frontend::KnownDump *known = frontend::find_dump(dump().program_id());
    if (!known) fatal("not a game Clockwork knows");
    {
        const languages::Set there = languages::in_game([](uint64_t at, void *to, uint32_t size) { return dump().read_romfs(at, to, size) == size; }) & languages::of_console(known->region);
        std::string all;
        for (int i = 0; i < languages::COUNT; i++) all += there >> i & 1 ? std::string(" ") + languages::ALL[i].code : "";
        LOG("language: %s has%s", known->binary, all.c_str());
        std::lock_guard lk(director_lock);
        language_menu = languages::Menu(languages::within(there, language_menu.taken()), there);
    }
    mods::apply(dump(), known->game, dump().program_id());
    mem::init();
    static GameImage game = load_game();
    kernel::init(game);
    if (check_draws) {
        pica::gpu::Check good = pica::gpu::self_check(check_draws);
        if (!good.flat || !good.solid) LOG("the GPU renderer fails its self-check");
        if (!good.solid || std::getenv("NO_3D")) pica::gpu::leave_3d(); // NO_3D: to try that
        if (!good.shapes) LOG("and the vertex programs");
        if (!good.stencil || std::getenv("NO_STENCIL")) pica::gpu::leave_stencil(); // NO_STENCIL: as before it was drawn
        if (!good.shapes || std::getenv("NO_SHAPES")) pica::gpu::leave_shapes();
    }
    if (!std::getenv("FORGETS")) // FORGETS: as before, pictures are destroyed that the console may still show
        pica::gpu::still_shown = [](const backend::Image *i) { return i == latest_image[0] || i == latest_image[1] || i == cards_image; };
    pica::gpu::show_picture = shown, pica::gpu::new_draw = watch_lens, pica::gpu::new_triangle = note_triangle;
    if (!std::getenv("NO_HUD")) pica::gpu::observer = &tracker; // NO_HUD: whole screens only
    backend::camera = pica::gpu::eye;
    pica::gpu::start(gpu_mode);
    kernel::run(game);
}
} // namespace

namespace perf_vita {
std::atomic<int> vblanks{0}, frames[2];
}

namespace game_code {
bool linked() { return true; }
// GAME_FILE=<dll>: the game's code from a file of its own, as on the console, though this program has it too (vita/tests/run_module.bat makes it)
const GameModule &from_file() {
    static const GameModule game = [] {
        static const GameHost host = {GAME_MODULE_VERSION, recomp_svc, recomp_call_indirect, recomp_unhandled, recomp_coproc};
        GameModule found{};
        found.count = GAME_MODULE_HAS_ROOM;
        GameHandshake with = {&host, &found};
        const HMODULE file = LoadLibraryA(std::getenv("GAME_FILE"));
        auto start = file ? reinterpret_cast<int (*)(unsigned, const void *)>(reinterpret_cast<void *>(GetProcAddress(file, "module_start"))) : nullptr;
        if (!start || start(sizeof with, &with) != 0 || found.magic != GAME_MODULE_MAGIC || !found.functions) fatal("GAME_FILE: it doesn't load");
        LOG("game code: from a file of its own, for %s, made from %016llx, %u functions", found.binary, (unsigned long long)found.programs[0], found.count);
        mem::share_pages(found.page);
        return found;
    }();
    return game;
}
const bool apart = std::getenv("GAME_FILE");

// SCRIPT=1: what yw2_eur's menu scripts ask of the menu on screen (their instruction 2110), with the answer: how the
// wireless menus follow their session. Each line four times at most
constexpr uint32_t ASK_MENU = 0x001ba138, VALUE_OF = 0x00625698;
RecompFn ask_menu, value_of;
std::atomic<double> asked[4096]{}; // by number: when it was asked last
void note_script(Ctx *RECOMP_RESTRICT ctx) {
    const uint32_t answer = ctx->r[0], vm = ctx->r[1], args = ctx->r[2], count = ctx->r[3];
    std::string line;
    uint32_t number = 0;
    for (uint32_t i = 0; i < count && i < 8; i++) {
        Ctx with = *ctx;
        with.r[0] = args + 8 * i, with.r[1] = vm;
        value_of(&with);
        if (!i) number = with.r[0] & 4095;
        char text[16];
        std::snprintf(text, sizeof text, with.r[0] > 99999 && with.r[0] < 0xFFFF0000u ? " %08x" : " %d", with.r[0]);
        line += text;
    }
    const uint32_t menu = mem::read32(mem::read32(vm + 4) + 4), answers = mem::read32(mem::read32(menu) + 76);
    static std::set<uint32_t> known;
    if (known.insert(answers).second) LOG("script: %.2f s, the menu at %08x answers with %08x", seconds(), menu, answers);
    ask_menu(ctx);
    asked[answers == 0x004a0b30 ? 2580 : number] = seconds(); // that one is the menu of the Yo-kai
    char text[80];
    std::snprintf(text, sizeof text, " -> %d", int(mem::read32(answer + 4)));
    line += text;
    static std::map<std::string, int> seen; // by question: how often
    static std::string last;
    if (line != last && seen[line]++ < 4) LOG("script: %.2f s,%s", seconds(), line.c_str());
    last = line;
}
// two states of a Blasters mission, called for each picture while they last: a player is down, and the mission is over, whatever its end
constexpr uint32_t DOWN = 0x0047dd0c, OVER = 0x003d7f5c;
RecompFn down, over;
template <uint32_t WHICH> void note_end(Ctx *RECOMP_RESTRICT ctx) {
    static double last = -60;
    const uint32_t state = ctx->r[0], step = mem::read32(state + 4);
    (WHICH == DOWN ? down : over)(ctx);
    // it waits for a fade to black, which the way out through the gate begins: here as for a player who is down, with nothing said before
    if (WHICH == DOWN && step == 0 && std::getenv("ESCAPE")) mem::write32(state + 4, 1), mem::write32(state + 8, 0);
    if (step == 0 && seconds() > last + 20) LOG("blasters: %.1f s, %s", seconds(), WHICH == DOWN ? "the player is down" : "the mission ends");
    last = seconds();
}
// What becomes of a player comes as messages, also from themself alone: each has a function in a table, which gets the player's entry and the mission.
// The mission is over (00424f18) once every player has one of three marks: down, away through the gate, or another
constexpr uint32_t MESSAGES[] = {0x005df7a0, 0x005e0afc, 0x005e08d4, 0x005e04b8, 0x005e09c4, 0x005e0ecc, 0x005e073c, 0x005df7e4, 0x005dff30,
                                 0x005dfde4, 0x005e00d8, 0x005e0200, 0x005e07a4, 0x00427d90, 0x005df688, 0x005e0e98, 0x005e01bc, 0x005dfc94}; // from 00829510 on
constexpr int KINDS = int(std::size(MESSAGES));
std::atomic<uint32_t> mission{0};
RecompFn message[KINDS];
template <int I> void note_message(Ctx *RECOMP_RESTRICT ctx) {
    static int left = 2;
    if (left > 0) left--, LOG("message: %.2f s, %d: %08x %08x %08x", seconds(), I, ctx->r[0], ctx->r[1], ctx->r[2]);
    if (ctx->r[1] == ctx->r[2] + 7284) mission = ctx->r[2];
    message[I](ctx);
}
template <int... I> void note_messages(RecompEntry &f, std::integer_sequence<int, I...>) {
    ((MESSAGES[I] == f.addr ? (message[I] = f.fn, f.fn = note_message<I>, 0) : 0), ...);
}
const RecompEntry *watched(const RecompEntry *all, size_t count) {
    static std::vector<RecompEntry> copy(all, all + count);
    for (auto &f : copy)
        if (f.addr == VALUE_OF) value_of = f.fn;
        else if (f.addr == ASK_MENU) ask_menu = f.fn, f.fn = note_script;
        else if (f.addr == DOWN) down = f.fn, f.fn = note_end<DOWN>;
        else if (f.addr == OVER) over = f.fn, f.fn = note_end<OVER>;
        else note_messages(f, std::make_integer_sequence<int, KINDS>());
    return copy.data();
}
const RecompEntry *functions() {
    register_host();
    if (static const bool script = std::getenv("SCRIPT"); script && !apart) {
        static const RecompEntry *const with = watched(clockwork_linked_functions, *clockwork_linked_function_count);
        return with;
    }
    return apart ? from_file().functions : clockwork_linked_functions;
}
size_t function_count() { return apart ? from_file().count : *clockwork_linked_function_count; }
bool load_module(const std::string &, std::string *) { return false; }
} // namespace game_code

namespace platform {
std::filesystem::path data_dir() { return data; }
std::filesystem::path state_dir() { return data; }
std::filesystem::path game_dir(uint64_t program_id) {
    char id[17];
    std::snprintf(id, sizeof id, "%016llx", (unsigned long long)program_id);
    return data / "games" / id;
}
int instance_slot() { return 0; }
uint64_t console_id() { return 0x1234000123456789ull; }
} // namespace platform

namespace frontend {
Settings &settings() {
    static Settings s;
    return s;
}
void Settings::reset_controls() {}
void Settings::load() { language = std::getenv("LANGUAGE") ? std::atoi(std::getenv("LANGUAGE")) : 2; } // LANGUAGE=<the 3DS's number>. French, as on the console this was written for
// SPELLS=<how many seconds into a battle>: tells whom it has under a spell, and from then on puts the friends under one, for want of an enemy who does:
// that is what there is to purify. Those who fight are 1256 bytes each; two lists of three spells are at 976 and 1032, 16 bytes each and none
// where the 16 bits at 12 are 0 (0x0065F9E4 counts them)
void spells() {
    const double when = std::atof(std::getenv("SPELLS"));
    static uint32_t seen[12][2][3][4];
    uint32_t flags[12] = {};
    double cast = 0;
    for (;; Sleep(20)) {
        if (battle <= 0 || !explored || !tracker.sight().orders) continue;
        const uint32_t manager = mem::read32(mem::read32(0x00553af8));
        if (!manager) continue;
        const uint32_t units = mem::read32(manager) + 280;
        for (uint32_t u = 0; u < 12; u++) {
            const uint32_t at = units + u * 1256;
            if (const uint32_t f = mem::read32(at + 968); f != flags[u]) LOG("spells: %.2f s, %u: flags %08x, before %08x; +1248 %08x", seconds(), u, f, flags[u], mem::read32(at + 1248)), flags[u] = f;
            for (uint32_t l = 0; l < 2; l++)
                for (uint32_t i = 0; i < 3; i++) {
                    uint32_t now[4];
                    for (uint32_t k = 0; k < 4; k++) now[k] = mem::read32(at + 976 + l * 56 + i * 16 + k * 4);
                    if ((now[3] & 0xFFFF) != (seen[u][l][i][3] & 0xFFFF) || now[0] != seen[u][l][i][0]) LOG("spells: %.2f s, %u, list %u, %u: %08x %08x %08x %08x", seconds(), u, l, i, now[0], now[1], now[2], now[3]);
                    std::memcpy(seen[u][l][i], now, sizeof now);
                }
        }
        static const char *const like = std::getenv("SPELL"); // <offset>=<hex> or <offset>|<hex>, with commas: what to write into each friend, until the game takes it
        if (when > 0 && like && seconds() - battle > when && cast != battle) {
            if (tracker.sight().choosing) cast = battle, LOG("spells: %.2f s, that is it", seconds());
            for (uint32_t u = 0; u < 6; u++)
                for (const char *at = like; at; at = std::strchr(at, ',') ? std::strchr(at, ',') + 1 : nullptr) {
                    uint32_t offset, value;
                    char how;
                    if (std::sscanf(at, "%u%c%x", &offset, &how, &value) == 3) mem::write32(units + u * 1256 + offset, how == '|' ? mem::read32(units + u * 1256 + offset) | value : value);
                }
        }
    }
}
// BATTLER=<orders>: fights by itself, with a finger on the console's screen: "2" purifies, "0" is the Soultimate, "P" stops the game, "02" both in turn. "W" turns the wheel all the time, so
// that nobody comes to strike and the battle lasts, until a friend is inspirited: which is what there is to purify
void battler(double s, uint32_t *buttons, layout::Finger *finger) {
    static const char *const what = std::getenv("BATTLER");
    if (!what || (battle == 0 && director.scene() != layout::BATTLE)) return;
    if (battle == 0) battle = s, LOG("battler: %.1f s, a battle", s);
    const hud::Sight t = tracker.sight();
    if (static double asked = 0; director.overlay() == hud::ASKING) { // the game is stopped: on with it, by a finger on the first answer
        if (asked == 0) asked = s, compose_wanted++;
        static hud::Arrangement a;
        hud::arrange(hud::ASKING, t, {}, &a);
        if (s > asked + 4 && s < asked + 4.15 && a.spot_count) *finger = {true, a.spots[0].place.x + a.spots[0].place.w / 2, a.spots[0].place.y + a.spots[0].place.h / 2};
        if (s > asked + 6) asked = s;
        return;
    } else asked = 0;
    static double out = 0, results = 0; // once it is over: on, and to the next one
    if (director.scene() != layout::BATTLE) {
        // TOGGLE: SELECT over and over on what the battle has brought, before going on
        if (static const bool toggle = std::getenv("TOGGLE"); toggle && director.scene() == layout::RESULT && (results = results ? results : s, s - results < 12)) {
            out = s;
            if (s - results > 1.5) *buttons |= std::fmod(s - results, 0.8) < 0.15 ? frontend::BTN_SELECT : 0;
            return;
        }
        if (director.scene() != layout::FIELD) out = s, *buttons |= std::fmod(s, 1.2) < 0.2 ? frontend::BTN_A : 0;
        else if (s > out + 2) battle = 0, LOG("battler: %.1f s, over", s);
        return;
    }
    out = s;
    results = 0;
    static double barred = 0; // with the bars of those in front gone it is won, or lost
    if (t.bars || !t.orders) barred = s;
    if (s > barred + 3) *buttons |= std::fmod(s, 1) < 0.2 ? frontend::BTN_A : 0;
    enum { WAIT, READY, ORDERS, CHOOSING, CHARGING, ELSE };
    static int state = WAIT, turn = 0;
    static double since = 0;
    const int now = t.ready ? READY : t.orders ? ORDERS : t.choosing ? CHOOSING : t.charging || (t.busy && (state == CHOOSING || state == CHARGING)) ? CHARGING : ELSE;
    if (now != state) turn += state == ORDERS ? int((s - since) / 5) + 1 : 0, state = now, since = s;
    const double in = s - since;
    auto tap = [&](double at, double x, double y, double length = 0.15) { if (in >= at && in < at + length) *finger = {true, float(x), float(y)}; };
    if (state == READY && std::fmod(in, 1.5) < 0.2 && in > 1) *buttons |= frontend::BTN_A;
    if (state == ORDERS && in > 1) { // the wheel half around first, so that others are behind
        char order = what[size_t(turn + int(in / 5)) % std::strlen(what)];
        double phase = std::fmod(in, 5);
        if (order == 'W') {
            const double beat = std::fmod(in, 1.5);
            if (beat < 0.15 || (beat > 0.35 && beat < 0.5)) *buttons |= frontend::BTN_L;
            order = hud::PURIFY + '0', phase = beat > 0.6 ? 3.2 + (beat - 1.1) : 0;
        } else
        if (order == '2')
            for (int i = 0; i < 3; i++) if (phase >= 1.0 + 0.6 * i && phase < 1.15 + 0.6 * i) *buttons |= frontend::BTN_L;
        if (order == 'P') *buttons |= phase > 3.2 && phase < 3.4 ? frontend::BTN_START : 0; // it stops the game
        else if (phase > 3.2 && phase < 3.35) {
            static hud::Arrangement a;
            hud::arrange(hud::FIGHTING, t, director.view().player, &a);
            for (int i = 0; i < a.spot_count; i++)
                if (const compose::Box &p = a.spots[i].place; a.spots[i].order == order - '0') *finger = {true, p.x + p.w / 2, p.y + p.h / 2};
        }
    }
    if (state == CHOOSING) {
        static const float FACES[6][2] = {{86, 77}, {160, 34}, {234, 77}, {86, 163}, {160, 206}, {234, 163}};
        for (int i = 0; i < 6; i++) tap(0.6 + 0.9 * i, 172 + (FACES[i][0] - 160) * 1.328, 174 + (FACES[i][1] - 120) * 1.328);
        if (in > 6.5 && in < 6.7) *buttons |= frontend::BTN_B;
        if (in > 8) since = s;
    }
    if (state == CHARGING) { // round and round, at two distances, lifted now and then: to trace, to turn and to touch
        const double a = in * 9, r = 158 * (0.45 + 0.3 * std::sin(in * 1.7));
        if (in > 0.7 && std::fmod(in, 0.5) < 0.42) *finger = {true, float(172 + r * std::cos(a)), float(174 + r * std::sin(a))};
        if (in > 25 && std::fmod(in, 1) < 0.2) *buttons |= frontend::BTN_B;
    }
    if (state == ELSE && in > 6 && std::fmod(in, 2) < 0.2) *buttons |= frontend::BTN_B;
}
Input input() {
    Input in;
    double s = seconds();
    in.buttons |= roam_buttons;
    if (booting && !explored && s > 7 && std::fmod(s, 2) < 0.35) in.buttons |= in_menus ? 1 : 8;
    if (int h = heading; h >= 0) in.circle_x = int16_t(150 * std::cos(h * 0.7853982)), in.circle_y = int16_t(150 * std::sin(h * 0.7853982));
    if (stick[0] != 0 || stick[1] != 0) in.circle_x = int16_t(stick[0]), in.circle_y = int16_t(stick[1]);
    for (auto &p : after)
        if (double t = s - found - p.at; found > 0 && t >= 0) {
            if (p.walk > 0 && t < p.walk) in.circle_x = int16_t(p.reach * std::cos(p.angle / 57.2958)), in.circle_y = int16_t(p.reach * std::sin(p.angle / 57.2958));
            else if (p.walk == 0 && t < p.length()) in.buttons |= p.buttons;
        }
    for (auto &p : in_battle)
        if (double t = s - battle - p.at; battle > 0 && t >= 0) {
            if (p.walk > 0 && t < p.walk) in.circle_x = int16_t(p.reach * std::cos(p.angle / 57.2958)), in.circle_y = int16_t(p.reach * std::sin(p.angle / 57.2958));
            else if (p.walk == 0 && t < p.length()) in.buttons |= p.buttons;
        }
    for (auto &p : presses)
        if (p.walk > 0 && s >= p.at && s < p.at + p.walk) in.circle_x = int16_t(150 * std::cos(p.angle / 57.2958)), in.circle_y = int16_t(150 * std::sin(p.angle / 57.2958));
        else if (p.walk == 0 && s >= p.at && s < p.at + p.length()) in.buttons |= p.buttons;
    layout::Finger finger;
    if (pen_down) finger = {true, pen[0], pen[1]};
    for (auto &t : taps)
        if (s >= t.at && s < t.at + t.length) finger = {true, t.x, t.y};
    for (auto &t : taps_after)
        if (found > 0 && s >= found + t.at && s < found + t.at + t.length) finger = {true, t.x, t.y};
    for (auto &t : taps_in_battle)
        if (battle > 0 && s >= battle + t.at && s < battle + t.at + t.length) finger = {true, t.x, t.y};
    battler(s, &in.buttons, &finger);
    std::lock_guard lk(director_lock);
    if (director.scene() == layout::DUAL) in_menus = true;
    if (director.scene() == layout::FIELD) explored = true;
    static layout::View before;
    director.see(tracker.sight(), s);
    bool other = director.follow(pica::scene_info(), s);
    { // what is seen of a battle, each time it changes
        hud::Sight t = tracker.sight();
        uint32_t seen = t.orders | t.ready << 1 | t.choosing << 2 | t.charging << 3 | t.aiming << 4 | t.poking << 5 | t.task << 6 | t.message << 7 | t.banner << 8 | t.fast << 9 | t.zero << 10;
        static uint32_t last = 0;
        if (seen != last && director.scene() == layout::BATTLE)
            LOG("seen: %.2f s,%s%s%s%s%s%s%s%s%s%s", s, t.orders ? " orders" : "", t.ready ? " ready" : "", t.choosing ? " choosing" : "", t.charging ? " charging" : "", t.aiming ? " aiming" : "", t.poking ? " poking" : "",
                t.task ? " task" : "", t.message ? " message" : "", t.banner ? " banner" : "", t.fast ? " fast" : "");
        last = seen;
    }
    if (layout::View v = director.view(); other || v.screen != before.screen || v.overlay != before.overlay) {
        LOG("layout: %.1f s, %s scene, %s screen, signs: %s%s", s, layout::SCENE_NAMES[director.scene()], layout::SCREEN_NAMES[v.screen], hud::OVERLAY_NAMES[v.overlay],
            v.overlay == hud::ASKING ? (", " + std::to_string(tracker.sight().ask.count) + " answers").c_str() : "");
        before = v;
    }
    tracker.show(before.overlay);
    if (list_scenes) { // what tells the scenes apart: the draws, and which textures the bottom screen has
        pica::SceneInfo i = pica::scene_info();
        static std::string last;
        static uint64_t since = 0;
        char line[80];
        std::snprintf(line, sizeof line, "%d draws, %d 3D; bottom %d, %zu textures:", i.top_draws, i.top_3d_draws, i.bottom_draws, i.bottom_textures.size());
        std::string now = line;
        for (uint64_t x : i.bottom_textures) std::snprintf(line, sizeof line, " %08x", uint32_t(x ^ x >> 32)), now += line;
        if (now != last) last = now, since = i.serial;
        else if (since && i.serial > since + 20) since = 0, LOG("scene at %.1f s: %s", s, now.c_str());
    }
    if (uint32_t all = in.buttons | uint32_t(finger.down) << 31; language_menu.act(&in, &finger.down, finger.x, finger.y, director.overlay() == hud::TITLE)) LOG("language: %.1f s, %s is taken: the game would start again", s, languages::ALL[language_menu.taken()].code);
    else if (static bool was = false; was != language_menu.open()) was = !was, LOG("language: %.1f s, the menu %s, with %x", s, was ? "opens" : "closes", all);
    { // what the console would put on its screen: it must not have been destroyed meanwhile
        static bool lost[3] = {};
        const backend::Image *const now[3] = {latest_image[0], latest_image[1], cards_image};
        for (int i = 0; i < 3; i++)
            if (const bool gone = !backend::alive(now[i]); gone != lost[i]) lost[i] = gone, LOG("pictures: %.2f s, %s %s, in a %s scene with %s", s, i == 2 ? "the cards" : i ? "the bottom one" : "the top one", gone ? "DESTROYED while they may be shown" : "there again", layout::SCENE_NAMES[director.scene()], hud::OVERLAY_NAMES[director.overlay()]);
    }
    uint32_t held = in.buttons;
    if (director.act(&in, finger, s)) LOG("layout: %.1f s, SELECT or a finger, %s screen", s, layout::SCREEN_NAMES[director.shown()]);
    if (director.opens(in)) tracker.expect();
    static uint32_t kept_back = 0;
    if (uint32_t k = held & ~in.buttons & ~uint32_t(BTN_SELECT); k != kept_back)
        if (kept_back = k) LOG("layout: %.1f s, buttons %x are not for the game", s, k);
    static bool was_down = false;
    if (finger.down != was_down) {
        was_down = finger.down;
        if (finger.down) LOG("layout: %.1f s, finger at %.0f %.0f, %s screen: %s %d %d, buttons %x", s, finger.x, finger.y, layout::SCREEN_NAMES[director.shown()], in.touching ? "the game gets" : "not a touch", in.touch_x, in.touch_y, in.buttons);
    }
    static Presses presses;
    if (static const bool lose = std::getenv("LOSE_PRESSES"); !lose) presses.keep(in, pica::scene_info().frames, s); // LOSE_PRESSES: as before
    return in;
}
void present(int screen, const uint8_t *rgba, int width, int height) {
    perf_vita::frames[screen]++;
    note_picture(screen, rgba, width, height);
    auto &g = from_gpu[screen];
    if (g.size() != size_t(width) * height) return;
    auto *p = reinterpret_cast<const uint8_t *>(g.data());
    int bad = 0;
    for (int i = 0; i < width * height * 4; i += 4)
        bad += std::abs(p[i] - rgba[i]) > 12 || std::abs(p[i + 1] - rgba[i + 1]) > 12 || std::abs(p[i + 2] - rgba[i + 2]) > 12;
    screen_pixels += width * height, screen_different += bad;
    g.clear();
}
void present_gpu(int, SDL_GPUTexture *, int, int) {}
void play_audio(const int16_t *s, int frames) {
    samples += frames;
    for (int i = 0; i < 2 * frames; i++)
        if (s[i]) audible = true;
}
} // namespace frontend

// BLASTERS=<second>: from a save that stands where the wireless applications work, opens Blasters in the Yo-kai Pad (third of the lower
// row), chooses a map and a Yo-kai, plays alone, and leaves. ESCAPE=<s>: so many seconds into the mission it is won. Needs SCRIPT=1, and yw2_eur. Goes by what the game asks, and notes the
// state of its session (Pia's, through the pointer at SESSION) each time it changes
namespace blasters {
constexpr uint32_t SESSION = 0x0081518c;
bool lately(int number, double within = 0.25) { return game_code::asked[number] > seconds() - within; }
void press(uint32_t buttons, double after) {
    roam_buttons = buttons, Sleep(buttons & 0xF0 ? 120 : 250), roam_buttons = 0, Sleep(DWORD(after * 1000));
}
void watch() {
    uint32_t was = 1, error = 0, mine = 0;
    uint32_t mission = 0, marks = 0;
    double began = 0, after = -1;
    int mark = 1;
    if (const char *escape = std::getenv("ESCAPE")) std::sscanf(escape, "%lf:%d", &after, &mark);
    for (;; Sleep(3)) {
        if (const uint32_t m = game_code::mission; m != mission) mission = m, began = seconds(), marks = ~0u, LOG("blasters: %.1f s, the mission is at %08x", began, m);
        if (mission) {
            uint8_t *const at = mem::ptr(mission + 7284 + 1070);
            if (after > 0 && seconds() > began + after) at[mark] = 1, after = -1;
            if (const uint32_t now = uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16; now != marks) marks = now, LOG("blasters: %.1f s, the player's marks are %06x", seconds(), now);
        }
        auto at = [](uint32_t a) { return a >= 0x00100000 && a < 0x18000000 ? mem::read32(a) : 0; };
        const uint32_t session = mem::read32(SESSION), core = session ? at(session + 4) : 0, state = core ? at(core + 224) : 0;
        const uint32_t kind = state ? at(state) : 0, trouble = core ? at(core + 236) : 0;
        const uint32_t me = core ? at(core + 480) & 0xFFFF : 0;
        if (kind == was && trouble == error && me == mine) continue;
        was = kind, error = trouble, mine = me;
        LOG("session: %.2f s, state %08x (says %08x), I am player %u, last trouble %08x; %08x", seconds(), kind, kind ? mem::read32(kind + 12) : 0, me, trouble, core);
    }
}
void once() {
    for (auto &when : game_code::asked) when = 0;
    press(frontend::BTN_X, 2.2);
    for (uint32_t b : {frontend::BTN_DOWN, frontend::BTN_RIGHT, frontend::BTN_RIGHT}) press(b, 0.5);
    while (!game_code::asked[2001]) press(frontend::BTN_A, 1.8); // the host's network
    LOG("blasters: %.1f s, hosting", seconds());
    if (std::getenv("RECENT")) Sleep(300), log_cfg::save_recent((data / "recent.txt").string().c_str()); // the calls that made it
    enum { MAP, RULE, YOKAI, START };
    constexpr int OPENS[] = {3000, 3105, 2580};
    int row = MAP;
    auto settled = [] {
        for (double since = seconds(); seconds() < since + 0.9; Sleep(20)) if (!lately(3104)) since = seconds();
    };
    const int missions = std::getenv("MISSIONS") ? std::atoi(std::getenv("MISSIONS")) : 1;
    for (int want = missions ? MAP : START + 1; want <= START;) {
        if (want == RULE && !std::getenv("RULE")) want++; // RULE=1: with a rule too (none of the medals')
        settled();
        for (; row < want; row++) press(frontend::BTN_DOWN, 0.5);
        for (; row > want; row--) press(frontend::BTN_UP, 0.5);
        const double from = seconds();
        press(frontend::BTN_A, 1.2);
        int opened = -1;
        while (opened < 0 && seconds() < from + 4) { // the Yo-kai take two seconds to come
            for (int i = MAP; i < START; i++) if (game_code::asked[OPENS[i]] >= from) opened = i;
            if (want == START && game_code::asked[3111] >= from) break;
            Sleep(20);
        }
        LOG("blasters: %.1f s, wanted %d, opened %d", seconds(), want, opened);
        if (want == START && opened < 0) break;
        row = opened < 0 ? START : opened;
        while (!lately(3104)) press(opened == want ? frontend::BTN_A : frontend::BTN_B, 1.2);
        if (opened == want) want++;
    }
    // plays as many missions as MISSIONS says (one), walking about, or standing there (IDLE=1); then leaves, back to the street
    static const bool idle = std::getenv("IDLE");
    std::minstd_rand random(std::getenv("WAY") ? std::atoi(std::getenv("WAY")) : 7);
    for (int played = 1; played <= missions; played++) {
        const double asked = seconds();
        for (int i = 0; i < 20 && game_code::asked[2050] < asked - 5; i++) press(frontend::BTN_A, 1.0);
        LOG("blasters: %.1f s, mission %d %s", seconds(), played, game_code::asked[2050] >= asked - 5 ? "starts" : "doesn't start");
        const double began = seconds();
        Sleep(12000);
        while (game_code::asked[3120] < began) { // the lobby asks that when it opens again
            const bool playing = director.scene() == layout::FIELD || director.scene() == layout::BATTLE;
            heading = !idle && playing ? int(random() % 8) : -1;
            press(frontend::BTN_A, playing ? 0.9 : 1.4);
        }
        heading = -1;
        LOG("blasters: %.1f s, mission %d is over, back in the lobby", seconds(), played);
        settled();
        if (played == missions) break;
        for (int i = MAP; i < START; i++) press(frontend::BTN_DOWN, 0.5); // the same map and Yo-kai
    }
    press(frontend::BTN_B, 1.5); // leaves the party: sure? No is the answer it proposes
    press(frontend::BTN_LEFT, 0.5), press(frontend::BTN_A, 3);
    for (int i = 0; i < 12 && director.scene() != layout::FIELD; i++) press(frontend::BTN_B, 1.5);
    LOG("blasters: %.1f s, %s", seconds(), director.scene() == layout::FIELD ? "back in the street" : "it didn't leave");
}
void play() {
    Sleep(DWORD(std::atof(std::getenv("BLASTERS")) * 1000));
    std::thread(watch).detach();
    for (int left = std::getenv("ROUNDS") ? std::atoi(std::getenv("ROUNDS")) : 1; left > 0; left--) once(), Sleep(3000); // ROUNDS: how often from the street
}
} // namespace blasters

int main(int argc, char **argv) {
    if (argc < 4) return std::puts("headless <dump> <data folder> <seconds> [<second>:<buttons> ...]"), 2;
    dump_path = argv[1], data = argv[2];
    double limit = std::atof(argv[3]);
    int slow = 0, profile_from = 0;
    unsigned seed = 1;
    std::vector<int> draws_at;
    for (int i = 4; i < argc; i++) {
        if (std::sscanf(argv[i], "slow=%d", &slow) == 1 || std::sscanf(argv[i], "profile=%d", &profile_from) == 1) continue;
        if (int s; std::sscanf(argv[i], "draws=%d", &s) == 1) {
            draws_at.push_back(s);
            continue;
        }
        if (!std::strcmp(argv[i], "gpu=on") || !std::strcmp(argv[i], "gpu=verify")) {
            gpu_mode = argv[i][4] == 'o' ? pica::gpu::Mode::On : pica::gpu::Mode::Verify;
            continue;
        }
        if (std::sscanf(argv[i], "check=%d", &check_draws) == 1 || std::sscanf(argv[i], "compare=%d", &compare_from) == 1) continue;
        if (std::sscanf(argv[i], "giveup=%d", &give_up) == 1 || std::sscanf(argv[i], "reach=%d", &reach) == 1) continue;
        if (double at; std::strstr(argv[i], ":draws") && std::sscanf(argv[i], "+%lf:", &at) == 1) {
            draws_after.push_back(at);
            continue;
        }
        if (double at; std::strstr(argv[i], ":draws") && std::sscanf(argv[i], "battle+%lf:", &at) == 1) {
            draws_in_battle.push_back(at);
            continue;
        }
        if (std::sscanf(argv[i], "roam=%d", &roam_from) == 1 || std::sscanf(argv[i], "seed=%u", &seed) == 1) continue;
        if (double gx, gz; std::sscanf(argv[i], "goal=%lf,%lf", &gx, &gz) == 2) {
            goals.push_back({gx, gz});
            continue;
        }
        if (int n; std::sscanf(argv[i], "slowfog=%d", &n) == 1) {
            slow_at_fog = n;
            continue;
        }
        if (!std::strncmp(argv[i], "sources=", 8)) { // the programs' sources, for the console to compile in advance
            static std::filesystem::path folder;
            folder = argv[i] + 8;
            std::filesystem::create_directories(folder);
            pica::gpu::new_program = [](const std::string &cg, bool vertex) {
                char name[40];
                std::snprintf(name, sizeof name, "%016llx%s", (unsigned long long)std::hash<std::string>()(cg) * 31 + cg.size(), vertex ? ".vp" : ".fp");
                std::ofstream(folder / name, std::ios::binary) << cg;
            };
            continue;
        }
        if (int n; std::sscanf(argv[i], "detail=%d", &n) == 1) {
            pica::gpu::set_detail(0, n % 10), pica::gpu::set_detail(1, n / 10); // 14: the top one's fourth, the bottom one's first
            continue;
        }
        if (!std::strcmp(argv[i], "boot")) {
            booting = true;
            continue;
        }
        if (!std::strcmp(argv[i], "sweep")) {
            sweeping = true;
            continue;
        }
        if (!std::strcmp(argv[i], "halt")) {
            halt = true;
            continue;
        }
        if (!std::strcmp(argv[i], "search")) {
            search = true;
            continue;
        }
        if (Tap t{0, 0, 0, 0.15}; std::sscanf(argv[i], "+%lf:t%f,%f,%lf", &t.at, &t.x, &t.y, &t.length) >= 3) {
            taps_after.push_back(t);
            continue;
        }
        if (double at; std::strstr(argv[i], ":compose")) {
            if (std::sscanf(argv[i], "battle+%lf:", &at) == 1) compose_in_battle.push_back(at);
            else if (std::sscanf(argv[i], "+%lf:", &at) == 1 && argv[i][0] == '+') compose_after.push_back(at);
            else compose_at.push_back(std::atof(argv[i]));
            continue;
        }
        if (!std::strncmp(argv[i], "pictures=", 9)) {
            pictures_folder = argv[i] + 9;
            std::filesystem::create_directories(pictures_folder);
            continue;
        }
        if (double at; std::strstr(argv[i], ":quads")) {
            if (std::sscanf(argv[i], "battle+%lf:", &at) == 1) quads_in_battle.push_back(at);
            else if (std::sscanf(argv[i], "+%lf:", &at) == 1 && argv[i][0] == '+') quads_after.push_back(at);
            else quads_at.push_back(std::atof(argv[i]));
            continue;
        }
        if (Tap t{0, 0, 0, 0.15}; std::sscanf(argv[i], "battle+%lf:t%f,%f,%lf", &t.at, &t.x, &t.y, &t.length) >= 3) {
            taps_in_battle.push_back(t);
            continue;
        }
        if (double at, angle, length, far_ = 150; argv[i][0] == '+' && std::sscanf(argv[i], "+%lf:w%lf,%lf,%lf", &at, &angle, &length, &far_) >= 3) {
            after.push_back({at, 0, angle, length, far_});
            continue;
        }
        if (double at, angle, length, far_ = 150; std::sscanf(argv[i], "battle+%lf:w%lf,%lf,%lf", &at, &angle, &length, &far_) >= 3) {
            in_battle.push_back({at, 0, angle, length, far_});
            continue;
        }
        if (double at; std::sscanf(argv[i], "battle+%lf:", &at) == 1) {
            in_battle.push_back({at, uint32_t(std::strtoul(std::strchr(argv[i], ':') + 1, nullptr, 16))});
            continue;
        }
        if (double at; argv[i][0] == '+' && std::sscanf(argv[i], "+%lf:", &at) == 1) {
            after.push_back({at, uint32_t(std::strtoul(std::strchr(argv[i], ':') + 1, nullptr, 16))});
            continue;
        }
        if (!std::strcmp(argv[i], "scenes")) {
            list_scenes = true;
            continue;
        }
        if (!std::strcmp(argv[i], "compare=stencil")) {
            compare_at_stencil = true;
            continue;
        }
        if (!std::strcmp(argv[i], "compare=fog")) {
            compare_at_fog = true;
            continue;
        }
        if (Tap t{0, 0, 0, 0.15}; std::sscanf(argv[i], "%lf:t%f,%f,%lf", &t.at, &t.x, &t.y, &t.length) >= 3) {
            taps.push_back(t);
            continue;
        }
        if (double at, angle, length; std::sscanf(argv[i], "%lf:w%lf,%lf", &at, &angle, &length) == 3) {
            presses.push_back({at, 0, angle, length});
            continue;
        }
        char *end;
        double at = std::strtod(argv[i], &end);
        presses.push_back({at, uint32_t(std::strtoul(end + 1, nullptr, 16))});
    }
    std::filesystem::create_directories(data);
    SetUnhandledExceptionFilter(on_crash);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); // whoever is at the PC comes first
    log_cfg::init();
    frontend::settings().load();
    std::thread(game_main).detach();
    if (slow) std::thread(slow_down, slow).detach();
    if (roam_from) std::thread(roam, seed).detach();
    if (std::getenv("SPELLS")) std::thread(frontend::spells).detach();
    if (std::getenv("BLASTERS")) std::thread(blasters::play).detach();
    if (profile_from) std::thread(profile, profile_from).detach();

    uint64_t serial = 0, reported = 0;
    double last_report = 0, last_drawn = 0;
    bool listed = false;
    while (seconds() < limit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(quads_state ? 4 : 100));
        double now = seconds();
        auto due = [&](std::vector<double> &at, double from, std::atomic<int> &wanted) {
            if (!at.empty() && now >= from + at.front()) at.erase(at.begin()), wanted++;
        };
        due(quads_at, 0, quads_wanted), due(compose_at, 0, compose_wanted);
        if (found > 0) due(quads_after, found, quads_wanted), due(compose_after, found, compose_wanted);
        if (battle > 0) due(quads_in_battle, battle, quads_wanted), due(compose_in_battle, battle, compose_wanted);
        quads_step();
        if (uint64_t s = pica::scene_info().serial; s != serial) serial = s, last_drawn = now, listed = false;
        if (static const char *const dance = std::getenv("DETAIL_DANCE"); dance) { // DETAIL_DANCE=<s>: another size for the pictures that often
            static double last = 0;
            static std::minstd_rand random(5);
            if (now > last + std::atof(dance)) last = now, pica::gpu::set_detail(0, int(random() % 5)), pica::gpu::set_detail(1, int(random() % 2));
        }
        if (compare_from && now >= compare_from) {
            gpu_mode = pica::gpu::Mode::Verify, compare_from = 0;
            pica::gpu::compare_from_now_on();
            LOG("comparing the two renderers from here on");
        }
        if (found > 0 && !draws_after.empty() && now >= found + draws_after.front()) draws_at.insert(draws_at.begin(), int(now)), draws_after.erase(draws_after.begin());
        if (battle > 0 && !draws_in_battle.empty() && now >= battle + draws_in_battle.front()) draws_at.insert(draws_at.begin(), int(now)), draws_in_battle.erase(draws_in_battle.begin());
        if (!draws_at.empty() && now >= draws_at.front()) {
            auto dir = data / ("draws" + std::to_string(draws_at.front()));
            std::filesystem::create_directories(dir);
            pica::request_draw_burst(dir.string(), 8);
            draws_at.erase(draws_at.begin());
        }
        if (now - last_report >= 5) {
            static uint64_t frames_before = 0;
            uint64_t frames = pica::scene_info().frames;
            LOG("%.1f real frames a second", double(frames - frames_before) / (now - last_report));
            frames_before = frames;
            LOG("at %.0f s: frame %llu, last one %.1f s ago, %d vblanks, pictures %08x (%d%% lit) %08x (%d%% lit), sound %s", now,
                (unsigned long long)serial, now - last_drawn, perf_vita::vblanks.exchange(0), picture[0].load(), lit[0].load(),
                picture[1].load(), lit[1].load(), audible.exchange(false) ? "yes" : "no");
            report_cpu(now - last_report, serial - reported);
            last_report = now, reported = serial;
        }
        if (!listed && now - last_drawn > 4) {
            LOG("the game stopped drawing at %.1f s", last_drawn);
            kernel::dump_threads(stderr);
            log_cfg::save_recent((data / "recent.txt").string().c_str());
            listed = true;
        }
    }
    kernel::dump_threads(stderr);
    std::_Exit(0);
}
