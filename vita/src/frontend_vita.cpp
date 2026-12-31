// Replaces runtime/src/frontend: screen, input and sound through the Vita's own libraries.
//
// The top screen with signs of the bottom one over it (hud.h), or the bottom one, as layout.h has it. SELECT shows the other.
#include "frontend_vita.h"

#include "frontend/frontend.h"
#include "frontend/settings.h"
#include "game_code.h"
#include "gxm/device.h"
#include "gxm/marks.h"
#include "gxm/renderer.h"
#include "gxm/screen.h"
#include "config.h"
#include "detail.h"
#include "home.h"
#include "languages.h"
#include "layout.h"
#include "log.h"
#include "notices.h"
#include "perf_vita.h"
#include "stdio_vita.h"
#include "platform.h"
#include "power.h"
#include "presses.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>

namespace {
constexpr int WIDTH = 960, HEIGHT = 544;
constexpr uint32_t FB_BYTES = 2 * 1024 * 1024; // 960x544x4 rounded up to 256 KiB, as CDRAM blocks need

layout::Director director;
hud::Tracker tracker; // sees what the game draws
std::mutex director_lock;
double seconds() { return double(sceKernelGetProcessTimeWide()) / 1e6; }

// the screen to show now, after what the game has drawn
layout::View arrange(const hud::Sight *sight) {
    static pica::SceneInfo scene; // for the thread that shows the pictures alone
    pica::scene_info(&scene);
    std::lock_guard lk(director_lock);
    static layout::View before;
    if (sight) director.see(*sight, seconds());
    bool other = director.follow(scene, seconds());
    layout::View v = director.view();
    if (other || v.screen != before.screen || v.overlay != before.overlay) {
        char after[64] = ""; // in a battle: how long what the bottom screen has there had been waiting, and what covers its wheel
        if (director.scene() == layout::BATTLE && sight) std::snprintf(after, sizeof after, ", after %.0f ms, cover %u", director.waited() * 1000, unsigned(sight->cover));
        LOG("layout: %.1f s, %s scene, %s screen, signs: %s%s", seconds(), layout::SCENE_NAMES[director.scene()], layout::SCREEN_NAMES[v.screen], hud::OVERLAY_NAMES[v.overlay], after);
    }
    tracker.show(v.overlay);
    return before = v;
}

// How large the game's pictures are drawn (detail.h): by the load each kind of scene turns out to be
bool detail_fixed = false; // the player has chosen
void size_pictures(layout::Scene scene, uint32_t pictures) {
    using namespace layout;
    static detail::Governor governor = [] {
        detail::Governor g;
        for (int k = 0; k < SCENES; k++) g.begin(k, k == MENU || k == BACKDROP || k == DUAL, k == MENU || k == BACKDROP || k == DUAL ? 3 : k == LENS ? 1 : 2);
        return g;
    }();
    static struct {
        double at = 0;
        perf_vita::GpuTime gpu;
        uint32_t pictures = 0;
    } from;
    static Scene candidate = SCENES, scene_now = SCENES;
    static double since = 0;
    if (detail_fixed) return;
    const double now = seconds();
    if (scene != candidate) candidate = scene, since = now;
    // a message, or the moment between two scenes, isn't worth another size
    const bool lasts = scene == FIELD || scene == LENS || scene == MENU || scene == BATTLE;
    bool other = false;
    if (scene != scene_now && scene != QUESTION && (lasts || now - since > 1.5)) {
        other = governor.enter(scene, now) || scene_now == SCENES;
        scene_now = scene, from = {now, perf_vita::gpu_time(), pictures};
    }
    if (now - from.at >= 0.5) {
        const perf_vita::GpuTime t = perf_vita::gpu_time();
        const double looks = std::max(t.looks - from.gpu.looks, 1.0);
        const detail::Load load{float((t.busy - from.gpu.busy) / looks), float((t.top - from.gpu.top) / looks), float((t.bottom - from.gpu.bottom) / looks), float(double(pictures - from.pictures) / (now - from.at))};
        const detail::Rung next = governor.next();
        if (governor.measure(load, pica::gpu::room_for(0, next.top) && pica::gpu::room_for(1, next.bottom), now)) {
            other = true;
            LOG("picture: rung %d for a %s scene; the GPU was busy %.0f %% of the time, %.0f above, at %.1f pictures/s", governor.now(), SCENE_NAMES[scene_now], double(load.all) * 100, double(load.top) * 100, double(load.pictures));
        }
        from = {now, t, pictures};
    }
    if (other) pica::gpu::set_detail(0, governor.wanted().top), pica::gpu::set_detail(1, governor.wanted().bottom);
}

// How much of the console that takes (power.h), and when more is about to be needed
void save_power(layout::Scene scene, const hud::Sight &sight) {
    using namespace layout;
    const bool menu = scene == MENU || scene == BACKDROP || scene == DUAL, talk = scene == QUESTION || (scene == FIELD && (sight.talking || sight.ask.there));
    const bool plain = (scene == CUTSCENE || scene == OTHER) && !sight.scenery; // a film, a title
    perf_vita::now_showing(menu || plain ? power::STILL : talk ? power::TALK : power::PLAY);
    static int told = 0; // once a battle, and again for a gauge: what is upright along its left edge
    if (scene != BATTLE) told = 0;
    else if (const int now = sight.boss ? 2 : sight.edge.h > 45; now > told) told = now, LOG("layout: along the left edge %.0f by %.0f at %.0f, %.0f: %s", sight.edge.w, sight.edge.h, sight.edge.x, sight.edge.y, sight.boss ? "a gauge, the orders go to the right" : "not taken for a gauge");
    static Scene before = SCENES;
    if (scene != before) before = scene, perf_vita::hurry(1.5);
}

uint32_t *buffers[2];
int back = 0;

// the latest frame of each screen, copied by present() and drawn by the display thread
struct Frame {
    std::vector<uint32_t> pixels;
    int w = 0, h = 0;
    backend::Image *image = nullptr; // drawn by the GPU, instead of the pixels
    uint32_t serial = 0;             // changes with the pixels
    uint32_t count = 0;              // of its pictures, whoever has drawn them
};
Frame pending[2];
backend::Image *pending_cards = nullptr; // parts of the top screen, on their own (hud.cpp)
bool fresh = false;
std::atomic<bool> restarting{false};
bool gpu_screen = false;          // the GPU fills the screen: display_loop_gpu
std::atomic<bool> stopped{false}; // status_screen has the screen
std::mutex frame_lock;
std::condition_variable frame_ready;

void show(int index) {
    SceDisplayFrameBuf fb{};
    fb.size = sizeof fb;
    fb.base = buffers[index];
    fb.pitch = WIDTH;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width = WIDTH, fb.height = HEIGHT;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

// nearest-neighbour, opaque; rows are built in cached memory because display memory is slow to touch
void draw(const Frame &f, const layout::Rect &place, uint32_t *to) {
    struct {
        int x, y, w, h;
    } r = {int(place.x), int(place.y), int(place.w), int(place.h)};
    if (!r.w || !r.h || !f.w) return;
    static uint32_t row[WIDTH];
    int last = -1;
    for (int y = 0; y < r.h; y++) {
        int sy = y * f.h / r.h;
        if (sy != last) {
            const uint32_t *src = f.pixels.data() + size_t(sy) * size_t(f.w);
            uint32_t step = uint32_t((uint64_t(f.w) << 16) / uint32_t(r.w)), u = 0;
            for (int x = 0; x < r.w; x++, u += step) row[x] = src[u >> 16] | 0xFF000000u;
            last = sy;
        }
        std::memcpy(to + size_t(r.y + y) * WIDTH + r.x, row, size_t(r.w) * 4);
    }
}

void display_loop() {
    perf_vita::set_priority(128);
    Frame shown[2];
    int drawn[2] = {-1, -1}; // each buffer's screen: its borders are cleared when it changes
    for (;;) {
        {
            std::unique_lock lk(frame_lock);
            frame_ready.wait(lk, [] { return fresh; });
            fresh = false;
            for (int s = 0; s < 2; s++) shown[s] = pending[s];
        }
        layout::View v = arrange(nullptr);
        if (drawn[back] != v.screen) std::memset(buffers[back], 0, FB_BYTES), drawn[back] = v.screen;
        draw(shown[v.screen], v.place, buffers[back]);
        show(back);
        back ^= 1;
        sceDisplayWaitVblankStart(); // the other buffer is off the screen from here
    }
}

// from the GPU renderer: a picture that stays valid for its next two
void show_gpu_picture(int screen, backend::Image *image) {
    bool cards = screen == 0 && pica::gpu::is_layer(image);
    {
        std::lock_guard lk(frame_lock);
        backend::Image *&latest = cards ? pending_cards : pending[screen].image;
        // told at each refresh of the screen, sixty times a second: only half of the pictures are new
        if (latest != image) latest = image, pending[screen].count++, perf_vita::frames[screen]++;
        fresh = true;
    }
    frame_ready.notify_one();
}

// What the display thread puts together at the moment, and what it will next. The renderer doesn't destroy any of that: the GPU would read from memory that is
// something else by then, and never come back (on the console, 31 December: a battle's results, with the cards of a menu from 90 s before)
backend::Image *held[compose::SOURCES] = {}; // with frame_lock
bool still_shown(const backend::Image *image) {
    std::lock_guard lk(frame_lock);
    return image == pending_cards || image == pending[0].image || image == pending[1].image || std::find(std::begin(held), std::end(held), image) != std::end(held);
}

void add_menu(hud::Arrangement *to, backend::Image **sources); // the port's own, over the game's title

void display_loop_gpu() {
    perf_vita::set_priority(128);
    constexpr int TURNS = 4; // the GPU may still be reading the last ones
    static backend::Image *pictures[2][TURNS], *sources[compose::SOURCES];
    int turn[2] = {0, 0};
    uint32_t copied[2] = {0, 0};
    static Frame shown[2];
    static hud::Arrangement arrangement;
    sources[compose::MARKS] = marks::picture();
    uint32_t shown_count[2] = {0, 0}; // what the console shows already
    layout::View shown_view;
    double last = 0;
    layout::Waiting waiting;
    const backend::Image *not_its_own = nullptr;
    for (;;) {
        {
            std::unique_lock lk(frame_lock);
            frame_ready.wait(lk, [] { return fresh; });
            fresh = false;
            sources[compose::CARDS] = pending_cards;
            for (int s = 0; s < 2; s++) {
                shown[s].image = pending[s].image, shown[s].count = pending[s].count;
                if (!pending[s].image && pending[s].serial != shown[s].serial) shown[s] = pending[s];
            }
            held[compose::TOP] = shown[0].image, held[compose::BOTTOM] = shown[1].image, held[compose::CARDS] = pending_cards;
        }
        if (stopped) return;
        hud::Sight sight = tracker.sight();
        layout::View v = arrange(&sight);
        // What a battle brought begins with the latest parts of a picture there are: those of a menu, or of the battle before. Nothing until its own are there
        if (director.scene() != layout::RESULT) not_its_own = sources[compose::CARDS];
        else if (sources[compose::CARDS] != not_its_own) not_its_own = nullptr;
        if (v.overlay == hud::RESULTS && sources[compose::CARDS] == not_its_own) sources[compose::CARDS] = nullptr;
        size_pictures(director.scene(), shown[0].count);
        save_power(director.scene(), sight);
        double now = seconds();
        bool same = v.screen == shown_view.screen && v.overlay == shown_view.overlay, news[2] = {shown[0].count != shown_count[0], shown[1].count != shown_count[1]};
        // the bottom screen's signs go with the next picture of the top one, which is on its way: both come thirty times a second
        if (same && !news[v.screen] && !(v.overlay && news[1] && now - last > 0.03)) continue;
        const bool menu = hud::is_menu(v.overlay);
        for (int k = 0; menu && k < pica::gpu::KEPT; k++) sources[compose::UNDER_TOP + k] = pica::gpu::kept(k);
        {
            std::lock_guard lk(frame_lock);
            for (int k = 0; k < pica::gpu::KEPT; k++) held[compose::UNDER_TOP + k] = menu ? sources[compose::UNDER_TOP + k] : nullptr;
        }
        const bool layers[2] = {shown[0].image && pica::gpu::is_layer(shown[0].image), shown[1].image && pica::gpu::is_layer(shown[1].image)};
        if (waiting.wait(v, sight, layers, sources[compose::CARDS], shown[0].image, now)) continue;
        for (int s = 0; s < 2; s++) {
            Frame &f = shown[s];
            sources[s] = f.image;
            if (f.image || !f.w || (s != v.screen && !v.overlay)) continue;
            if (copied[s] != f.serial) { // drawn by the processor
                turn[s] = (turn[s] + 1) % TURNS;
                backend::Image *&p = pictures[s][turn[s]];
                if (!p) p = backend::create(backend::Kind::Target, f.w, f.h);
                if (!p || backend::width(p) != f.w || backend::height(p) != f.h) continue;
                int stride;
                uint32_t *to = backend::pixels(p, &stride);
                for (int y = 0; y < f.h; y++) std::memcpy(to + y * stride, f.pixels.data() + y * f.w, size_t(f.w) * 4);
                copied[s] = f.serial;
            }
            sources[s] = pictures[s][turn[s]];
        }
        if (!sources[v.screen]) continue;
        if (v.screen == layout::TOP || menu) hud::arrange(v.overlay, sight, v.player, &arrangement, v.strength);
        else {
            arrangement.piece_count = 1, arrangement.pieces[0] = {};
            arrangement.pieces[0].source = compose::BOTTOM, arrangement.pieces[0].from = {0, 0, 320, 240}, arrangement.pieces[0].to = {v.place.x, v.place.y, v.place.w, v.place.h};
        }
        if (int all = 0, left = menu ? gxm::programs_waiting(&all) : 0; left) hud::progress(&arrangement, float(all - left) / float(all));
        add_menu(&arrangement, sources);
        shown_view = v, last = now, shown_count[0] = shown[0].count, shown_count[1] = shown[1].count;
        screen::show(arrangement.pieces, arrangement.piece_count, sources); // waits for the screen when it is ahead
    }
}

// ---- audio: the DSP's 32728 Hz to the main port's 48000 Hz ----

constexpr uint32_t RING = 8192; // frames, a power of two: a quarter of a second
constexpr int GRAIN = 512, DSP_RATE = 32728, OUT_RATE = 48000;
int16_t ring[RING][2];
std::atomic<uint32_t> ring_write{0}, ring_read{0};

void audio_loop() {
    perf_vita::set_priority(64);
    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, OUT_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0) {
        LOG("audio: sceAudioOutOpenPort failed (%#x); no sound", port);
        return;
    }
    static int16_t out[2][GRAIN][2];
    constexpr uint32_t STEP = uint32_t((uint64_t(DSP_RATE) << 16) / OUT_RATE);
    uint32_t frac = 0;
    for (int b = 0;; b ^= 1) {
        uint32_t r = ring_read.load(std::memory_order_relaxed), w = ring_write.load(std::memory_order_acquire);
        for (int i = 0; i < GRAIN; i++) {
            if (w - r < 2) { // ran dry
                out[b][i][0] = out[b][i][1] = 0;
                continue;
            }
            for (int c = 0; c < 2; c++) {
                int a = ring[r % RING][c], z = ring[(r + 1) % RING][c];
                out[b][i][c] = int16_t(a + (((z - a) * int(frac >> 1)) >> 15));
            }
            frac += STEP;
            r += frac >> 16, frac &= 0xFFFF;
        }
        ring_read.store(r, std::memory_order_release);
        sceAudioOutOutput(port, out[b]); // waits for the previous grain
    }
}

// the whole of the console's screen, by the processor: nothing else is shown from then on
template <class Draw> void full_screen(const Draw &draw) {
    if (gpu_screen && !stopped.exchange(true)) sceKernelDelayThread(100000); // the pictures on their way
    std::vector<uint32_t> px(size_t(WIDTH) * HEIGHT);
    draw(Canvas{px.data(), WIDTH, HEIGHT, WIDTH});
    std::memcpy(buffers[0], px.data(), px.size() * 4);
    std::memcpy(buffers[1], px.data(), px.size() * 4);
    show(0);
}

int system_language() { // as the Vita has it
    SceAppUtilInitParam init{};
    SceAppUtilBootParam boot{};
    sceAppUtilInit(&init, &boot);
    int l = 0;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &l);
    return l;
}

// ---- the language of the game: a button on its title ----

languages::Menu language_menu; // with director_lock
bool on_title() { return director.overlay() == hud::TITLE; } // the same

// Into config.txt, whose other lines stay as they are; then the game starts again, which is when it reads it. On its title nothing is lost by that
void change_language(int to) {
    const std::filesystem::path path = home::now / "config.txt";
    std::string text;
    if (std::ifstream in(path); in) text.assign(std::istreambuf_iterator<char>(in), {});
    std::ofstream(path) << config::set(text, "language", languages::ALL[to].code);
    LOG("language: %s from now on: the game starts again", languages::ALL[to].code);
    std::thread([to] { // not the game's thread: the menu's last picture and the log are on their way
        restarting = true;
        sceKernelDelayThread(150000);
        full_screen([to](const Canvas &c) { languages::soon(c, to); });
        flush_log();
        const int r = sceAppMgrLoadExec("app0:eboot.bin", nullptr, nullptr);
        LOG("language: the console doesn't start it again (%#x)", unsigned(r)); // the player will
        flush_log();
        sceKernelExitProcess(0);
    }).detach();
}

// Over the picture that is about to be shown: the button on the title, or the menu
void add_menu(hud::Arrangement *to, backend::Image **sources) {
    static backend::Image *const picture = backend::create(backend::Kind::Target, languages::WINDOW.w, languages::WINDOW.h);
    static int drawn = 0;
    if (!picture || to->piece_count >= compose::PIECES) return;
    int look;
    languages::Menu now;
    {
        std::lock_guard lk(director_lock);
        look = language_menu.look(on_title()), now = language_menu;
    }
    if (!look) return;
    if (look != drawn) { // some milliseconds, now and then. Together before it goes where the GPU reads: that memory is slow
        static std::vector<uint32_t> px(size_t(languages::WINDOW.w) * languages::WINDOW.h);
        now.draw({px.data(), languages::WINDOW.w, languages::WINDOW.h, languages::WINDOW.w});
        int stride;
        uint32_t *p = backend::pixels(picture, &stride);
        for (int y = 0; y < languages::WINDOW.h; y++) std::memcpy(p + y * stride, px.data() + y * languages::WINDOW.w, size_t(languages::WINDOW.w) * 4);
        backend::written(picture), drawn = look;
    }
    const languages::Place at = now.open() ? now.window() : languages::BUTTON;
    compose::Piece &p = to->pieces[to->piece_count++] = {};
    sources[p.source = compose::OWN] = picture;
    p.from = {0, 0, float(at.w), float(at.h)}, p.to = {float(at.x), float(at.y), float(at.w), float(at.h)};
}
} // namespace

namespace frontend {

Settings &settings() {
    static Settings s;
    return s;
}
void Settings::reset_controls() {
    for (int i = 0; i < CONTROL_COUNT; i++) keys[i] = 0, pad[i] = PAD_NONE; // fixed controls: see input()
}
// config.txt has it (languages.h), or the console: nobody is asked. lang.txt was the first version's
void Settings::load() {
    const int system = system_language();
    std::string word = config::get(home::wishes(), "language");
    if (word.empty())
        if (std::ifstream in(home::place("lang.txt")); in) in >> word;
    const int chosen = languages::from_word(word, system);
    language_menu = languages::Menu(chosen);
    language = languages::ALL[chosen].ctr;
    LOG("language: %s (config.txt: %s; the console's is %d)", languages::ALL[chosen].code, word.empty() ? "nothing" : word.c_str(), system);
}

Input input() {
    Input in;
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);
    static constexpr struct {
        uint32_t vita, ctr;
    } MAP[] = { // face buttons by position, as on the PC version
        {SCE_CTRL_CIRCLE, BTN_A}, {SCE_CTRL_CROSS, BTN_B},   {SCE_CTRL_TRIANGLE, BTN_X}, {SCE_CTRL_SQUARE, BTN_Y},
        {SCE_CTRL_LTRIGGER, BTN_L}, {SCE_CTRL_RTRIGGER, BTN_R}, {SCE_CTRL_START, BTN_START}, {SCE_CTRL_SELECT, BTN_SELECT},
        {SCE_CTRL_UP, BTN_UP},    {SCE_CTRL_DOWN, BTN_DOWN}, {SCE_CTRL_LEFT, BTN_LEFT},  {SCE_CTRL_RIGHT, BTN_RIGHT},
    };
    for (auto &m : MAP)
        if (pad.buttons & m.vita) in.buttons |= m.ctr;
    auto axis = [](int v) {
        v -= 128;
        if (std::abs(v) < 20) return int16_t(0);
        return int16_t(std::clamp(v * 156 / 120, -156, 156));
    };
    in.circle_x = axis(pad.lx);
    in.circle_y = int16_t(-axis(pad.ly)); // up is positive on the 3DS

    SceTouchData touch{};
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
    layout::Finger finger;
    if (touch.reportNum > 0) finger = {true, touch.report[0].x / 2.0f, touch.report[0].y / 2.0f}; // the panel reports 1920x1088
    std::lock_guard lk(director_lock);
    if (language_menu.act(&in, &finger.down, finger.x, finger.y, on_title())) change_language(language_menu.taken());
    // only what acts on what is shown
    if (director.act(&in, finger, seconds())) { // at once, without waiting for the game's next picture
        LOG("layout: SELECT or a finger, %s screen", layout::SCREEN_NAMES[director.shown()]);
        std::lock_guard frame(frame_lock);
        fresh = true, frame_ready.notify_one();
    }
    if (director.opens(in)) tracker.expect();
    static Presses presses;
    presses.keep(in, pica::pictures(), seconds());
    // an answer or a page of a menu may have much to load, and has to come at once
    constexpr uint32_t ANSWERS = BTN_A | BTN_B | BTN_X | BTN_Y | BTN_L | BTN_R | BTN_START;
    static uint32_t held = 0;
    if ((in.buttons & ~held & ANSWERS) || (in.touching && !(held >> 31))) perf_vita::hurry(0.7);
    held = (in.buttons & ANSWERS) | uint32_t(in.touching) << 31;
    return in;
}

void present(int screen, const uint8_t *rgba, int width, int height) {
    perf_vita::frames[screen]++;
    {
        std::lock_guard lk(frame_lock);
        Frame &f = pending[screen];
        f.w = width, f.h = height;
        f.pixels.resize(size_t(width) * size_t(height));
        std::memcpy(f.pixels.data(), rgba, f.pixels.size() * 4);
        f.image = nullptr, f.serial++, f.count++;
        fresh = true;
    }
    frame_ready.notify_one();
}

void present_gpu(int, SDL_GPUTexture *, int, int) {}

void play_audio(const int16_t *samples, int frames) {
    uint32_t w = ring_write.load(std::memory_order_relaxed), r = ring_read.load(std::memory_order_acquire);
    if (w - r + uint32_t(frames) > RING) return; // the speaker is behind: drop this one
    for (int i = 0; i < frames; i++, w++) ring[w % RING][0] = samples[2 * i], ring[w % RING][1] = samples[2 * i + 1];
    ring_write.store(w, std::memory_order_release);
}

} // namespace frontend

namespace frontend_vita {

void languages_are(languages::Set there) {
    std::lock_guard lk(director_lock);
    const int wanted = language_menu.taken(), have = languages::within(there, wanted);
    language_menu = languages::Menu(have, there); // with one or none there is no button
    if (there) frontend::settings().language = languages::ALL[have].ctr;
    std::string all;
    for (int i = 0; i < languages::COUNT; i++)
        if (there >> i & 1) all += std::string(" ") + languages::ALL[i].code;
    LOG("language: the game has%s; it starts in %s", all.empty() ? " one of its own" : all.c_str(), there ? languages::ALL[have].code : "that");
}

static pica::gpu::Mode read_gpu_mode() {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);
    if (pad.buttons & SCE_CTRL_LTRIGGER) return pica::gpu::Mode::Off;
    const std::string mode = config::get(home::wishes(), "gpu");
    return mode == "off" ? pica::gpu::Mode::Off : mode == "verify" ? pica::gpu::Mode::Verify : pica::gpu::Mode::On;
}

pica::gpu::Mode gpu_mode() {
    static const auto mode = read_gpu_mode(); // as things were at the start
    return mode;
}

bool draws_aside() {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);
    return !(pad.buttons & SCE_CTRL_RTRIGGER) && config::get(home::wishes(), "gpu_thread") != "off";
}

void init() {
    for (auto &b : buffers) {
        SceUID id = sceKernelAllocMemBlock("clockwork_fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FB_BYTES, nullptr);
        void *base = nullptr;
        if (id < 0 || sceKernelGetMemBlockBase(id, &base) < 0) fatal("no memory for the display (%#x)", id);
        b = static_cast<uint32_t *>(base);
        std::memset(b, 0, FB_BYTES);
    }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    frontend::settings().load();
    {
        const std::string lines = home::wishes(); // the player's own, if any
        director.choose(lines);
        if (lines.find("clocks=full") != std::string::npos) perf_vita::keep_clocks();
        if (lines.find("log=full") != std::string::npos) perf_vita::report_every = 10;
        if (auto at = lines.find("detail="); at != std::string::npos && lines[at + 7] >= '0' && lines[at + 7] <= '9') pica::gpu::set_detail(0, lines[at + 7] - '0'), detail_fixed = true;
    }
    if (game_code::linked() && gpu_mode() != pica::gpu::Mode::Off) {
        gpu_screen = pica::gpu::start(pica::gpu::Mode::On);
        LOG("gpu: %s", gpu_screen ? "ready" : "not available, the processor draws");
    }
    if (!gpu_screen) show(0), back = 1; // else the launch picture stays until there is one of the game's
    pica::gpu::show_picture = show_gpu_picture, pica::gpu::still_shown = still_shown;
    if (gpu_screen) pica::gpu::observer = &tracker;
    std::thread(gpu_screen ? display_loop_gpu : display_loop).detach();
    std::thread(audio_loop).detach();
}

void status_screen(uint32_t background, const bool *ok, int count) {
    full_screen([=](const Canvas &c) {
        std::fill_n(c.to, size_t(WIDTH) * HEIGHT, background | 0xFF000000u);
        for (int i = 0; i < count; i++)
            for (int y = 40 + i * 48; y < 72 + i * 48 && y < HEIGHT; y++) std::fill_n(c.to + size_t(y) * WIDTH + 80, 800, ok[i] ? 0xFF40C040u : 0xFF3030E0u);
    });
}
static bool french() { return system_language() == SCE_SYSTEM_PARAM_LANG_FRENCH; }
void missing_screen(const home::Files &files) {
    full_screen([&](const Canvas &c) { notices::missing(c, files, french()); });
}
void stopped_screen(const char *why) {
    if (restarting) return; // the game's threads don't expect to be
    full_screen([&](const Canvas &c) { notices::stopped(c, why, (home::now / "log.txt").string(), french()); });
}

void wait_button() {
    SceCtrlData pad{};
    do sceKernelDelayThread(50000), sceCtrlPeekBufferPositive(0, &pad, 1);
    while (pad.buttons);
    do sceKernelDelayThread(50000), sceCtrlPeekBufferPositive(0, &pad, 1);
    while (!pad.buttons);
}

} // namespace frontend_vita
