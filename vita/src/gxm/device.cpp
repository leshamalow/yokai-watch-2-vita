#include "device.h"

#include "log.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>

#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>

namespace gxm {
namespace {
Failure first_failure;
bool extended = false;
SceGxmContext *ctx = nullptr;
SceGxmShaderPatcher *patcher = nullptr;

constexpr int BUFFERS = 3; // one on the screen, up to two waiting
Target screen[BUFFERS];
SceGxmSyncObject *sync[BUFFERS];
int back = 0, front = BUFFERS - 1;

bool ok(const char *what, int result) {
    if (result >= 0) return true;
    LOG("gxm: %s failed (%#x)", what, unsigned(result));
    if (!first_failure.what) first_failure = {what, result};
    return false;
}

void *block(SceKernelMemBlockType type, uint32_t size, uint32_t align) {
    SceUID id = sceKernelAllocMemBlock("clockwork_gxm", type, (size + align - 1) & ~(align - 1), nullptr);
    void *base = nullptr;
    if (!ok("sceKernelAllocMemBlock", id) || !ok("sceKernelGetMemBlockBase", sceKernelGetMemBlockBase(id, &base))) return nullptr;
    return base;
}

// memory for programs, which the GPU addresses in its own way
void *usse_memory(bool vertex, uint32_t size, unsigned *offset) {
    void *p = block(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, size, 4096);
    if (!p) return nullptr;
    int r = vertex ? sceGxmMapVertexUsseMemory(p, size, offset) : sceGxmMapFragmentUsseMemory(p, size, offset);
    return ok("mapping program memory", r) ? p : nullptr;
}

// on sceGxm's display thread, once the GPU is done with the picture
void show(const void *data) {
    SceDisplayFrameBuf fb{};
    fb.size = sizeof fb;
    fb.base = *static_cast<void *const *>(data);
    fb.pitch = WIDTH;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width = WIDTH, fb.height = HEIGHT;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart(); // the previous picture is off the screen from here
}

bool create_context() {
    SceGxmContextParams p{};
    p.hostMemSize = SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE;
    p.hostMem = std::malloc(p.hostMemSize);
    p.vdmRingBufferMemSize = SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE;
    // a street has 50 draws a picture, each with up to 1.8 and 1.3 KB of uniforms
    p.vertexRingBufferMemSize = 2 * SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE;
    p.fragmentRingBufferMemSize = 2 * SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE;
    p.fragmentUsseRingBufferMemSize = SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE;
    if (!(p.vdmRingBufferMem = alloc(Memory::Main, p.vdmRingBufferMemSize))) return false;
    if (!(p.vertexRingBufferMem = alloc(Memory::Main, p.vertexRingBufferMemSize))) return false;
    if (!(p.fragmentRingBufferMem = alloc(Memory::Main, p.fragmentRingBufferMemSize))) return false;
    p.fragmentUsseRingBufferMem = usse_memory(false, p.fragmentUsseRingBufferMemSize, &p.fragmentUsseRingBufferOffset);
    return p.fragmentUsseRingBufferMem && ok("sceGxmCreateContext", sceGxmCreateContext(&p, &ctx));
}

bool create_patcher() {
    constexpr uint32_t SIZE = 256 * 1024; // each: room for a few hundred programs
    SceGxmShaderPatcherParams p{};
    p.hostAllocCallback = [](void *, SceSize size) { return std::malloc(size); };
    p.hostFreeCallback = [](void *, void *mem) { std::free(mem); };
    p.bufferMemSize = p.vertexUsseMemSize = p.fragmentUsseMemSize = SIZE;
    if (!(p.bufferMem = alloc(Memory::Main, SIZE, true))) return false;
    if (!(p.vertexUsseMem = usse_memory(true, SIZE, &p.vertexUsseOffset))) return false;
    if (!(p.fragmentUsseMem = usse_memory(false, SIZE, &p.fragmentUsseOffset))) return false;
    return ok("sceGxmShaderPatcherCreate", sceGxmShaderPatcherCreate(&p, &patcher));
}
} // namespace

const Failure &failure() { return first_failure; }
bool extended_formats() { return extended; }
SceGxmContext *context() { return ctx; }

void *alloc(Memory where, uint32_t size, bool gpu_writes) {
    bool video = where == Memory::Video;
    uint32_t align = video ? 256 * 1024 : 16 * 1024;
    void *p = block(video ? SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW : SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, size, align);
    if (!p) return nullptr;
    auto access = gpu_writes ? SCE_GXM_MEMORY_ATTRIB_RW : SCE_GXM_MEMORY_ATTRIB_READ;
    return ok("sceGxmMapMemory", sceGxmMapMemory(p, (size + align - 1) & ~(align - 1), access)) ? p : nullptr;
}

bool init() {
    SceGxmInitializeParams p{};
    p.displayQueueMaxPendingCount = BUFFERS - 1;
    p.displayQueueCallback = show;
    p.displayQueueCallbackDataSize = sizeof(void *);
    p.parameterBufferSize = SCE_GXM_DEFAULT_PARAMETER_BUFFER_SIZE;
    p.flags = SCE_GXM_INITIALIZE_FLAG_EXTENDED_FORMAT;
    int r = sceGxmVshInitialize(&p); // the one that takes flags; it may be kept for the system's own use
    extended = r >= 0;
    if (r < 0) {
        LOG("gxm: no extended formats (%#x)", unsigned(r));
        p.flags = SCE_GXM_INITIALIZE_FLAG_DEFAULT;
        if (!ok("sceGxmInitialize", sceGxmInitialize(&p))) return false;
    }
    if (!create_context() || !create_patcher()) return false;
    *sceGxmGetNotificationRegion() = 0;
    for (int i = 0; i < BUFFERS; i++)
        if (!make_target(&screen[i], WIDTH, HEIGHT) || !ok("sceGxmSyncObjectCreate", sceGxmSyncObjectCreate(&sync[i]))) return false;
    return true;
}

SceGxmVertexProgram *vertex_program(const Program &p, const SceGxmVertexAttribute *attributes, int count, uint16_t stride) {
    SceGxmVertexStream stream{stride, SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    return vertex_program(p, attributes, count, &stream, 1);
}

SceGxmVertexProgram *vertex_program(const Program &p, const SceGxmVertexAttribute *attributes, int count, const SceGxmVertexStream *streams, int stream_count) {
    SceGxmVertexProgram *out = nullptr;
    ok("vertex program", sceGxmShaderPatcherCreateVertexProgram(patcher, p.id, attributes, unsigned(count), streams, unsigned(stream_count), &out));
    return out;
}

SceGxmFragmentProgram *fragment_program(const Program &p, const Program &vertex, const SceGxmBlendInfo *blend) {
    SceGxmFragmentProgram *out = nullptr;
    ok("fragment program", sceGxmShaderPatcherCreateFragmentProgram(patcher, p.id, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                                   SCE_GXM_MULTISAMPLE_NONE, blend, vertex.code, &out));
    return out;
}

bool attribute(const Program &p, const char *name, uint16_t offset, SceGxmAttributeFormat format, uint8_t components,
               SceGxmVertexAttribute *out) {
    const SceGxmProgramParameter *param = sceGxmProgramFindParameterByName(p.code, name);
    if (!param) return false;
    *out = {0, offset, uint8_t(format), components, uint16_t(sceGxmProgramParameterGetResourceIndex(param))};
    return true;
}

bool register_program(Program *p) { // for compiler.cpp
    return ok("sceGxmShaderPatcherRegisterProgram", sceGxmShaderPatcherRegisterProgram(patcher, p->code, &p->id));
}

bool make_target(Target *t, int width, int height) {
    auto *pixels = static_cast<uint32_t *>(alloc(Memory::Video, uint32_t(((width + 63) & ~63) * height * 4), true));
    return pixels && make_target(t, width, height, pixels);
}

bool make_target(Target *t, int width, int height, uint32_t *pixels) {
    t->width = width, t->height = height, t->stride = (width + 63) & ~63; // as the display wants it
    t->pixels = pixels;
    if (!ok("sceGxmColorSurfaceInit",
            sceGxmColorSurfaceInit(&t->color, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR,
                                   SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, unsigned(width),
                                   unsigned(height), unsigned(t->stride), t->pixels)))
        return false;
    // depth and stencil are only kept while the GPU works on a tile, but it wants memory for them: the
    // same for all targets
    constexpr uint32_t LARGEST = 1024 * 1024;
    static void *depth = alloc(Memory::Video, LARGEST * 4, true);
    uint32_t dw = uint32_t(width + 31) & ~31u, dh = uint32_t(height + 31) & ~31u;
    if (dw * dh > LARGEST) return ok("a target this large", -1);
    if (!depth || !ok("sceGxmDepthStencilSurfaceInit",
                      sceGxmDepthStencilSurfaceInit(&t->depth, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24, SCE_GXM_DEPTH_STENCIL_SURFACE_TILED,
                                                    dw, depth, nullptr)))
        return false;
    sceGxmDepthStencilSurfaceSetBackgroundDepth(&t->depth, 1.0f); // what each picture starts with
    static std::map<std::pair<int, int>, SceGxmRenderTarget *> by_size;
    SceGxmRenderTarget *&shared = by_size[{width, height}];
    if (!shared) {
        SceGxmRenderTargetParams p{};
        p.width = uint16_t(width), p.height = uint16_t(height);
        p.scenesPerFrame = 4; // the game's pictures have several each frame
        p.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
        p.driverMemBlock = -1; // sceGxm's own
        if (!ok("sceGxmCreateRenderTarget", sceGxmCreateRenderTarget(&p, &shared))) return false;
    }
    t->target = shared;
    return ok("target texture", sceGxmTextureInitLinearStrided(&t->texture, t->pixels, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, unsigned(width),
                                                               unsigned(height), unsigned(t->stride * 4)));
}

static bool begin_scene(Target &t, SceGxmSyncObject *fragment_sync, SceGxmDepthStencilSurface *depth = nullptr) {
    if (!ok("sceGxmBeginScene", sceGxmBeginScene(ctx, 0, t.target, nullptr, nullptr, fragment_sync, &t.color, depth ? depth : &t.depth))) return false;
    sceGxmSetDefaultRegionClipAndViewport(ctx, unsigned(t.width - 1), unsigned(t.height - 1));
    float w = float(t.width) / 2, h = float(t.height) / 2;
    sceGxmSetViewport(ctx, w, w, h, -h, 0.0f, 1.0f); // depth: z / w as it is
    return true;
}

void begin(Target &t, SceGxmDepthStencilSurface *depth) { begin_scene(t, nullptr, depth); }

// The GPU notes the number of each scene it is done with
const char *const WORK_NAMES[WORKS] = {"top screen", "bottom screen", "small pictures", "copies", "the console's screen"};
static std::atomic<uint32_t> ended{0};
static std::atomic<uint8_t> works[256];
void end(Work work) {
    uint32_t number = ended + 1;
    works[number % std::size(works)] = uint8_t(work);
    SceGxmNotification note{sceGxmGetNotificationRegion(), number};
    ok("sceGxmEndScene", sceGxmEndScene(ctx, nullptr, &note));
    ended = number;
}
uint32_t last_scene() { return ended; }
bool scene_done(uint32_t number) { return int32_t(*sceGxmGetNotificationRegion() - number) >= 0; }
Work busy_with() {
    uint32_t last = ended, done = *sceGxmGetNotificationRegion();
    return done == last ? WORKS : Work(works[(done + 1) % std::size(works)].load());
}

bool begin_frame() { return begin_scene(screen[back], sync[back]); }

void end_frame() {
    end_frame_scene();
    show_frame();
}

void end_frame_scene() { end(); }

void show_frame() {
    void *base = screen[back].pixels;
    ok("sceGxmDisplayQueueAddEntry", sceGxmDisplayQueueAddEntry(sync[front], sync[back], &base));
    front = back, back = (back + 1) % BUFFERS;
}

const uint32_t *last_frame() { return screen[front].pixels; }

} // namespace gxm
