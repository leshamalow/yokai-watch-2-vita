#pragma once
// The Vita's renderer behind runtime/src/video/gpu/gpu.h: textures, colors, lighting, fog, transparency
// depth and stencil. The software rasterizer keeps what is left (a few rarities), and the two share
// a render target by copying it to and from the game's memory when they take turns.
#include "backend.h"

#include <atomic>
#include <cstdint>

namespace pica::gpu {

enum class Mode { Off, On, Verify }; // Verify: both draw everything, and the results are compared
bool start(Mode mode);               // once, before the game runs
void compare_from_now_on();          // to Verify, while it runs; from any thread

// for raster.cpp, before each draw: whether it is this renderer's
bool takes_draw();
bool verifying();

// for gsp.cpp. The game has written to this memory and flushed the processor's cache, as it must for the
// 3DS's GPU to see it: textures there are compared with their last contents, the others are trusted
void flushed(uint32_t address, uint32_t size);
// whether a fill of the game's memory can wait until something needs it there
bool defers_fill(uint32_t start, uint32_t end, uint32_t value, uint32_t control);
// The top screen shows this framebuffer from now on
void top_shows(uint32_t address);
// for transfer.cpp, before each display transfer: whether it is of the picture just done, once more for the right eye, which
// nobody sees. From the second time on such a picture isn't drawn at all
bool for_right_eye(uint32_t in_h, uint32_t out, uint32_t flags);

// a screen's picture has changed; called by present_lcd (set by the frontend)
extern void (*show_picture)(int screen, backend::Image *image);
// whether that one is still in the hands of whoever got it so, however long ago: then it isn't destroyed yet
extern bool (*still_shown)(const backend::Image *image);
// Each new program's source as the console has it, for a list of them (headless.cpp)
extern void (*new_program)(const std::string &cg, bool vertex);
// Each draw whose vertices the GPU does: its target's width, whether it has a stencil test, and its constants (headless.cpp)
extern void (*new_draw)(uint32_t width, bool stencil, const float (*constants)[4]);
// each triangle whose vertices the processor does, as three times 24 numbers (video/internal.h)
extern void (*new_triangle)(uint32_t width, uint32_t height, const float *a, const float *b, const float *c);

// draws at random with both renderers, in the game's video memory (before the game starts), and
// compares. False where they disagree more than rounding explains
struct Check {
    bool flat = false;  // textures, colors, transparency
    bool solid = false; // with lighting, depth or fog
    bool shapes = false; // the vertex programs
    bool stencil = false;
};
Check self_check(int draws);
// The programs for colors in another way (combiner.h's `dialect`), if there is one left; false: there isn't
bool write_otherwise();
int written_as();
void write_as(int which);
// How large the game's pictures are made, for the console's 960 by 544. The first is its own size: 400 by 240 above, of twice the rows and
// averaged, 320 by 240 below. The others are shown as they are drawn, on their side
struct Detail {
    int columns, rows;
};
constexpr Detail TOP_DETAILS[] = {{400, 240}, {640, 368}, {720, 408}, {848, 480}, {960, 544}}, BOTTOM_DETAILS[] = {{320, 240}, {640, 480}};
void set_detail(int screen, int which); // from the screen's next picture on. Any thread
int detail(int screen);
bool room_for(int screen, int which);   // in the GPU's memory, without leaving the textures too little
void leave_3d(); // draws with lighting, depth or fog go to the software rasterizer from now on
void leave_stencil(); // the same for draws with a stencil test
void leave_shapes(bool leave = true); // the processor runs the vertex programs from now on

struct Report { // since the last call
    int shapes = 0, foggy = 0, stencils = 0; // of the GPU's draws, those whose vertices it did too; with fog; with a stencil test
    int gpu_draws = 0, cpu_draws = 0, loads = 0, readbacks = 0, textures = 0, scenes = 0;
    int kept = 0, stale_meshes = 0; // draws from vertices the GPU had already; of them, found changed without having been flushed
    int checked_kb = 0, unannounced = 0; // textures read again; found changed without having been flushed
    int fills = 0, filled = 0;           // put off; done in the end
    int copied = 0;                      // pictures copied by the GPU itself
    int covering = 0;                    // draws that let nothing through, whatever the game has set: drawn as such
    int unseen = 0;                      // draws that lie outside of the picture altogether
    int twice = 0;                       // leaves, fences: first where they are, then what is seen of them
    int left_out = 0;                    // draws for the right eye
    int dropped = 0;                     // textures that have made room for others
    int stand_ins = 0;                   // draws by a plain program, while theirs is being compiled
    long long hash_us = 0, texture_us = 0, copy_us = 0, wait_us = 0;
    uint32_t reasons = 0; // why draws were left to the software rasterizer (bits, see renderer.cpp)
    long long compared = 0, different = 0, patches = 0; // pixels, in Verify; `patches`: different like all around them
    int worst = 0;
};
Report take_report(bool by_check = false); // empty while self_check() counts, but for itself
extern std::atomic<bool> checking;
extern void (*top_done)(const Report &so_far); // at the end of each of the top screen's pictures, by the thread that draws
// Where the camera was at the last draw with fog. Yo-kai Watch 2 keeps it in the vertex programs' constant 7
extern std::atomic<float> eye[3];
const char *reason_name(int bit);

} // namespace pica::gpu
