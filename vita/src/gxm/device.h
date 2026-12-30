#pragma once
// The Vita's GPU through sceGxm: start-up, memory it can see, shader programs, and frames on the screen.
#include <psp2/gxm.h>

#include <cstdint>
#include <string>

namespace gxm {

constexpr int WIDTH = 960, HEIGHT = 544;

// Everything below returns false or null on failure, after logging it; this is the first one
struct Failure {
    const char *what = nullptr;
    int code = 0;
};
const Failure &failure();

bool init(); // once, on the thread that draws
bool extended_formats(); // ETC1 textures can be used as they are
SceGxmContext *context();

enum class Memory { Video, Main }; // 128 MB next to the GPU; or shared with the rest, uncached
// 16 KB aligned, never freed (for buffers that last)
void *alloc(Memory where, uint32_t size, bool gpu_writes = false);

struct Program {
    const SceGxmProgram *code = nullptr;
    SceGxmShaderPatcherId id = nullptr;
    explicit operator bool() const { return id != nullptr; }
};
// Cg source to a program, with Sony's compiler on the console (libshacccg.suprx, which the player has
// to have installed). Kept in ux0:data/clockwork/shaders, so each one is compiled once
Program program(const char *name, const char *source, bool vertex);
// The same, but for leaving the compiling, which can take more than a second, to a thread of its own. False:
// not yet; true: program() won't take long. To be asked again now and then
bool prepare(const char *name, const std::string &source, bool vertex);
// Prepares what is listed in app0:programs.bin: what the game has been seen to use. headless.exe writes the sources on a PC
// (sources=<folder>), tools/pack_programs.py puts them together, and CLOCKWORK_PROGRAMS has them packed. Returns at once
void prepare_listed();
int programs_waiting(int *all); // how many of those there still are, of how many it had to do; 0 when it is through
SceGxmVertexProgram *vertex_program(const Program &p, const SceGxmVertexAttribute *attributes, int count, uint16_t stride);
SceGxmVertexProgram *vertex_program(const Program &p, const SceGxmVertexAttribute *attributes, int count, const SceGxmVertexStream *streams, int stream_count);
SceGxmFragmentProgram *fragment_program(const Program &p, const Program &vertex, const SceGxmBlendInfo *blend);
// a vertex attribute by its name in the source; false if the program doesn't use it
bool attribute(const Program &p, const char *name, uint16_t offset, SceGxmAttributeFormat format, uint8_t components,
               SceGxmVertexAttribute *out);

// a picture the GPU draws into, which can then be used as a texture
struct Target {
    int width = 0, height = 0, stride = 0; // in pixels
    uint32_t *pixels = nullptr;            // R in the lowest byte, rows top to bottom
    SceGxmColorSurface color{};
    SceGxmDepthStencilSurface depth{};
    SceGxmRenderTarget *target = nullptr;
    SceGxmTexture texture{};
};
bool make_target(Target *t, int width, int height);
// the same in memory of the caller's: `stride` rounded up to 64 pixels, 4 bytes each
bool make_target(Target *t, int width, int height, uint32_t *pixels);
void begin(Target &t, SceGxmDepthStencilSurface *depth = nullptr); // null: one that isn't kept
// what a scene is for: the GPU's time is told apart by it, in the log
enum Work { TOP, BOTTOM, SMALL, COPY, SCREEN, WORKS };
extern const char *const WORK_NAMES[WORKS];
void end(Work work = SCREEN);
Work busy_with(); // now, or WORKS for nothing. Any thread
uint32_t last_scene();          // the number of the one that has been ended last
bool scene_done(uint32_t number); // whether the GPU is through with that one, without waiting

// the same for the screen: end_frame() shows what was drawn since begin_frame()
bool begin_frame();
void end_frame();      // both of these:
void end_frame_scene(); // the end of the drawing
void show_frame();      // may wait for the screen; needs no lock on the context
const uint32_t *last_frame(); // its pixels, WIDTH a row; call sceGxmFinish first

} // namespace gxm
