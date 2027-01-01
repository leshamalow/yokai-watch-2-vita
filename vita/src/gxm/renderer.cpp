#include "renderer.h"

#include "combiner.h"
#include "observer.h"
#include "shapes.h"
#include "textures.h"

#include "log.h"
#include "memory.h"
#include "perf_vita.h"
#include "video/gpu/gpu.h"
#include "video/internal.h"
#include "video/pica.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <tuple>
#include <vector>

namespace pica {
void set_frame_interpolation(bool) {}
bool toggle_texture_dump() { return false; }
void flush_software_draws(); // raster.cpp
extern uint32_t vs_version, vs_length; // pica.cpp
} // namespace pica

namespace pica::gpu {
Costs costs;
void (*show_picture)(int, backend::Image *) = nullptr;
bool (*still_shown)(const backend::Image *) = nullptr;
void (*new_program)(const std::string &, bool) = nullptr;
void (*new_draw)(uint32_t, bool, const float (*)[4]) = nullptr;
void (*new_triangle)(uint32_t, uint32_t, const float *, const float *, const float *) = nullptr;
Observer *observer = nullptr;

namespace {
using backend::Image;

Mode mode = Mode::Off;
Report report;
int passes = 0, batches = 0;

int64_t now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Timer { // adds the time until its end to a counter
    long long &to;
    int64_t from = now_us();
    ~Timer() { to += now_us() - from; }
};

// ---- render targets ----

// A render target of the game, on the GPU. Its rows are in the order of the game's memory
struct Surface {
    uint32_t address, width, height, format; // physical address, color format
    Image *image;
    uint32_t across, down; // the image's own size, which may be another
    Image *moved = nullptr; // where its picture is, if the image that had it is being shown instead of a copy
    bool stale = true;  // the game's memory is newer
    bool drawn = false; // the GPU's picture is newer
    bool cleared = false; // wholly filled with `color`, which the GPU's picture lacks yet
    uint32_t color = 0;
    uint32_t used = 0;

    uint32_t bytes() const { return width * height * fb_bpp(format); }
    bool overlaps(uint32_t p, uint32_t size) const { return p < address + bytes() && address < p + size; }
    bool resized() const { return across != width || down != height; }
    Image *picture() const { return moved ? moved : image; }
};
std::vector<std::unique_ptr<Surface>> surfaces;
std::vector<uint32_t> rows; // for copies to and from the GPU's memory
std::atomic<int> wanted_detail[2] = {0, 0}; // of the top and of the bottom screen
int detail_now[2] = {0, 0};
struct Size {
    uint32_t w, h;
};
// How large a picture of the game's is made. The screens' are on their side: a row of theirs is a column of the screen's
Size size_of(uint32_t w, uint32_t h) {
    const int screen = h == 400 && (w == 240 || w == 480) ? 0 : h == 320 && w == 240 ? 1 : -1;
    if (screen < 0 || mode == Mode::Verify || !detail_now[screen]) return {w, h};
    const Detail &d = screen ? BOTTOM_DETAILS[detail_now[1]] : TOP_DETAILS[detail_now[0]];
    return {uint32_t(d.rows), uint32_t(d.columns)};
}
// `rows` from one size to another, each pixel the nearest one; and to a smaller one, each the average of those it stands for, or one where that means nothing
void enlarge(uint32_t w, uint32_t h, uint32_t to_w, uint32_t to_h) {
    if (to_w == w && to_h == h) return;
    static std::vector<uint32_t> from;
    from.swap(rows), rows.resize(size_t(to_w) * to_h);
    for (uint32_t y = 0; y < to_h; y++)
        for (uint32_t x = 0; x < to_w; x++) rows[size_t(y) * to_w + x] = from[size_t(y * h / to_h) * w + x * w / to_w];
}
void shrink(uint32_t w, uint32_t h, uint32_t from_w, uint32_t from_h, bool average) {
    if (from_w == w && from_h == h) return;
    static std::vector<uint32_t> from;
    from.swap(rows), rows.resize(size_t(w) * h);
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const uint32_t x0 = x * from_w / w, x1 = std::max((x + 1) * from_w / w, x0 + 1), y0 = y * from_h / h, y1 = std::max((y + 1) * from_h / h, y0 + 1);
            uint32_t sum[4] = {}, n = 0, mixed = 0;
            for (uint32_t b = y0; b < y1 && average; b++)
                for (uint32_t a = x0; a < x1; a++, n++)
                    for (uint32_t c = 0; c < 4; c++) sum[c] += from[size_t(b) * from_w + a] >> (8 * c) & 255;
            for (uint32_t c = 0; c < 4 && n; c++) mixed |= (sum[c] + n / 2) / n << (8 * c);
            rows[size_t(y) * w + x] = average ? mixed : from[size_t(y0) * from_w + x0];
        }
}
// the same for a depth buffer
struct DepthBuffer {
    uint32_t address, width, height, format;
    backend::Depth *buffer;
    uint32_t across, down; // as for Surface
    bool stale = true, drawn = false, cleared = false;
    float clear = 1;
    uint8_t clear_stencil = 0;
    uint32_t used = 0;

    uint32_t bpp() const { return format == 0 ? 2 : format == 3 ? 4 : 3; }
    uint32_t bytes() const { return width * height * bpp(); }
    bool overlaps(uint32_t p, uint32_t size) const { return p < address + bytes() && address < p + size; }
};
std::vector<std::unique_ptr<DepthBuffer>> depths;
Surface *open = nullptr;            // drawn to in the current scene
DepthBuffer *open_depth = nullptr;  // and its depth buffer, if any
uint32_t list = 0;       // command lists so far

bool has_alpha(uint32_t format) { return format != FB_RGB8 && format != FB_RGB565; }

// The game's addresses, not to be given a physical one: video memory's (0x18000000) falls among them
uint32_t physical(uint32_t address) {
    if (address >= mem::VRAM_BASE && address < mem::VRAM_BASE + mem::VRAM_SIZE) return address - mem::VRAM_BASE + 0x18000000;
    if (address >= mem::LINEAR_BASE && address < mem::LINEAR_BASE + 0x08000000) return address - mem::LINEAR_BASE + 0x20000000;
    return address;
}

void read_range(uint32_t p, uint32_t size); // before the processor reads physical memory

void end_scene() {
    if (!open) return;
    Timer t{report.wait_us};
    backend::end();
    open = nullptr, open_depth = nullptr;
}

// ---- textures ----

struct Cached {
    Image *image;
    backend::Kind kind;
    uint32_t bytes;
    std::vector<uint32_t> hashes; // of its memory, one for each PIECE
    uint32_t checked, used;       // checked: the list its memory was last compared in
    uint32_t next = 0;            // the piece to look at again
    bool written = false;         // since then, as far as is known
    bool covers = false;          // it lets nothing through
};
std::map<std::array<uint32_t, 4>, Cached> textures; // by address, width, height and format

constexpr uint32_t PIECE = 64 * 1024;
uint32_t rechecked = 0; // bytes read in this list for textures that nothing says have changed

// Vertices and indices that stay the same are kept in the GPU's memory too: most of a street's are
struct KeptMesh {
    backend::Mesh *mesh = nullptr;
    struct Range {
        uint32_t address, bytes; // physical
        const uint8_t *data;
    } ranges[13];
    uint32_t range_count = 0, hash = 0;
    uint32_t used = 0, checked = 0;
    uint32_t changes = 0; // how often it has: some are written anew for each picture
    bool written = false;
    uint32_t first = 0, vertices = 0;
    const void *reach_of = nullptr; // the program `reaches` are for: how far the attributes go that it makes alpha and coordinates of
    pica::gpu::Range reaches[4][4];
    const void *place_of = nullptr; // the same for its place
    pica::gpu::Range box[4];
};
using MeshKey = std::array<uint32_t, 28>;
struct HashOfMesh {
    size_t operator()(const MeshKey &k) const { return hash_bytes(reinterpret_cast<const uint8_t *>(k.data()), sizeof k); }
};
std::unordered_map<MeshKey, KeptMesh, HashOfMesh> kept_meshes; // asked for each draw

void texture_memory_written(uint32_t p, uint32_t size) {
    for (auto &[key, m] : kept_meshes)
        for (uint32_t i = 0; i < m.range_count && !m.written; i++)
            if (p < m.ranges[i].address + m.ranges[i].bytes && m.ranges[i].address < p + size) m.written = true;
    for (auto &[key, c] : textures)
        if (p < key[0] + c.bytes && key[0] < p + size) c.written = true;
}

// ---- fills that wait ----

// Every frame starts with filling its color and depth buffers, here in the game's memory: megabytes that
// only the software rasterizer or the game itself would read. So they are noted, and done when needed
struct Fill {
    uint32_t p, size, value, width; // physical; bytes a pixel
};
std::vector<Fill> fills;
std::vector<uint32_t> depth_buffers; // seen so far

void do_fill(const Fill &f, uint32_t from, uint32_t to) { // physical, whole pixels
    if (from >= to) return;
    uint8_t *m = phys(from, to - from);
    if (!m) return;
    report.filled++;
    if (f.width == 4) std::fill_n(reinterpret_cast<uint32_t *>(m), (to - from) / 4, f.value);
    else if (f.width == 2) std::fill_n(reinterpret_cast<uint16_t *>(m), (to - from) / 2, uint16_t(f.value));
    else
        for (uint32_t i = 0; i + 3 <= to - from; i += 3) m[i] = uint8_t(f.value), m[i + 1] = uint8_t(f.value >> 8), m[i + 2] = uint8_t(f.value >> 16);
}

// the memory is about to be read, or written in part
void settle_fills(uint32_t p, uint32_t size) {
    for (size_t i = 0; i < fills.size();) {
        Fill f = fills[i];
        if (f.p >= p + size || p >= f.p + f.size) {
            i++;
            continue;
        }
        fills.erase(fills.begin() + long(i));
        do_fill(f, f.p, f.p + f.size);
    }
}

// the memory has been written since: only what is around it is still to be filled
void fill_around(uint32_t p, uint32_t size) {
    for (size_t i = 0; i < fills.size();) {
        Fill f = fills[i];
        if (f.p >= p + size || p >= f.p + f.size) {
            i++;
            continue;
        }
        fills.erase(fills.begin() + long(i));
        auto whole = [&](uint32_t at) { return f.p + (at - f.p) / f.width * f.width; };
        if (p > f.p) do_fill(f, f.p, whole(p));
        if (p + size < f.p + f.size) do_fill(f, whole(p + size + f.width - 1), f.p + f.size);
    }
}

bool needed(const Image *image); // to be shown, below

// room for a new image: drops what hasn't been used for longest
bool make_room() {
    end_scene();
    auto oldest = textures.end();
    for (auto it = textures.begin(); it != textures.end(); ++it)
        if (it->second.used != list && (oldest == textures.end() || it->second.used < oldest->second.used)) oldest = it;
    if (oldest != textures.end()) {
        backend::destroy(oldest->second.image);
        textures.erase(oldest);
        return true;
    }
    for (auto it = surfaces.begin(); it != surfaces.end(); ++it)
        if (!(*it)->drawn && (*it)->used + 200 < list && !needed((*it)->image)) {
            backend::destroy((*it)->image);
            surfaces.erase(it);
            return true;
        }
    for (auto it = depths.begin(); it != depths.end(); ++it)
        if (!(*it)->drawn && (*it)->used + 200 < list) {
            backend::destroy((*it)->buffer);
            depths.erase(it);
            return true;
        }
    return false;
}

// In good time, between two pictures: to make room in the middle of one takes it apart, and all that comes with a new place makes room
// for itself, one after the other
std::atomic<size_t> could_go{0}; // bytes of textures that haven't been used for some seconds
void keep_room() {
    constexpr uint32_t OLD = 300;
    constexpr size_t LEAST = 3 << 20, ENOUGH = 8 << 20;
    auto bytes = [](const Cached &c) { return size_t(backend::width(c.image)) * size_t(backend::height(c.image)) * (c.kind == backend::Kind::Etc1 ? 1 : 8) / 2; };
    const bool full = backend::room_left() < LEAST;
    if (!full && list % 64) return;
    std::vector<std::pair<uint32_t, const std::array<uint32_t, 4> *>> old;
    size_t all = 0;
    for (auto &[key, c] : textures)
        if (c.used + OLD < list) old.emplace_back(c.used, &key), all += bytes(c);
    if (full) {
        std::sort(old.begin(), old.end());
        for (auto &[used, key] : old) {
            if (backend::room_left() >= ENOUGH) break;
            auto it = textures.find(*key);
            all -= bytes(it->second);
            backend::destroy(it->second.image), textures.erase(it), report.dropped++;
        }
    }
    could_go = all;
}

Image *create(backend::Kind kind, uint32_t w, uint32_t h) {
    for (;;) {
        if (Image *i = backend::create(kind, int(w), int(h))) return i;
        if (!make_room()) return nullptr;
    }
}

// whether a texture shows a render target, and in the same format
bool same_format(uint32_t texture, uint32_t target) {
    static constexpr uint32_t TARGET[5] = {FB_RGBA8, FB_RGB8, FB_RGB5A1, FB_RGB565, FB_RGBA4};
    return texture < 5 && TARGET[texture] == target;
}

// The game blurs the screen by asking for smaller and smaller copies of its picture. For other textures these are next to
// never used, and not looked for. `lod`: what to add to the level (5.8 bits), and the last level
constexpr uint32_t LOD[3] = {0x084, 0x094, 0x09C};
Image *smaller_copy(const Texture &t, uint32_t lod) {
    int level = std::min(((int32_t(lod << 19) >> 19) + 128) >> 8, int(lod >> 16 & 15));
    uint32_t address = t.addr, w = t.width, h = t.height;
    Image *found = nullptr;
    for (int i = 0; i <= level; i++, w /= 2, h /= 2) {
        Surface *here = nullptr;
        for (auto &s : surfaces)
            if (s->drawn && s->address == address && s->width == w && s->height == h && same_format(t.format, s->format)) here = s.get();
        if (!here || w < 16 || h < 16) break;
        if (i) found = here->picture(), here->used = list;
        address += here->bytes();
    }
    return level > 0 ? found : nullptr;
}

Image *texture_for(const Texture &t, bool *covering) {
    *covering = false;
    for (auto &s : surfaces)
        if (s->drawn && s->address == t.addr && s->width == t.width && s->height == t.height && same_format(t.format, s->format)) {
            if (open == s.get()) end_scene();
            s->used = list;
            return s->picture();
        }
    backend::Kind kind = !power_of_two(t.width, t.height)     ? backend::Kind::Target
                         : t.format == 12 && backend::etc1() ? backend::Kind::Etc1
                                                             : backend::Kind::Texture;
    auto it = textures.find({t.addr, t.width, t.height, t.format});
    if (it != textures.end()) {
        // Trusted until its memory is written to. But not forever: a piece of one is read again in each list,
        // and all of it in some 240, in case a write went unnoticed
        Cached &c = it->second;
        bool good = c.checked == list;
        if (!good && !c.written && mode != Mode::Verify) {
            good = rechecked || list - c.checked < 240 / c.hashes.size();
            if (!good) {
                uint32_t at = c.next * PIECE, size = std::min(PIECE, t.bytes - at);
                read_range(t.addr + at, size);
                Timer time{report.hash_us};
                rechecked += size, report.checked_kb += int(size / 1024);
                good = hash_bytes(t.data + at, size) == c.hashes[c.next];
                if (good) c.checked = list, c.next = (c.next + 1) % uint32_t(c.hashes.size());
            }
        }
        if (good) {
            c.used = list, *covering = c.covers;
            return c.image;
        }
    }
    read_range(t.addr, t.bytes); // elsewhere in something the GPU drew
    report.checked_kb += int(t.bytes / 1024);
    std::vector<uint32_t> hashes;
    {
        Timer time{report.hash_us};
        for (uint32_t at = 0; at < t.bytes; at += PIECE) hashes.push_back(hash_bytes(t.data + at, std::min(PIECE, t.bytes - at)));
    }
    if (it != textures.end()) {
        bool same = it->second.hashes == hashes, busy = it->second.used == list;
        if (!same && !it->second.written && it->second.checked) report.unannounced++;
        it->second.checked = it->second.used = list, it->second.hashes = std::move(hashes), it->second.written = false;
        if (same) return *covering = it->second.covers, it->second.image;
        if (busy) end_scene();
    } else {
        Image *image = create(kind, t.width, t.height);
        if (!image) return nullptr;
        it = textures.emplace(std::array<uint32_t, 4>{t.addr, t.width, t.height, t.format}, Cached{image, kind, t.bytes, std::move(hashes), list, list}).first;
    }
    int stride;
    uint32_t *to;
    {
        Timer wait{report.wait_us}; // for what still draws with the previous contents
        to = backend::pixels(it->second.image, &stride);
    }
    Timer time{report.texture_us};
    *covering = it->second.covers = covers(t);
    if (kind == backend::Kind::Etc1) etc1_to_gpu(t, to);
    else if (kind == backend::Kind::Texture) texture_to_gpu(t, to);
    else texture_to_rows(t, to, uint32_t(stride));
    backend::written(it->second.image);
    report.textures++, costs.textures++;
    return it->second.image;
}

// ---- sharing with the game's memory ----

Surface *surface_for(uint32_t address, uint32_t w, uint32_t h, uint32_t format) {
    for (auto &s : surfaces)
        if (s->address == address && s->width == w && s->height == h && s->format == format) return s.get();
    for (;;) {
        const Size size = size_of(w, h);
        if (Image *image = create(backend::Kind::Target, size.w, size.h)) {
            if (h == 400 || h == 320) backend::is_of_screen(image, h == 320);
            surfaces.push_back(std::make_unique<Surface>(Surface{address, w, h, format, image, size.w, size.h}));
            return surfaces.back().get();
        }
        if (size.w == w && size.h == h) return nullptr;
        LOG("gpu: no room for a picture of %u by %u", size.h, size.w);
        detail_now[h == 320] = wanted_detail[h == 320] = 0;
    }
}

void load(Surface &s) {
    Timer t{report.copy_us};
    settle_fills(s.address, s.bytes());
    int stride;
    uint32_t *to = backend::pixels(s.image, &stride);
    if (const uint8_t *guest = phys(s.address, s.bytes())) {
        if (!s.resized()) tiles_to_rows(s.format, guest, s.width, s.height, to, uint32_t(stride));
        else {
            rows.resize(s.width * s.height);
            tiles_to_rows(s.format, guest, s.width, s.height, rows.data(), s.width);
            enlarge(s.width, s.height, s.across, s.down);
            for (uint32_t y = 0; y < s.down; y++) std::memcpy(to + size_t(y) * uint32_t(stride), rows.data() + size_t(y) * s.across, s.across * 4);
        }
    }
    backend::written(s.image);
    report.loads++;
}


void compare(Surface &s, const char *when) { // Verify: the game's memory has the software rasterizer's picture
    const uint8_t *guest = phys(s.address, s.bytes());
    if (!guest) return;
    static std::vector<uint32_t> want;
    want.resize(s.width * s.height), rows.resize(size_t(s.across) * s.down);
    backend::read(s.picture(), rows.data());
    shrink(s.width, s.height, s.across, s.down, true);
    tiles_to_rows(s.format, guest, s.width, s.height, want.data(), s.width);
    long long bad = 0;
    int worst = 0, sum = 0;
    for (size_t i = 0; i < rows.size(); i++) {
        int d = 0;
        for (int c = 0; c < 24; c += 8) d = std::max(d, std::abs(int(rows[i] >> c & 255) - int(want[i] >> c & 255)));
        worst = std::max(worst, d), bad += d > 12, sum += d;
        rows[i] = d > 12;
    }
    for (size_t y = 1; y + 1 < s.height; y++) // edges differ by a pixel here and there; what is wrong does by the dozen
        for (size_t x = 1; x + 1 < s.width; x++) {
            uint32_t around = 0;
            for (size_t k = 0; k < 9; k++) around += rows[(y + k / 3 - 1) * s.width + x + k % 3 - 1];
            report.patches += around == 9;
        }
    report.compared += (long long)rows.size(), report.different += bad, report.worst = std::max(report.worst, worst);
    static int said = 0;
    if (bad * 100 > (long long)rows.size() && said++ < 40)
        LOG("verify: %s %08x %ux%u: %.1f%% of pixels differ, worst by %d", when, s.address, s.width, s.height,
            100.0 * double(bad) / double(rows.size()), worst);
}

void read_back(Surface &s) {
    if (open == &s) end_scene();
    if (mode == Mode::Verify) return compare(s, "read back"), void(s.drawn = false), void(s.stale = true);
    Timer t{report.copy_us};
    rows.resize(size_t(s.across) * s.down);
    backend::read(s.picture(), rows.data());
    shrink(s.width, s.height, s.across, s.down, true);
    if (uint8_t *guest = phys(s.address, s.bytes())) rows_to_tiles(s.format, rows.data(), s.width, s.width, s.height, guest);
    s.drawn = false;
    fill_around(s.address, s.bytes()), texture_memory_written(s.address, s.bytes());
    report.readbacks++;
}

DepthBuffer *depth_for(uint32_t address, uint32_t w, uint32_t h, uint32_t format) {
    for (auto &d : depths)
        if (d->address == address && d->width == w && d->height == h && d->format == format) return d.get();
    for (;;) {
        const Size size = size_of(w, h);
        if (backend::Depth *b = backend::create_depth(int(size.w), int(size.h))) {
            depths.push_back(std::make_unique<DepthBuffer>(DepthBuffer{address, w, h, format, b, size.w, size.h}));
            return depths.back().get();
        }
        if (!make_room()) return nullptr;
    }
}

// 24 bits of depth, and stencil above, by rows; the game's are in tiles, of 16, 24 or 24 + 8 bits
void load(DepthBuffer &d) {
    Timer t{report.copy_us};
    settle_fills(d.address, d.bytes());
    rows.assign(d.width * d.height, 0);
    if (const uint8_t *g = phys(d.address, d.bytes()))
        for (uint32_t y = 0; y < d.height; y++)
            for (uint32_t x = 0; x < d.width; x++) {
                const uint8_t *p = g + tiled_index(x, y, d.width) * d.bpp();
                uint32_t v = uint32_t(p[0]) | uint32_t(p[1]) << 8;
                rows[y * d.width + x] = d.format == 0 ? v << 8 | v >> 8 : v | uint32_t(p[2]) << 16 | (d.format == 3 ? uint32_t(p[3]) << 24 : 0);
            }
    enlarge(d.width, d.height, d.across, d.down);
    backend::write(d.buffer, rows.data());
    report.loads++;
}

void read_back(DepthBuffer &d) {
    if (open_depth == &d) end_scene();
    d.drawn = false;
    if (mode == Mode::Verify) return void(d.stale = true); // the software rasterizer's is there
    Timer t{report.copy_us};
    rows.resize(size_t(d.across) * d.down);
    backend::read(d.buffer, rows.data());
    shrink(d.width, d.height, d.across, d.down, false);
    if (uint8_t *g = phys(d.address, d.bytes()))
        for (uint32_t y = 0; y < d.height; y++)
            for (uint32_t x = 0; x < d.width; x++) {
                uint8_t *p = g + tiled_index(x, y, d.width) * d.bpp();
                uint32_t v = rows[y * d.width + x];
                if (d.format == 0) v >>= 8;
                p[0] = uint8_t(v), p[1] = uint8_t(v >> 8);
                if (d.format) p[2] = uint8_t(v >> 16);
                if (d.format == 3) p[3] = uint8_t(v >> 24);
            }
    fill_around(d.address, d.bytes()), texture_memory_written(d.address, d.bytes());
    report.readbacks++;
}

void read_range(uint32_t p, uint32_t size) {
    for (auto &s : surfaces)
        if (s->drawn && s->overlaps(p, size)) read_back(*s);
    for (auto &d : depths)
        if (d->drawn && d->overlaps(p, size)) read_back(*d);
    settle_fills(p, size);
}

// writes to the game's memory by other threads, applied by the one that draws
std::mutex written_lock;
std::vector<std::pair<uint32_t, uint32_t>> written_ranges, flushed_ranges;

void apply_writes() {
    static std::vector<std::pair<uint32_t, uint32_t>> ranges, flushes;
    ranges.clear(), flushes.clear();
    {
        std::lock_guard lk(written_lock);
        ranges.swap(written_ranges), flushes.swap(flushed_ranges);
    }
    for (auto [p, size] : flushes) texture_memory_written(p, size);
    for (auto [p, size] : ranges) texture_memory_written(p, size), fill_around(p, size);
    for (auto [p, size] : ranges)
        for (auto &s : surfaces)
            if (s->overlaps(p, size)) {
                if (open == s.get()) end_scene();
                s->stale = true, s->drawn = s->cleared = false;
            }
    for (auto [p, size] : ranges)
        for (auto &d : depths)
            if (d->overlaps(p, size)) {
                if (open_depth == d.get()) end_scene();
                d->stale = true, d->drawn = d->cleared = false;
            }
}

// ---- the right eye ----

// Yo-kai Watch 2 draws what is seen through the Yo-kai Lens once for each eye, even with the 3D turned all the way down: the right
// one's picture goes to a framebuffer that is never shown. That was half of the GPU's work there. So what leads to such a
// picture is left out, once one has come: everything between the left one's and it, but for the bottom screen's
struct Eyes {
    bool left = false, right = false; // whose picture is done, since the bottom screen's
    bool twice = false;               // the last time there were both, and the right one's framebuffer has never been shown
    bool dropped = false;             // the transfer that comes now is of a picture that hasn't been drawn
} eyes;
std::atomic<uint32_t> shown_tops[8]; // framebuffers that have been on the top screen
std::atomic<uint32_t> shown_count{0};
bool was_shown(uint32_t address) {
    return std::any_of(std::begin(shown_tops), std::end(shown_tops), [=](auto &a) { return a == address; });
}
bool leaving_out() { return eyes.twice && eyes.left && !eyes.right; }

// ---- lookup tables ----

// The game keeps rewriting the PICA's 24 tables for lighting, and one for fog, often with the same few contents. Each content is a row of
// one picture, so a draw only needs to know which rows are its own
constexpr int ROWS = 256;
struct Row {
    uint32_t hash, list;
};
std::vector<Row> table_rows;
Image *tables = nullptr;

uint16_t half_float(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    int e = int(b >> 23 & 0xFF) - 112;
    uint32_t sign = b >> 16 & 0x8000, m = b & 0x7FFFFF;
    if (e <= 0) return uint16_t(sign); // under 0.00006
    return uint16_t(sign + (uint32_t(e) << 10) + ((m + 0x1000) >> 13));
}

float row_of(int table) {
    static uint32_t version[25], row[25], content[25];
    static bool known[25];
    bool fog = table == 24; // 128 entries, in a format of its own, and nothing counts its changes
    if (fog || !known[table] || version[table] != lighting_lut_version || table_rows[row[table]].hash != content[table]) { // or the row was taken
        const uint32_t *t = fog ? fog_lut : lighting_lut[table];
        uint32_t hash = hash_bytes(reinterpret_cast<const uint8_t *>(t), fog ? 512 : 1024), r = 0;
        while (r < table_rows.size() && table_rows[r].hash != hash) r++;
        if (r == table_rows.size()) {
            int stride;
            uint32_t *to;
            if (r == ROWS) { // the one unused for longest
                for (uint32_t i = r = 0; i < ROWS; i++)
                    if (table_rows[i].list < table_rows[r].list) r = i;
                end_scene();
                to = backend::pixels(tables, &stride);
            } else {
                table_rows.push_back({});
                to = backend::unused_pixels(tables, &stride);
            }
            if (fog) { // the end of the last step, for the filter to go to
                float end = float(t[127] >> 13 & 0x7FF) / 2047.0f + float(int32_t(t[127] << 19) >> 19) / 2047.0f;
                to[int(r) * stride + 128] = to[int(r) * stride + 129] = half_float(std::clamp(end, 0.0f, 1.0f));
            }
            for (int i = 0; fog && i < 128; i++)
                to[int(r) * stride + i] = half_float(float(t[i] >> 13 & 0x7FF) / 2047.0f) | uint32_t(half_float(float(int32_t(t[i] << 19) >> 19) / 2047.0f)) << 16;
            for (int i = 0; !fog && i < 256; i++) {
                float step = float(t[i] >> 12 & 0x7FF) / 2047.0f;
                to[int(r) * stride + i] = half_float(float(t[i] & 0xFFF) / 4095.0f) | uint32_t(half_float(t[i] >> 23 & 1 ? -step : step)) << 16;
            }
            backend::written(tables);
            table_rows[r].hash = hash;
        }
        known[table] = true, version[table] = lighting_lut_version, row[table] = r, content[table] = hash;
    }
    table_rows[row[table]].list = list;
    return (float(row[table]) + 0.5f) / float(ROWS);
}

// ---- the current draw ----

struct Current {
    bool skip = true;
    Surface *surface = nullptr;
    backend::Program *program = nullptr;
    Combiner combiner;
    backend::Output output;
    DepthBuffer *depth = nullptr;
    backend::DepthTest test;
    backend::Sampler samplers[backend::SAMPLERS];
    bool covering[3] = {}; // the texture of each unit lets nothing through
    backend::Uniforms uniforms{};
    float depth_scale, depth_offset;
    float ax, bx, ay, by; // viewport: clip space to the target's
    float left, right, bottom, top; // what may be drawn to, in the target's clip space
    uint32_t cull;
} cur;
std::vector<backend::Vertex> vertices;
void note_depth(uint32_t p);

enum Reason { SOLID, W_BUFFER, STENCIL, LOGIC, BLEND, SCISSOR, TEXTURE, TARGET, PROGRAM, MEMORY, REASONS };
const char *const REASON_NAMES[REASONS] = {"3D, which failed its check", "w-buffer", "stencil", "logic operation", "blending with a constant",
                                           "scissor",  "texture", "target", "program", "memory"};

struct Buffers {
    uint32_t color, depth, w, h, format, depth_bytes;
};
Buffers latch_buffers() {
    Buffers b{};
    uint32_t dim = regs[FB_DIM], depth_format = regs[DEPTH_FORMAT] & 3;
    b.color = (regs[COLOR_ADDR] & 0x0FFFFFFF) << 3, b.depth = (regs[DEPTH_ADDR] & 0x0FFFFFFF) << 3;
    b.w = dim & 0x7FF, b.h = ((dim >> 12) & 0x3FF) + 1;
    b.format = (regs[COLOR_FORMAT] >> 16) & 7;
    b.depth_bytes = b.w * b.h * (depth_format == 0 ? 2 : depth_format == 3 ? 4 : 3);
    return b;
}

bool blend_supported(uint32_t f) {
    for (int shift : {16, 20, 24, 28}) {
        uint32_t factor = f >> shift & 15;
        if (factor >= 10 && factor != 14) return false; // the blend color, which this GPU doesn't have
    }
    return (f & 7) <= 4 && (f >> 8 & 7) <= 4;
}

constexpr uint32_t TEST = 7u << 12; // on alpha, in Combiner::config
using ProgramKey = std::tuple<Combiner, backend::Output, backend::Shape *, uint8_t>;
struct HashOfProgram {
    size_t operator()(const ProgramKey &k) const {
        const Combiner &c = std::get<0>(k);
        const backend::Output &o = std::get<1>(k);
        uint32_t h = (o.blend_func + o.mask * 0x01000193u + o.blend) * 0x9E3779B1u ^ uint32_t(reinterpret_cast<uintptr_t>(std::get<2>(k)) >> 3) ^ uint32_t(std::get<3>(k)) << 28 ^ c.config;
        for (uint32_t s : c.stage) h = (h ^ s) * 0x9E3779B1u, h ^= h >> 15;
        for (uint32_t l : c.lights) h = (h ^ l) * 0x9E3779B1u, h ^= h >> 15;
        return h;
    }
};
struct Made {
    backend::Program *program = nullptr;
    std::string source; // while it is being compiled
    uint32_t asked = 0; // the list it was last asked for in
};
std::unordered_map<ProgramKey, Made, HashOfProgram> programs; // two or three times for each draw

// Compiling a program takes 0.1 to 0.7 seconds, and entering a place or a menu asks for several at once. What needs one that isn't there
// yet is drawn meanwhile by one of a few that always are: the first texture and the vertices' color, without light, fog or later stages
Combiner plain_one(const Combiner &c) {
    bool colored = false, lit = false;
    for (uint32_t i = 0; i < 2 * std::min(c.config & 15, 6u); i++)
        for (int k = 0; k < 3; k++) {
            const uint32_t from = c.stage[i] >> (4 * k) & 15;
            colored |= from == 0, lit |= from == 1 || from == 2;
        }
    Combiner plain;
    const bool textured = c.config >> 17 & 1;
    constexpr uint32_t TIMES = 1u << 24 | 3, TEXTURE = 3; // the texture's by the vertices'; the texture's; 0: the vertices'
    plain.stage[0] = plain.stage[1] = !textured ? 0 : colored && !lit ? TIMES : TEXTURE;
    plain.config = 1 | (c.config & TEST) | uint32_t(textured) << 17;
    return plain;
}

backend::Program *program_for(const Combiner &c, const backend::Output &o, backend::Shape *shape = nullptr, uint8_t style = WHOLE, bool at_once = false) {
    auto [it, fresh] = programs.try_emplace({c, o, shape, style});
    Made &made = it->second; // stays where it is
    if (made.program || (!fresh && made.source.empty())) return made.program;
    int64_t t = now_us();
    if (fresh && new_program) new_program(fragment_source(c, false, style), false);
    if (!at_once && !checking) {
        if (fresh) made.source = fragment_source(c, backend::HLSL, style);
        if (fresh || made.asked != list) {
            made.asked = list;
            if (backend::program_ready(made.source)) made.source.clear();
        }
        if (!made.source.empty()) return report.stand_ins++, program_for(plain_one(c), o, shape, WHOLE, true);
    }
    made.source.clear();
    while (!(made.program = backend::program(fragment_source(c, backend::HLSL, style), o, shape)) && !backend::HLSL && dialect + 1 < DIALECTS) {
        dialect++;
        LOG("gpu: the compiler doesn't take that; its programs are written another way from here on: %d", dialect);
    }
    costs.pipelines++, costs.pipeline_ns += (now_us() - t) * 1000;
    if (!made.program) LOG("gpu: this program can't be made, its draws stay with the processor:\n%s", fragment_source(c, backend::HLSL).c_str());
    return made.program;
}

// The game leaves blending and the test on alpha on for all of its scenery, walls and roads too. This GPU works out what is behind such a
// draw, and what is behind that: four to six times the picture in a street. When nothing can come through, it is drawn as what it is,
// and only what is seen of it costs anything
constexpr uint32_t BORDER = 1u << 20 | 1u << 23 | 1u << 28; // of the first texture, in Combiner::config
bool may_be_plainer() { // else there is nothing to find out
    return cur.test.write && cur.test.compare != 1 && !cur.test.stencil.on && (cur.output.blend || (cur.combiner.config & TEST) != 1u << 12 || (cur.combiner.config & BORDER));
}
bool covers_all(const Combiner &c, float alpha) { // `alpha`: the least of its vertices
    const backend::Output &o = cur.output;
    const uint32_t f = o.blend_func, test = c.config >> 12 & 7, reference = regs[ALPHA_TEST] >> 8 & 0xFF;
    if ((o.mask & 7) != 7) return false;
    if (o.blend) { // with an alpha of 1: all of the new color, nothing of the old one?
        auto all = [&](int at) { uint32_t x = f >> at & 15; return x == 1 || x == 6; };
        auto none = [&](int at) { uint32_t x = f >> at & 15; return x == 0 || x == 7; };
        if ((f & 7) || !all(16) || !none(20)) return false;
        if ((o.mask & 8) && ((f >> 8 & 7) || !all(24) || !none(28))) return false;
    }
    if (test == 0 || test == 4 || ((test == 2 || test == 5) && reference != 255) || ((test == 3 || test == 6) && reference == 255)) return false;
    const float textures[3] = {float(cur.covering[0]), float(cur.covering[1]), float(cur.covering[2])};
    return least_alpha(c, cur.uniforms, alpha, textures) > 0.998f; // 255 of 255
}
// Leaves and fences, cut out of many layers one behind the other, are drawn in two steps: where they are, by a program that only makes
// the test, then the colors of what is nearest. `first` is for that, or null
struct Programs {
    backend::Program *first, *usual;
};
bool compiled(const Combiner &c, uint8_t style) { // true: program_for() won't take long
    static std::map<std::pair<Combiner, uint8_t>, std::string> sources; // empty: compiled
    auto [it, fresh] = sources.try_emplace({c, style});
    if (fresh) it->second = fragment_source(c, backend::HLSL, style);
    if (it->second.empty()) return true;
    if (!checking && !backend::program_ready(it->second)) return false;
    it->second.clear();
    return true;
}
bool cut_out(const Combiner &c, const backend::Output &o) { // each pixel is replaced or left as it is: only the nearest one counts
    return (c.config & TEST) != 1u << 12 && (c.config & TEST) && cur.test.compare >= 4 && (o.mask & 7) == 7 && (!o.blend || (o.blend_func & 0xFF0007) == 0x010000);
}
// The programs for a draw whose vertices reach so far. Until they are compiled, and if they can't be, the one it has
Programs plainer_program(backend::Program *usual, const Reached &v, backend::Shape *shape, bool twice) {
    Combiner c = cur.combiner;
    backend::Output o = cur.output;
    if ((c.config & BORDER) && !(c.config >> 15 & 1)) {
        // The border mixes in from half a texel before the edge on. Many a model ends a little beyond that: a quarter of a texel isn't seen
        auto within = [](const Range &r, float size) { return r.low * size > 0.25f && (1 - r.high) * size > 0.25f; };
        const float *size = cur.uniforms.size[0];
        if ((!(c.config >> 20 & 1) || within(v.s, size[0])) && (!(c.config >> 23 & 1) || within(v.t, size[1]))) c.config &= ~BORDER;
    }
    const bool covering = covers_all(c, std::min(std::min(std::fabs(v.alpha.low), std::fabs(v.alpha.high)), 1.0f) * float(v.alpha.low * v.alpha.high > 0));
    if (covering) c.config = (c.config & ~TEST) | 1u << 12, o.blend = false, o.blend_func = 0;
    if (!(c == cur.combiner && o == cur.output)) {
        const uint8_t style = covering ? COVERS : WHOLE;
        backend::Program *p = compiled(c, style) ? program_for(c, o, shape, style) : nullptr;
        if (!p) return {nullptr, usual};
        usual = p;
    }
    report.covering += covering;
    if (!twice || !cut_out(c, o) || !backend::same_depths() || !compiled(c, ONLY_TEST)) return {nullptr, usual};
    backend::Program *first = program_for(c, {false, 0, 0}, shape, ONLY_TEST);
    report.twice += first != nullptr;
    return {first, usual};
}

bool no_3d = false, no_stencil = false;
int refuse(Reason r) {
    report.reasons |= 1u << r;
    return r;
}

// sets up `cur`, or says why this draw isn't for the GPU (-1: it is)
int prepare() {
    Buffers b = latch_buffers();
    bool fog = (regs[TEV_BUFFER_CONFIG] & 7) == 5;
    uint32_t dm = regs[DEPTH_COLOR_MASK];
    bool depth_used = (regs[DEPTH_STENCIL_READ_ALLOW] || regs[DEPTH_STENCIL_WRITE_ALLOW]) && b.depth;
    bool depth_write = (dm >> 12 & 1) && regs[DEPTH_STENCIL_WRITE_ALLOW];
    backend::DepthTest test;
    if (depth_used) test = {uint8_t(dm & 1 ? dm >> 4 & 7 : 1), depth_write};
    bool uses_depth = test.compare != 1 || test.write;
    if ((uses_depth || fog) && !(regs[DEPTHMAP_ENABLE] & 1)) return refuse(W_BUFFER);
    if (uint32_t s = regs[STENCIL_TEST]; depth_used && (regs[DEPTH_FORMAT] & 3) == 3 && (s & 1)) {
        if (no_stencil) return refuse(STENCIL);
        uint32_t ops = regs[STENCIL_OP];
        test.stencil = {true, uint8_t(s >> 4 & 7), uint8_t(s >> 16), uint8_t(s >> 24), regs[DEPTH_STENCIL_WRITE_ALLOW] ? uint8_t(s >> 8) : uint8_t(0),
                        uint8_t(ops & 7), uint8_t(ops >> 4 & 7), uint8_t(ops >> 8 & 7)};
        uses_depth = true;
    }
    backend::Output out;
    out.blend = regs[COLOR_OP] >> 8 & 1;
    if (!out.blend && (regs[LOGIC_OP] & 0xF) != 3) return refuse(LOGIC);
    if (out.blend && !blend_supported(regs[BLEND_FUNC])) return refuse(BLEND);
    if ((regs[SCISSOR_MODE] & 3) == 1) return refuse(SCISSOR);
    if (b.w < 8 || b.h < 8 || b.w > 1024 || b.h > 1024 || (b.w | b.h) & 7 || b.format > 4 || !(regs[COLOR_WRITE_ALLOW] || uses_depth) ||
        !phys(b.color, b.w * b.h * fb_bpp(b.format)) || (uses_depth && ((regs[DEPTH_FORMAT] & 3) == 1 || !phys(b.depth, b.depth_bytes))))
        return refuse(TARGET);

    if (no_3d && (uses_depth || fog || !(regs[LIGHTING_OFF] & 1))) return refuse(SOLID);

    flush_software_draws(); // what it still had to draw comes before this, and may be what this reads
    Texture t[3];
    uint32_t units = 0;
    for (int u = 0; u < 3; u++)
        if (t[u] = load_texture(u); t[u].data) units |= 1u << u;
    Combiner c = latch_combiner(units);
    for (uint32_t u = 0; u < 3; u++) {
        if (!c.samples(int(u))) continue;
        if (t[u].addr == b.color) return refuse(TEXTURE); // reads what it draws to
    }
    cur = Current{};
    out.blend_func = out.blend ? regs[BLEND_FUNC] : 0;
    // With an alpha of 0 left out, and blending that would leave what is there as it is with one: the same without the test, which costs this GPU more
    if (uint32_t op = c.config >> 12 & 7, reference = regs[ALPHA_TEST] >> 8 & 0xFF; ((op == 6 && reference == 0) || (op == 7 && reference == 1)) && out.blend && !test.write && !test.stencil.on) {
        const uint32_t f = out.blend_func;
        auto keeps = [&](int at) { uint32_t to = f >> (at + 4) & 15; return (f >> at & 15) == 6 && (to == 7 || to == 1); };
        if (!(f & 0x707) && keeps(16) && keeps(24)) c.config = (c.config & ~TEST) | 1u << 12;
    }
    out.mask = regs[COLOR_WRITE_ALLOW] ? uint8_t(dm >> 8 & 15) : uint8_t(0);
    if (!has_alpha(b.format)) out.mask &= 7; // the target's alpha reads as 1
    cur.program = program_for(c, out);
    cur.combiner = c, cur.output = out;
    if (!cur.program) return refuse(PROGRAM);
    if (c.tables()) {
        if (!tables) tables = create(backend::Kind::Table, 256, ROWS);
        if (!tables) return refuse(MEMORY);
        cur.samplers[3] = {tables, c.filters_tables(), backend::CLAMP, backend::CLAMP};
    }
    latch_uniforms(c, &cur.uniforms, row_of);
    for (int u = 0; u < 3; u++) {
        if (!c.samples(u)) continue;
        auto wrap = [](uint32_t m) { return (m & 3) == 2 || (m & 7) == 7 ? backend::REPEAT : (m & 7) == 3 ? backend::MIRROR : backend::CLAMP; };
        cur.samplers[u] = {texture_for(t[u], &cur.covering[u]), t[u].mag_linear, wrap(t[u].wrap_s), wrap(t[u].wrap_t)};
        if (!cur.samplers[u].image) return refuse(MEMORY);
        if (Image *small = smaller_copy(t[u], regs[LOD[u]])) cur.samplers[u].image = small, cur.samplers[u].linear = true, cur.covering[u] = false;
    }
    if (b.depth) note_depth(b.depth);
    cur.surface = surface_for(b.color, b.w, b.h, b.format);
    if (!cur.surface) return refuse(MEMORY);
    if (uses_depth) {
        cur.depth = depth_for(b.depth, b.w, b.h, regs[DEPTH_FORMAT] & 3);
        if (!cur.depth) return refuse(MEMORY);
        cur.depth->used = list, cur.test = test;
    }
    cur.depth_scale = f24(regs[DEPTH_SCALE]), cur.depth_offset = f24(regs[DEPTH_OFFSET]);

    auto sext10 = [](uint32_t v) { return float(int32_t(v << 22) >> 22); };
    float w = float(b.w), h = float(b.h), hw = f24(regs[VIEWPORT_WIDTH]), hh = f24(regs[VIEWPORT_HEIGHT]);
    float vx = sext10(regs[VIEWPORT_XY] & 0x3FF), vy = sext10(regs[VIEWPORT_XY] >> 16 & 0x3FF);
    cur.ax = 2 * hw / w, cur.bx = 2 * (hw + vx) / w - 1;
    cur.ay = 2 * hh / h, cur.by = 2 * (hh + vy) / h - 1;
    cur.left = cur.bottom = -1, cur.right = cur.top = 1;
    if ((regs[SCISSOR_MODE] & 3) == 3) {
        uint32_t lo = regs[SCISSOR_MIN], hi = regs[SCISSOR_MAX];
        cur.left = std::max(-1.0f, 2 * float(lo & 0x3FF) / w - 1), cur.bottom = std::max(-1.0f, 2 * float(lo >> 16 & 0x3FF) / h - 1);
        cur.right = std::min(1.0f, 2 * float((hi & 0x3FF) + 1) / w - 1), cur.top = std::min(1.0f, 2 * float((hi >> 16 & 0x3FF) + 1) / h - 1);
    }
    // the PICA cuts at its viewport's edges, when that is less than the target
    if (float e = cur.bx - std::fabs(cur.ax); e > cur.left + 1e-5f) cur.left = e;
    if (float e = cur.bx + std::fabs(cur.ax); e < cur.right - 1e-5f) cur.right = e;
    if (float e = cur.by - std::fabs(cur.ay); e > cur.bottom + 1e-5f) cur.bottom = e;
    if (float e = cur.by + std::fabs(cur.ay); e < cur.top - 1e-5f) cur.top = e;
    cur.cull = regs[CULL_MODE] & 3;
    cur.skip = !(cur.left < cur.right && cur.bottom < cur.top);
    return -1;
}

void note_depth(uint32_t p) {
    if (std::find(depth_buffers.begin(), depth_buffers.end(), p) == depth_buffers.end() && depth_buffers.size() < 32) depth_buffers.push_back(p);
}

// the software rasterizer is about to use the game's memory: gives back what the GPU has drawn
void give_back() {
    if (mode == Mode::Verify) flush_software_draws(); // for compare() to see them
    Buffers b = latch_buffers();
    end_scene();
    if (b.w && b.format <= 4) {
        uint32_t size = b.w * b.h * fb_bpp(b.format);
        read_range(b.color, size);
        for (auto &s : surfaces)
            if (s->overlaps(b.color, size) || (b.depth && s->overlaps(b.depth, b.depth_bytes))) s->stale = true, s->cleared = false;
        texture_memory_written(b.color, size);
        if (b.depth) {
            read_range(b.depth, b.depth_bytes), note_depth(b.depth);
            for (auto &d : depths)
                if (d->overlaps(b.depth, b.depth_bytes) || d->overlaps(b.color, size)) d->stale = true, d->cleared = false;
        }
    }
    for (int u = 0; u < 3; u++)
        if (Texture t = load_texture(u); t.data) read_range(t.addr, t.bytes);
}

// ---- triangles ----

constexpr int PLANES = 7;
float distance(const backend::Vertex &v, int plane) { // positions are the target's; z and w still the game's
    const float *p = v.position;
    switch (plane) {
    case 0: return p[3] - 1e-5f; // in front of the eye
    case 1: return p[0] - cur.left * p[3];
    case 2: return cur.right * p[3] - p[0];
    case 3: return p[1] - cur.bottom * p[3];
    case 4: return cur.top * p[3] - p[1];
    case 5: return -p[2];
    default: return p[3] + p[2];
    }
}

backend::Vertex between(const backend::Vertex &a, const backend::Vertex &b, float t) {
    backend::Vertex r;
    auto mix = [t](const auto &x, const auto &y, auto &to) {
        for (size_t i = 0; i < std::size(to); i++) to[i] = x[i] + (y[i] - x[i]) * t;
    };
    mix(a.position, b.position, r.position), mix(a.color, b.color, r.color);
    mix(a.tex0, b.tex0, r.tex0), mix(a.tex1, b.tex1, r.tex1), mix(a.tex2, b.tex2, r.tex2);
    mix(a.quat, b.quat, r.quat), mix(a.view, b.view, r.view);
    return r;
}

void emit(backend::Vertex v) {
    // the PICA scales the depth, then keeps it between 0 and 1 where others would cut the triangle
    float w = v.position[3], z = v.position[2] * cur.depth_scale + cur.depth_offset * w;
    v.position[2] = std::clamp(z, 0.0f, w);
    vertices.push_back(v);
}

// ---- LCD pictures ----

struct Lcd {
    Image *images[3] = {}; // in turn: one may be on its way to the screen
    bool layers[3] = {};
    int next = 0, latest = -1;
    Image *same = nullptr; // what is there instead: the screen's last picture, as this one was set apart
};
std::map<uint32_t, Lcd> lcds; // by address
Lcd set_apart[KEPT]; // for kept()
Image *last_shown[2] = {};
std::mutex lcd_lock;

// It may be shown again long after it was made: the screen stands still, or SELECT brings back what was there
bool needed(const Image *image) {
    if (!image) return false;
    {
        std::lock_guard lk(lcd_lock);
        if (image == last_shown[0] || image == last_shown[1]) return true;
        for (auto &[address, l] : lcds)
            if (image == l.same) return true;
    }
    return still_shown && still_shown(image);
}

} // namespace

// ---- video/gpu/gpu.h ----

bool init(SDL_GPUDevice *) { return false; }
bool active() { return mode != Mode::Off; }
bool verifying() { return mode == Mode::Verify; }
int take_readback_count() { return 0; }
void take_pass_counts(int *p, int *b) { *p = passes, *b = batches, passes = batches = 0; }

bool start(Mode m) {
    static bool ready = backend::init();
    mode = ready ? m : Mode::Off;
    return ready;
}

std::atomic<bool> checking{false};
void (*top_done)(const Report &) = nullptr;
std::atomic<float> eye[3];
Report take_report(bool by_check) {
    if (checking && !by_check) return {};
    Report r = report;
    report = {};
    return r;
}
int written_as() { return dialect; }
void write_as(int which) { dialect = std::clamp(which, 0, DIALECTS - 1), programs.clear(); }
bool write_otherwise() { return dialect + 1 < DIALECTS ? write_as(DIALECTS - 1), true : false; }

const char *reason_name(int bit) { return bit < REASONS ? REASON_NAMES[bit] : nullptr; }

void leave_3d() { no_3d = no_stencil = true; }
void leave_stencil() { no_stencil = true; }

static std::atomic<bool> compare_next{false};
void compare_from_now_on() { compare_next = true; }

void set_detail(int screen, int which) { wanted_detail[screen] = std::clamp(which, 0, (screen ? int(std::size(BOTTOM_DETAILS)) : int(std::size(TOP_DETAILS))) - 1); }
int detail(int screen) { return wanted_detail[screen]; }
bool room_for(int screen, int which) {
    auto bytes = [&](int k) { // the one that is drawn, those shown in turn, and the depth
        const Detail &d = screen ? BOTTOM_DETAILS[k] : TOP_DETAILS[k];
        return k ? size_t((d.rows + 63) & ~63) * size_t(d.columns) * 4 * 6 : size_t(0);
    };
    return bytes(which) + (6 << 20) < backend::room_left() + could_go + bytes(wanted_detail[screen]);
}

// Pictures that are done with. The GPU, or the screen, may still have to do with them for a moment
static struct {
    std::vector<std::pair<Image *, uint32_t>> images;
    std::vector<std::pair<backend::Depth *, uint32_t>> depths;
} retired;
static void retire(Image *image) {
    if (image) retired.images.emplace_back(image, list);
}
// That moment counts from when they are no longer needed
static void drop_retired() {
    std::erase_if(retired.images, [](auto &r) {
        if (r.second + 12 >= list) return false;
        if (needed(r.first)) return r.second = list, false;
        return backend::destroy(r.first), true;
    });
    if (!retired.depths.empty()) std::erase_if(retired.depths, [](auto &r) { return r.second + 12 < list && (backend::destroy(r.first), true); });
}

// Other sizes for a screen's pictures, once the last one is on its way: what they hold isn't needed any more, each begins with a fill
static void change_detail(int screen) {
    end_scene();
    detail_now[screen] = wanted_detail[screen];
    const uint32_t height = screen ? 320 : 400;
    std::erase_if(surfaces, [&](auto &s) { return s->height == height && (retire(s->image), true); });
    std::erase_if(depths, [&](auto &d) { return d->height == height && (retired.depths.emplace_back(d->buffer, list), true); });
    const Size size = size_of(240, height);
    LOG("gpu: the %s screen is drawn at %u by %u", screen ? "bottom" : "top", detail_now[screen] ? size.h : height, detail_now[screen] ? size.w : 480 >> screen);
}

static void tidy_meshes();
void begin_list() {
    apply_writes();
    drop_retired();
    if (compare_next.exchange(false) && mode == Mode::On) { // the software rasterizer goes on from what the GPU has drawn
        for (auto &s : surfaces)
            if (s->drawn) read_back(*s);
        for (auto &d : depths)
            if (d->drawn) read_back(*d);
        settle_fills(0, 0xF0000000);
        mode = Mode::Verify;
    }
    list++, rechecked = 0;
    tidy_meshes();
    keep_room();
}

void top_shows(uint32_t address) {
    if (address && !was_shown(address)) shown_tops[shown_count++ % std::size(shown_tops)] = address;
}

bool for_right_eye(uint32_t in_h, uint32_t out, uint32_t flags) {
    static const bool keep = std::getenv("KEEP_RIGHT_EYE"); // to compare
    eyes.dropped = leaving_out(); // even a copy that stays in tiles: a texture for that picture
    if (flags & 0x22) return false;
    if (in_h == 320) {
        if (eyes.left && !eyes.right) eyes.twice = false;
        eyes.left = eyes.right = eyes.dropped = false;
        return false;
    }
    if (in_h != 400) return false;
    if (eyes.left && !was_shown(out)) {
        eyes.right = true, eyes.twice = mode == Mode::On && !keep;
        return true;
    }
    if (eyes.left && !eyes.right) eyes.twice = false;
    eyes.left = was_shown(out), eyes.right = false;
    return false;
}

bool takes_draw() {
    if (leaving_out() && (regs[FB_DIM] >> 12 & 0x3FF) + 1 != 320) {
        cur = Current{}; // skipped
        report.left_out++;
        return true;
    }
    apply_writes();
    if (mode == Mode::Verify) { // the software rasterizer draws all of them
        Buffers b = latch_buffers();
        if (b.w && b.format <= 4) settle_fills(b.color, b.w * b.h * fb_bpp(b.format)), settle_fills(b.depth, b.depth_bytes);
    }
    if (prepare() < 0) {
        report.gpu_draws++, report.foggy += cur.combiner.fog(), report.stencils += cur.test.stencil.on;
#ifndef __vita__
        char line[300]; // for the lists of draws of vita/tests/headless.cpp
        std::snprintf(line, sizeof line, "gpu: to %08x %ux%u, depth %u write %d, stencil %08x ops %03x, mask %x writes %x, blend %08x, alpha %x, units %x, textures %08x %ux%u, vertices %u\n",
                      cur.surface->address, cur.surface->width, cur.surface->height, cur.test.compare, cur.test.write, cur.test.stencil.on ? regs[STENCIL_TEST] : 0, regs[STENCIL_OP] & 0x777,
                      cur.output.mask, regs[COLOR_WRITE_ALLOW], cur.output.blend ? cur.output.blend_func : 0, regs[ALPHA_TEST], regs[TEX_CONFIG] & 7, regs[TEX0_ADDR] << 3,
                      regs[TEX0_DIM] >> 16 & 0x7FF, regs[TEX0_DIM] & 0x7FF, regs[VERTEX_COUNT]);
        pica::draw_log_note(line);
#endif
        return true;
    }
    report.cpu_draws++;
    give_back();
    return false;
}

void begin_draw() { vertices.clear(); } // takes_draw() did the rest

void triangle(const Vertex &v0, const Vertex &second, const Vertex &third) {
    if (cur.skip) return;
    if (new_triangle) new_triangle(cur.surface->width, cur.surface->height, v0.a, second.a, third.a);
    Vertex v1 = second, v2 = third;
    align_quaternions(v0, v1), align_quaternions(v0, v2);
    const Vertex *from[3] = {&v0, &v1, &v2};
    if (cur.cull == 1 || cur.cull == 2) {
        float w0 = v0.a[POS + 3], w1 = v1.a[POS + 3], w2 = v2.a[POS + 3];
        if (w0 > 0 && w1 > 0 && w2 > 0) { // clockwise ones are kept by mode 1, the others by mode 2
            float x0 = v0.a[POS] / w0, y0 = v0.a[POS + 1] / w0;
            float area = (v1.a[POS] / w1 - x0) * (v2.a[POS + 1] / w2 - y0) - (v1.a[POS + 1] / w1 - y0) * (v2.a[POS] / w2 - x0);
            if (cur.cull == 1 ? area >= 0 : area <= 0) return;
        }
    }
    backend::Vertex a[12], b[12], *in = a, *out = b;
    for (int i = 0; i < 3; i++) {
        const float *f = from[i]->a;
        in[i] = {{f[POS] * cur.ax + f[POS + 3] * cur.bx, f[POS + 1] * cur.ay + f[POS + 3] * cur.by, f[POS + 2], f[POS + 3]},
                 {f[COLOR], f[COLOR + 1], f[COLOR + 2], f[COLOR + 3]},
                 {f[TEX0], 1 - f[TEX0 + 1], f[TEX0_W]}, // see fragment_source
                 {f[TEX1], 1 - f[TEX1 + 1]},
                 {f[TEX2], 1 - f[TEX2 + 1]},
                 {f[QUAT], f[QUAT + 1], f[QUAT + 2], f[QUAT + 3]},
                 {f[VIEW], f[VIEW + 1], f[VIEW + 2]}};
    }
    auto inside = [](const backend::Vertex &v) {
        const float *p = v.position, w = p[3];
        return w >= 1e-5f && p[0] >= cur.left * w && p[0] <= cur.right * w && p[1] >= cur.bottom * w && p[1] <= cur.top * w && p[2] <= 0 && p[2] >= -w;
    };
    if (inside(in[0]) && inside(in[1]) && inside(in[2])) return emit(in[0]), emit(in[1]), emit(in[2]);
    int n = 3;
    for (int plane = 0; plane < PLANES && n >= 3; plane++) {
        float d[12];
        bool cut = false;
        for (int i = 0; i < n; i++) d[i] = distance(in[i], plane), cut |= !(d[i] >= 0);
        if (!cut) continue;
        int m = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            if (d[i] >= 0) out[m++] = in[i];
            if ((d[i] >= 0) != (d[j] >= 0)) out[m++] = between(in[i], in[j], d[i] / (d[i] - d[j]));
        }
        std::swap(in, out);
        n = m;
    }
    for (int i = 1; i + 1 < n; i++) emit(in[0]), emit(in[i]), emit(in[i + 1]);
}

static backend::Program *copying(bool alpha);
static void repeat(Image *from, Image *to) { // all of one picture in another
    backend::Program *copy = copying(true);
    if (!copy) return;
    backend::Sampler samplers[backend::SAMPLERS];
    samplers[0] = {from, true, backend::CLAMP, backend::CLAMP};
    backend::Vertex v[6] = {};
    for (int i = 0; i < 6; i++) {
        int corner = "012213"[i] - '0';
        v[i].position[0] = corner & 1 ? 1.0f : -1.0f, v[i].position[1] = corner & 2 ? 1.0f : -1.0f, v[i].position[2] = 0.5f, v[i].position[3] = 1;
        v[i].tex0[0] = corner & 1 ? 1.0f : 0.0f, v[i].tex0[1] = corner & 2 ? 0.0f : 1.0f, v[i].tex0[2] = 1;
    }
    backend::begin(to);
    backend::draw(copy, samplers, {}, v, 6);
    backend::end();
    report.copied++;
}

// makes the current draw's target and depth buffer those of the open scene
static void open_scene() {
    Surface &s = *cur.surface;
    DepthBuffer *d = cur.depth;
    if (open != &s || (d && open_depth != d)) {
        end_scene();
        if (s.moved) { // it is on the screen: what is drawn over it goes over a copy
            if (!s.stale && !s.cleared) repeat(s.moved, s.image);
            s.moved = nullptr;
        }
        if (s.stale && !s.cleared) load(s);
        s.stale = false;
        if (d && d->stale && !d->cleared) load(*d);
        if (d) d->stale = false;
        backend::begin(s.image, d ? d->buffer : nullptr, d && d->cleared ? &d->clear : nullptr, d ? d->clear_stencil : uint8_t(0));
        if (d) d->cleared = false, d->drawn = true; // the fill is in the GPU's buffer only, from here
        open = &s, open_depth = d, report.scenes++, passes++;
        if (s.cleared) { // the fill it was waiting for
            static backend::Program *plain = nullptr;
            if (!plain) {
                Combiner c;
                c.stage[0] = c.stage[1] = 0; // the vertices' color
                c.config = 1 | 1 << 12;
                plain = backend::program(fragment_source(c, backend::HLSL), {});
            }
            backend::Vertex v[6] = {};
            for (int i = 0; i < 6; i++) {
                int corner = "012213"[i] - '0';
                v[i].position[0] = corner & 1 ? 1.0f : -1.0f, v[i].position[1] = corner & 2 ? 1.0f : -1.0f;
                v[i].position[2] = 0.5f, v[i].position[3] = 1;
                for (int k = 0; k < 4; k++) v[i].color[k] = float(s.color >> (8 * k) & 255) / 255.0f;
            }
            if (plain) backend::draw(plain, cur.samplers, cur.uniforms, v, 6);
            s.cleared = false;
        }
    }
    s.drawn = true, s.used = list, batches++;
}

// ---- what observer.h promises ----

static bool scenery[2]; // this picture has 3D so far
static bool observed() { // is this draw one to tell of?
    if (cur.test.write && cur.surface && !scenery[cur.surface->height == 320]) {
        scenery[cur.surface->height == 320] = true;
        if (observer && mode == Mode::On && (cur.surface->height == 320 || cur.surface->height == 400)) observer->deep(cur.surface->height == 320);
    }
    if (!observer || mode != Mode::On || !cur.surface || (cur.surface->height != 320 && cur.surface->height != 400) || cur.test.write || !(regs[LIGHTING_OFF] & 1)) return false;
    bool bottom = cur.surface->height == 320;
    if (!observer->wants(bottom) || (cur.test.compare != 1 && !observer->wants_deep(bottom))) return false;
    // what is drawn in fog after a street belongs to it. Where there is no 3D the game may have left the fog on
    return !cur.combiner.fog() || !scenery[bottom] || observer->takes_apart(bottom);
}
// its colors come out multiplied by how far they cover
static void onto_nothing() {
    cur.output.mask = 0xF;
    if (cur.output.blend && cur.output.blend_func == 0x76760000) cur.output.blend_func = 0x71760000;
    cur.program = program_for(cur.combiner, cur.output);
}
static Plan plan_for(float x0, float y0, float x1, float y1, uint32_t count, float turn = 0, uint32_t look = 0) {
    static uint32_t address = 0, bytes = 0, texture = 0, looked = 0;
    Texture t{};
    bool known = observer->wants_texture(cur.surface->height == 320, count);
    if (known) t = load_texture(0);
    if (known && (t.addr != address || t.bytes != bytes || looked != list)) { // as pica.cpp makes a signature
        uint64_t h = (uint64_t(t.width) << 40) ^ (uint64_t(t.height) << 24) ^ t.format;
        for (uint32_t i = 0; t.data && i < std::min<uint32_t>(t.bytes, 256); i++) h = (h ^ t.data[i]) * 0x100000001b3ull;
        address = t.addr, bytes = t.bytes, looked = list, texture = uint32_t(h ^ h >> 32);
    }
    Plan p = observer->draw({cur.surface->height == 320, known ? texture : 0, count, x0, y0, x1, y1, turn, look, cur.combiner.fog()});
    if (p.layer) onto_nothing();
    else if (p.solid && cur.output.blend) cur.output.blend = false, cur.program = program_for(cur.combiner, cur.output);
    return p;
}
// a draw that isn't told of: true if it has no place in this picture
static bool left_out() {
    if (!observer || mode != Mode::On || !cur.surface || (cur.surface->height != 320 && cur.surface->height != 400)) return false;
    bool bottom = cur.surface->height == 320;
    if (!observer->wants(bottom) || !observer->takes_apart(bottom)) return false;
    Plan p = observer->untold(bottom);
    if (p.layer && !p.skip) onto_nothing();
    return p.skip;
}

// What a plan makes of the line that is `up` in clip space, from the lower edge to the upper one: up * high + this
static float raised(const Plan &p) { return (1 - p.high) * (1 - p.foot / 120) - p.dy / 120; }
// the target is on its side: its x runs from the screen's lower edge up, its y from the left one
static void clear_area(const float *a) {
    static backend::Program *plain = nullptr;
    if (!plain) {
        Combiner c;
        c.stage[0] = c.stage[1] = 0; // the vertices' color: none
        c.config = 1 | 1 << 12;
        plain = backend::program(fragment_source(c, backend::HLSL), {});
    }
    if (!plain) return;
    float wide = float(cur.surface->height);
    backend::Vertex v[6] = {};
    for (int i = 0; i < 6; i++) {
        int corner = "012213"[i] - '0';
        v[i].position[0] = 1 - (corner & 1 ? a[1] : a[3]) / 120, v[i].position[1] = 2 * (corner & 2 ? a[2] : a[0]) / wide - 1;
        v[i].position[2] = 0.5f, v[i].position[3] = 1;
    }
    open_scene();
    backend::draw(plain, cur.samplers, cur.uniforms, v, 6);
}

static void put_sign(const Plan &p) {
    static const Combiner plain = [] {
        Combiner c; // a texture in the vertices' color, twice: what nearly all of the game's own signs have, so there is nothing to compile
        c.stage[0] = c.stage[1] = 3u << 4 | 1u << 24 | 1u << 28;
        c.config = 1 | 1 << 12 | 1 << 17;
        return c;
    }();
    backend::Output output = cur.output;
    output.blend = true, output.blend_func = (output.blend_func & 0xFF000000) | 0x00710000;
    backend::Program *program = program_for(plain, output);
    if (!program) return;
    backend::Sampler samplers[backend::SAMPLERS] = {};
    samplers[0] = {p.sign, true};
    const float wide = float(cur.surface->height), across = float(backend::width(p.sign)), down = float(backend::height(p.sign));
    backend::Vertex v[6] = {};
    for (int i = 0; i < 6; i++) { // as in clear_area()
        const int corner = "012213"[i] - '0', x = corner & 2 ? 2 : 0, y = corner & 1 ? 3 : 1;
        v[i].position[0] = 1 - p.sign_to[y] / 120, v[i].position[1] = 2 * p.sign_to[x] / wide - 1, v[i].position[2] = 0.5f, v[i].position[3] = 1;
        v[i].tex0[0] = p.sign_from[x] / across, v[i].tex0[1] = p.sign_from[y] / down;
        v[i].color[0] = v[i].color[1] = v[i].color[2] = p.sign_light / 2, v[i].color[3] = 0.5f;
    }
    open_scene();
    backend::draw(program, samplers, cur.uniforms, v, 6);
}

void end_draw() {
    if (cur.skip || vertices.empty()) return;
    Plan plan;
    if (observed()) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, wide = float(cur.surface->height) / 2;
        for (auto &v : vertices) {
            float w = std::max(v.position[3], 1e-5f), x = (v.position[1] / w + 1) * wide, y = (1 - v.position[0] / w) * 120;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        uint32_t look = 0;
        if (observer->wants_look(cur.surface->height == 320))
            for (auto &v : vertices) look = look * 31 + hash_bytes(reinterpret_cast<const uint8_t *>(v.tex0), 8);
        plan = plan_for(x0, y0, x1, y1, uint32_t(vertices.size()), 0, look);
        for (auto &v : vertices) v.position[1] += plan.dx / wide * v.position[3], v.position[0] = v.position[0] * plan.high + raised(plan) * v.position[3];
    } else plan.skip = left_out();
    if (plan.clear && plan.first) clear_area(plan.area);
    if (!plan.skip) {
        open_scene();
        backend::Program *program = cur.program;
        if (may_be_plainer()) {
            auto of = [](const float &x) { return Range{x, x}; };
            Reached r{of(vertices[0].color[3]), of(vertices[0].tex0[0]), of(vertices[0].tex0[1]), {}};
            auto add = [](Range &to, float x) { to.low = std::min(to.low, x), to.high = std::max(to.high, x); };
            for (auto &v : vertices) add(r.alpha, v.color[3]), add(r.s, v.tex0[0]), add(r.t, v.tex0[1]);
            program = plainer_program(program, r, nullptr, false).usual;
        }
        backend::draw(program, cur.samplers, cur.uniforms, vertices.data(), uint32_t(vertices.size()), cur.test);
        if (plan.sign) put_sign(plan);
    }
    if (plan.clear && !plan.first) clear_area(plan.area);
    vertices.clear();
}

// ---- vertices by the GPU ----

static bool no_shapes = false;
void leave_shapes(bool leave) { no_shapes = leave; }

struct KnownShape {
    backend::Shape *shape = nullptr;
    uint8_t streams = 0, stream_of[12] = {}; // per attribute
    uint32_t strides[12] = {};
    std::string source; // while it is being compiled
    Reach reach, place;
};

// How far the attributes go that matter to `reach`, in the order of their numbers. False: more than there is room for
static bool measure(const Reach &reach, const ShapeDraw &d, uint32_t first, uint32_t count, Range to[4][4]) {
    int n = 0;
    for (uint32_t i = 0; i < std::min(d.attribute_count, 12u); i++) {
        const auto &a = d.attributes[i];
        if (!(reach.attributes >> i & 1) || !a.data) continue;
        if (n == 4 || a.count > 4) return false;
        Range *r = to[n++];
        for (int c = 0; c < 4; c++) r[c].low = r[c].high = c == 3 ? 1.0f : 0.0f; // what isn't given
        for (uint32_t v = 0; v < count; v++) {
            const uint8_t *p = a.data + size_t(first + v) * a.stride;
            for (uint32_t c = 0; c < a.count; c++) {
                float x;
                switch (a.type) {
                case 0: x = float(int8_t(p[c])); break;
                case 1: x = float(p[c]); break;
                case 2: x = float(int16_t(p[2 * c] | p[2 * c + 1] << 8)); break;
                default: std::memcpy(&x, p + 4 * c, 4);
                }
                if (!v) r[c].low = r[c].high = x;
                else r[c].low = std::min(r[c].low, x), r[c].high = std::max(r[c].high, x);
            }
        }
    }
    return true;
}

// the program for this draw, translated if it is new
static KnownShape *shape_for(const ShapeDraw &d, const uint8_t *streams[12]) {
    using Layout = std::array<uint16_t, 24>; // stream and offset of each attribute, then the streams' strides
    static std::map<std::pair<ShapeKey, Layout>, KnownShape> known;
    static uint32_t version = ~0u, hash = 0;
    if (version != vs_version) {
        version = vs_version;
        hash = hash_bytes(reinterpret_cast<const uint8_t *>(vs.code), vs_length * 4) ^ hash_bytes(reinterpret_cast<const uint8_t *>(vs.swizzle), sizeof vs.swizzle) * 31;
    }
    ShapeKey k;
    k.program = hash, k.entry = regs[VS_ENTRY] & 0xFFFF, k.booleans = vs.b;
    std::memcpy(k.loops, vs.i, sizeof k.loops);
    k.attribute_count = uint8_t(std::min(d.attribute_count, 12u));
    k.inputs[0] = regs[VS_INPUT_CONFIG] & 0xF, k.inputs[1] = regs[VS_INPUT_MAP_LO], k.inputs[2] = regs[VS_INPUT_MAP_HI];
    k.outputs[0] = regs[VS_OUTPUT_MASK] & 0xFFFF, k.outputs[1] = regs[VS_OUTPUT_COUNT] & 7;
    for (uint32_t i = 0; i < k.outputs[1]; i++) k.outputs[2 + i] = regs[VS_OUTPUT_MAP + i];
    float a = cur.depth_offset, b = cur.depth_offset - cur.depth_scale; // the depths of z = 0 and z = -w
    if (cur.test.compare != 1 || cur.test.write || cur.combiner.fog())
        if (std::min(a, b) < 0 || std::max(a, b) > 1) k.options |= DEPTH_CLAMP;
    if (cur.left > -1 || cur.right < 1 || cur.bottom > -1 || cur.top < 1) k.options |= BOUNDS;

    // attributes less than a stride apart are one stream: the vertices of one array
    KnownShape made;
    uint32_t strides[12];
    Layout layout{};
    backend::Attribute attributes[12];
    int used = 0;
    for (uint32_t i = 0; i < k.attribute_count; i++) {
        const auto &from = d.attributes[i];
        if (!from.data) continue;
        k.attributes[i] = uint8_t(1 + (from.type | (from.count - 1) << 2));
        uint32_t s = 0;
        for (; s < made.streams; s++)
            if (strides[s] == from.stride && std::abs(from.data - streams[s]) < std::max<ptrdiff_t>(from.stride, 1)) break;
        if (s == made.streams) streams[s] = from.data, strides[s] = from.stride, made.streams++;
        streams[s] = std::min(streams[s], from.data);
        made.stream_of[i] = uint8_t(s);
    }
    for (uint32_t i = 0; i < k.attribute_count; i++) {
        const auto &from = d.attributes[i];
        if (!from.data) continue;
        uint32_t s = made.stream_of[i], offset = uint32_t(from.data - streams[s]);
        if (!from.stride || offset >= from.stride) return nullptr;
        attributes[used++] = {uint8_t(i), uint8_t(s), uint8_t(offset), uint8_t(from.type), uint8_t(from.count)};
        layout[i] = uint16_t(s << 8 | offset);
    }
    for (uint32_t s = 0; s < made.streams; s++) layout[12 + s] = uint16_t(strides[s]), made.strides[s] = strides[s];
    auto [it, fresh] = known.try_emplace({k, layout}, made);
    if (!fresh && it->second.source.empty()) return &it->second;

    int64_t t = now_us();
    const char *why = nullptr;
    std::string source = fresh ? shape_source(k, vs, backend::HLSL, &why, &it->second.reach, &it->second.place) : it->second.source;
    if (fresh && !why && new_program) new_program(shape_source(k, vs, false, &why), true);
    // the processor does these vertices until it is there
    if (!why && !checking && !backend::shape_ready(source)) {
        it->second.source = std::move(source);
        return nullptr;
    }
    it->second.source.clear();
    uint8_t steps[12];
    for (int s = 0; s < made.streams; s++) steps[s] = uint8_t(strides[s]);
    if (!why) it->second.shape = backend::shape(source, attributes, used, steps, made.streams);
    LOG("gpu: vertex program %08x at %u: %s", k.program, k.entry, why ? why : it->second.shape ? "on the GPU" : "can't be made");
    if (!why && !it->second.shape) LOG("%s", source.c_str());
    costs.pipelines++, costs.pipeline_ns += (now_us() - t) * 1000;
    return &it->second;
}

static bool draw_shape_as_planned(const ShapeDraw &d);

// Yo-kai Watch 2's flat draws: places as three floats, a matrix (constants 8 to 10), then one to clip space (0 and 1)
static bool box_of(const ShapeDraw &d, float *box, uint32_t *look) {
    const auto &a = d.attributes[0];
    if (!a.data || a.type != 3 || a.count < 2 || !observer->wants_draw(cur.surface->height == 320, d.count, cur.combiner.fog())) return false;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    bool closer = observer->wants_look(cur.surface->height == 320);
    for (uint32_t i = 0; i < d.count; i++) {
        uint32_t v = !d.indices ? d.first + i : d.wide ? load16(d.indices + 2 * i) : d.indices[i];
        float p[3] = {};
        std::memcpy(p, a.data + size_t(v) * a.stride, a.count * 4);
        float x = vs.f[8].v[0] * p[0] + vs.f[8].v[1] * p[1] + vs.f[8].v[2] * p[2] + vs.f[8].v[3], y = vs.f[9].v[0] * p[0] + vs.f[9].v[1] * p[1] + vs.f[9].v[2] * p[2] + vs.f[9].v[3];
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        for (uint32_t k = 1; closer && k < d.attribute_count && k < 12; k++)
            if (const auto &b = d.attributes[k]; b.data) *look = *look * 31 + hash_bytes(b.data + size_t(v) * b.stride, (b.type == 3 ? 4 : b.type == 2 ? 2 : 1) * b.count);
    }
    float high = float(cur.surface->height) / 2; // to the screen's pixels, whatever the game counts in
    box[0] = (x0 * vs.f[1].v[0] + vs.f[1].v[3] + 1) * high, box[2] = (x1 * vs.f[1].v[0] + vs.f[1].v[3] + 1) * high;
    box[1] = (1 - y0 * vs.f[0].v[1] - vs.f[0].v[3]) * 120, box[3] = (1 - y1 * vs.f[0].v[1] - vs.f[0].v[3]) * 120;
    return true;
}

bool draw_shape(const ShapeDraw &d) {
    if (no_shapes) return false;
    if (cur.skip) return true;
    float box[4];
    uint32_t look = 0;
    auto output = cur.output;
    auto *program = cur.program;
    if (!observed() || !box_of(d, box, &look)) {
        if (left_out() || draw_shape_as_planned(d)) return true;
        return cur.output = output, cur.program = program, false;
    }
    Plan plan = plan_for(box[0], box[1], box[2], box[3], d.count, std::atan2(vs.f[9].v[0], vs.f[8].v[0]), look);
    if (!plan.skip) {
        float times = cur.ax, up = cur.bx, across = cur.by;
        if (plan.clear && plan.first) clear_area(plan.area);
        cur.ax *= plan.high, cur.bx = up * plan.high + raised(plan), cur.by += plan.dx / (float(cur.surface->height) / 2);
        bool drawn = draw_shape_as_planned(d);
        cur.ax = times, cur.bx = up, cur.by = across;
        if (!drawn) return cur.output = output, cur.program = program, false; // the processor's vertices then: end_draw() asks again
        if (plan.sign) put_sign(plan);
    }
    if (plan.clear && (!plan.first || plan.skip)) clear_area(plan.area);
    return true;
}

// Whether all of a model is on the far side of one edge of the picture, or behind the eye: by the corners of the box around it. The game
// leaves out most of what isn't seen itself, but by larger pieces
static bool out_of_sight(const KnownShape &k, KeptMesh &m, const ShapeDraw &d) {
    const Reach &place = k.place;
    if (!place.straight || !place.attributes || (place.attributes & (place.attributes - 1))) return false; // a single one that has data
    int number = 0;
    while (!(place.attributes >> number & 1)) number++;
    if (uint32_t(number) >= std::min(d.attribute_count, 12u) || !d.attributes[number].data) return false;
    if (m.place_of != &k) {
        Range all[4][4];
        if (!measure(place, d, m.first, m.vertices, all)) return false;
        std::copy_n(all[0], 4, m.box), m.place_of = &k;
    }
    uint32_t past = 63; // the edges that all corners so far are past
    for (int corner = 0; corner < 8 && past; corner++) {
        Range at[12][4];
        for (int c = 0; c < 4; c++) at[number][c].low = at[number][c].high = c < 3 && corner >> c & 1 ? m.box[c].high : m.box[c].low;
        if (m.box[3].low != m.box[3].high) return false;
        const Reached r = how_far(place, vs.f, at);
        const float x = r.alpha.low, y = r.s.low, z = r.t.low, w = r.fourth.low, across = x * cur.ax + w * cur.bx, up = y * cur.ay + w * cur.by;
        past &= uint32_t(across < cur.left * w) | uint32_t(across > cur.right * w) << 1 | uint32_t(up < cur.bottom * w) << 2 | uint32_t(up > cur.top * w) << 3 | uint32_t(z > 0) << 4 | uint32_t(z + w < 0) << 5;
    }
    return past;
}

static bool mesh_checked = false, meshes_full = false; // in this list; no more room
static uint32_t meshes_dropped = 0, meshes_paused = 0; // the list they were last dropped in; none are kept before this one
static uint32_t hash_of(const KeptMesh &m) {
    uint32_t h = 0;
    for (uint32_t i = 0; i < m.range_count; i++) h = h * 31 + hash_bytes(m.ranges[i].data, m.ranges[i].bytes);
    return h;
}
// once in a list: those of the last scene are dropped with all the others when room runs out
static void tidy_meshes() {
    mesh_checked = false;
    if (meshes_full) {
        end_scene();
        backend::forget_meshes();
        for (auto &[key, m] : kept_meshes) m.mesh = nullptr;
        meshes_full = false;
        // full again already: this scene has more than there is room for, and copying it over and over is worse
        if (meshes_paused < list && list - meshes_dropped < 240) meshes_paused = list + 1200;
        meshes_dropped = list;
    }
    if (list % 256 == 0) std::erase_if(kept_meshes, [](const auto &m) { return list - m.second.used > 600; }); // their memory stays until then
}

static bool draw_shape_as_planned(const ShapeDraw &d) {
    const uint8_t *streams[12];
    KnownShape *k = shape_for(d, streams);
    if (!k || !k->shape || !k->streams) return false;
    backend::Program *program = program_for(cur.combiner, cur.output, k->shape);
    if (!program) return false;

    static backend::ShapeUniforms u;
    static_assert(sizeof u.c == sizeof vs.f);
    auto set_uniforms = [&] {
        std::memcpy(u.c, vs.f, sizeof u.c), std::memcpy(u.f, d.constant, sizeof u.f);
        for (int i = 0; i < 3 && cur.combiner.fog() && u.c[7][1] != 0; i++) eye[i] = u.c[7][i]; // some programs leave it empty
        if (new_draw) new_draw(cur.surface->width, cur.test.stencil.on, u.c);
        u.view[0] = cur.ax, u.view[1] = cur.bx, u.view[2] = cur.ay, u.view[3] = cur.by;
        u.range[0] = cur.depth_scale, u.range[1] = cur.depth_offset;
        if (cur.test.compare == 1 && !cur.test.write && !cur.combiner.fog()) u.range[0] = 0, u.range[1] = 0.5f; // no depth here
        u.bounds[0] = cur.left, u.bounds[1] = cur.right, u.bounds[2] = cur.bottom, u.bounds[3] = cur.top;
    };
    auto cull = cur.cull == 1 ? backend::Cull::KeepClockwise : cur.cull == 2 ? backend::Cull::KeepCounterclockwise : backend::Cull::None;

    // the same vertices as in an earlier picture?
    MeshKey key{};
    size_t at = 0;
    auto word = [&](uintptr_t x) { key[at++] = uint32_t(x ^ uint64_t(x) >> 32); };
    word(uintptr_t(d.indices)), word(d.indices ? 0 : d.first), word(d.count), word((regs[PRIMITIVE_CONFIG] >> 8 & 3) | uint32_t(d.wide) << 2 | uint32_t(k->streams) << 3);
    for (int s = 0; s < k->streams; s++) word(uintptr_t(streams[s])), word(k->strides[s]);
    KeptMesh &kept = kept_meshes[key];
    uint32_t used_before = kept.used;
    kept.used = list;
    auto best = [&](bool twice) { // the programs for them: plainer ones, if it comes to the same
        const Programs as_it_is{nullptr, program};
        if (!k->reach.known || !may_be_plainer()) return as_it_is;
        if (kept.reach_of != k && measure(k->reach, d, kept.first, kept.vertices, kept.reaches)) kept.reach_of = k;
        if (kept.reach_of != k) return as_it_is;
        Range attributes[12][4];
        int n = 0;
        for (uint32_t i = 0; i < std::min(d.attribute_count, 12u); i++) {
            if (!(k->reach.attributes >> i & 1)) continue;
            if (d.attributes[i].data) std::copy_n(kept.reaches[n++], 4, attributes[i]);
            else for (int c = 0; c < 4; c++) attributes[i][c].low = attributes[i][c].high = d.constant[i].v[c];
        }
        return plainer_program(program, how_far(k->reach, vs.f, attributes), k->shape, twice);
    };
    if (kept.mesh && !kept.written) {
        // trusted until something is written there, but looked at again now and then, as textures are
        bool good = true;
        if (list - kept.checked >= 300 && !mesh_checked) {
            mesh_checked = true, kept.checked = list;
            good = hash_of(kept) == kept.hash;
            if (!good) report.stale_meshes++;
        }
        if (good) {
            set_uniforms();
            if (d.count >= 60 && out_of_sight(*k, kept, d)) return report.unseen++, true;
            open_scene();
            const Programs chosen = best(d.count >= 120); // a few triangles don't hide much of each other
            backend::DepthTest test = cur.test;
            if (chosen.first) backend::draw(chosen.first, cur.samplers, cur.uniforms, k->shape, u, kept.mesh, test, cull), test.compare = 2, test.write = false;
            backend::draw(chosen.usual, cur.samplers, cur.uniforms, k->shape, u, kept.mesh, test, cull);
            report.shapes++, report.kept++;
            return true;
        }
        kept.written = true;
    }
    kept.reach_of = kept.place_of = nullptr;
    bool keep = false;
    if (kept.written) kept.written = false, kept.mesh = nullptr, kept.range_count = 0, kept.changes++;
    else keep = kept.range_count && used_before != list && kept.changes < 4 && list >= meshes_paused; // seen before, and unchanged since

    // which vertices, from the first to the last one used
    uint32_t first = d.first, last = d.first + d.count - 1;
    auto index = [&](uint32_t i) -> uint32_t { return !d.indices ? d.first + i : d.wide ? load16(d.indices + 2 * i) : d.indices[i]; };
    if (d.indices) {
        first = ~0u, last = 0;
        for (uint32_t i = 0; i < d.count; i++) {
            uint32_t v = index(i);
            first = std::min(first, v), last = std::max(last, v);
        }
    }
    if (last - first > 0xFFFF) return false;
    kept.first = first, kept.vertices = last - first + 1;
    static std::vector<uint16_t> list_of;
    uint32_t topology = regs[PRIMITIVE_CONFIG] >> 8 & 3;
    if (topology == 1 || topology == 2) { // strips and fans, as triangles
        if (d.count < 3) return true;
        list_of.resize((d.count - 2) * 3);
        uint32_t two[2] = {index(0), index(1)};
        for (uint32_t i = 2; i < d.count; i++) {
            uint32_t v = index(i);
            list_of[3 * i - 6] = uint16_t(two[0] - first), list_of[3 * i - 5] = uint16_t(two[1] - first), list_of[3 * i - 4] = uint16_t(v - first);
            two[topology == 1 ? i & 1 : 1] = v;
        }
    } else {
        list_of.resize(d.count / 3 * 3);
        for (uint32_t i = 0; i < list_of.size(); i++) list_of[i] = uint16_t(index(i) - first);
    }
    if (list_of.empty()) return true;

    set_uniforms();
    backend::ShapeInput in{};
    for (int s = 0; s < k->streams; s++) in.streams[s] = nullptr;
    for (uint32_t i = 0; i < std::min(d.attribute_count, 12u); i++)
        if (d.attributes[i].data) in.streams[k->stream_of[i]] = streams[k->stream_of[i]] + size_t(first) * d.attributes[i].stride;
    in.vertices = last - first + 1, in.indices = list_of.data(), in.count = uint32_t(list_of.size());
    if (!kept.range_count) { // where to watch for changes
        auto add = [&](const uint8_t *data, uint32_t bytes) {
            uint32_t guest;
            if (!mem::guest_address(data, &guest)) return false;
            kept.ranges[kept.range_count++] = {physical(guest), bytes, data};
            return true;
        };
        bool known = !d.indices || add(d.indices, d.count * (d.wide ? 2 : 1));
        for (int s = 0; s < k->streams && known; s++) known = in.streams[s] && add(in.streams[s], in.vertices * std::max(k->strides[s], 1u));
        if (!known) kept.range_count = 0;
    }
    open_scene();
    if (keep) {
        kept.mesh = backend::mesh(in, k->shape);
        if (kept.mesh) kept.hash = hash_of(kept), kept.checked = list;
        else meshes_full = true; // begin_list() makes room
    }
    program = best(false).usual;
    if (kept.mesh) backend::draw(program, cur.samplers, cur.uniforms, k->shape, u, kept.mesh, cur.test, cull);
    else backend::draw(program, cur.samplers, cur.uniforms, k->shape, u, in, cur.test, cull);
    report.shapes++;
    return true;
}

void flush() { end_scene(); }

bool memory_fill(uint32_t start, uint32_t end, uint32_t value, uint32_t control) {
    if (mode == Mode::Off || !start || end <= start) return false;
    apply_writes();
    uint32_t p = physical(start), size = end - start;
    texture_memory_written(p, size);
    for (auto &s : surfaces) {
        if (!s->overlaps(p, size)) continue;
        if (open == s.get()) end_scene();
        // the game's memory has been filled already
        s->drawn = false, s->stale = true;
        s->cleared = p <= s->address && p + size >= s->address + s->bytes() && ((control >> 8 & 3) == 2) == (s->format == FB_RGBA8);
        uint8_t bytes[4] = {uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24)};
        Rgba c = fb_decode(s->format, bytes);
        s->color = uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16 | uint32_t(c.a) << 24;
    }
    for (auto &d : depths) {
        if (!d->overlaps(p, size)) continue;
        if (open_depth == d.get()) end_scene();
        uint32_t width = control >> 8 & 3, bpp = width == 2 ? 4 : width == 0 ? 2 : 3;
        d->drawn = false, d->stale = true;
        d->cleared = p <= d->address && p + size >= d->address + d->bytes() && bpp == d->bpp();
        d->clear = d->format == 0 ? float(value & 0xFFFF) / 65535.0f : float(value & 0xFFFFFF) / 16777215.0f;
        d->clear_stencil = d->format == 3 ? uint8_t(value >> 24) : uint8_t(0);
    }
    return true;
}

// called before memory_fill, which tells the surfaces
bool defers_fill(uint32_t start, uint32_t end, uint32_t value, uint32_t control) {
    if (mode == Mode::Off) return false;
    apply_writes();
    Fill f{physical(start), end - start, value, (control >> 8 & 3) == 2 ? 4u : (control >> 8 & 3) == 0 ? 2u : 3u};
    bool known = std::find(depth_buffers.begin(), depth_buffers.end(), f.p) != depth_buffers.end() ||
                 std::any_of(surfaces.begin(), surfaces.end(), [&](auto &s) { return s->address == f.p; });
    // what this one covers of the others is never needed; both screens are often drawn in the same memory
    static std::vector<Fill> left; // keeps its memory: several times a picture
    left.clear();
    for (const Fill &old : fills) {
        uint32_t end_old = old.p + old.size, end_new = f.p + f.size;
        if (old.p >= end_new || f.p >= end_old) {
            left.push_back(old);
            continue;
        }
        if (old.p < f.p) left.push_back({old.p, f.p - old.p, old.value, old.width});
        if (end_old > end_new) left.push_back({end_new, end_old - end_new, old.value, old.width});
        if ((f.p - old.p) % old.width || (end_new - old.p) % old.width) { // cuts a pixel: rare enough to just do it
            left = fills;
            fills.clear(), std::swap(fills, left);
            settle_fills(f.p, f.size);
            left = fills;
            break;
        }
    }
    std::swap(fills, left);
    if (!known || f.size % f.width) return false;
    fills.push_back(f), report.fills++;
    return true;
}

void flushed(uint32_t address, uint32_t size) {
    if (mode == Mode::Off || !size) return;
    std::lock_guard lk(written_lock);
    flushed_ranges.emplace_back(physical(address), size);
}

// a program for texture 0 as it is, with its own alpha or with k[0][3]
static backend::Program *copying(bool alpha) {
    static backend::Program *programs[2] = {};
    if (!programs[alpha]) {
        Combiner c;
        c.stage[0] = 3, c.stage[1] = alpha ? 3 : 0xE;
        c.config = 1 | 1 << 12 | 1 << 17;
        programs[alpha] = backend::program(fragment_source(c, backend::HLSL), {});
    }
    return programs[alpha];
}

// The picture of `from` to a part of another, made smaller if that is. For what the game does with the 3DS's own
// copies, which would otherwise go through its memory: reading the picture back, and making a texture of it again
static bool copy_picture(Surface &from, Surface *to, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    backend::Program *copy = copying(true);
    if (!to || !copy || to->resized() || from.overlaps(to->address, to->bytes())) return false;
    end_scene();
    if (!to->drawn) {
        read_range(to->address, to->bytes()); // others drawn there
        if (w != to->width || h != to->height) load(*to);
    }
    for (auto &s : surfaces)
        if (s.get() != to && s->overlaps(to->address, to->bytes())) s->stale = true, s->drawn = s->cleared = false;
    for (auto &d : depths)
        if (d->overlaps(to->address, to->bytes())) d->stale = true, d->drawn = d->cleared = false;
    texture_memory_written(to->address, to->bytes());
    backend::Sampler samplers[backend::SAMPLERS];
    samplers[0] = {from.picture(), w != from.width || from.resized(), backend::CLAMP, backend::CLAMP}; // linear: the average of four
    backend::Uniforms u{};
    backend::Vertex v[6] = {};
    for (int i = 0; i < 6; i++) {
        int corner = "012213"[i] - '0';
        bool right = corner & 1, top = corner & 2; // the top is the first row
        v[i].position[0] = 2 * float(right ? x + w : x) / float(to->width) - 1;
        v[i].position[1] = 1 - 2 * float(top ? y : y + h) / float(to->height);
        v[i].position[2] = 0.5f, v[i].position[3] = 1;
        v[i].tex0[0] = right ? 1.0f : 0.0f, v[i].tex0[1] = top ? 0.0f : 1.0f, v[i].tex0[2] = 1;
    }
    backend::begin(to->image);
    backend::draw(copy, samplers, u, v, 6);
    {
        Timer t{report.wait_us};
        backend::end();
    }
    passes++, report.copied++;
    to->moved = nullptr;
    to->stale = to->cleared = false, to->drawn = true, to->used = from.used = list;
    return true;
}

// Yo-kai Watch 2 blurs the screen when a battle begins. It copies the picture to the end of a texture with sides of a
// power of two, by lines of tiles
bool texture_copy(uint32_t in, uint32_t out, uint32_t size, uint32_t in_gap, uint32_t out_width, uint32_t out_gap) {
    if (mode != Mode::On) return false;
    if (leaving_out()) return true;
    apply_writes();
    Surface *from = nullptr;
    for (auto &s : surfaces)
        if (s->drawn && s->address == physical(in) && s->bytes() == size) from = s.get();
    if (!from || in_gap) return false;
    uint32_t across = 8 * fb_bpp(from->format), line = out_width + out_gap; // the bytes of a pixel's column in a line of tiles
    uint32_t w = line / across, h = 8;
    while (h < from->height) h *= 2;
    if (out_width != from->width * across || line % across || w < from->width || w > 1024 || h > 1024 || !power_of_two(w, h)) return false;
    uint32_t x = w - from->width, y = h - from->height, before = y / 8 * line + x * across;
    // if the texture turns out to be another, this one's picture goes to the game's memory, as any does
    uint32_t address = physical(out) - before;
    if (x % 8 || y % 8 || address % 128 || !phys(address, h / 8 * line)) return false;
    return copy_picture(*from, surface_for(address, w, h, from->format), x, y, from->width, from->height);
}

bool display_transfer(uint32_t in, uint32_t out, uint32_t in_w, uint32_t in_h, uint32_t out_w, uint32_t out_h, uint32_t flags) {
    if (mode == Mode::Off) return false;
    if (eyes.dropped) return true;
    apply_writes();
    end_scene();
    uint32_t p = physical(in);
    Surface *from = nullptr;
    for (auto &s : surfaces)
        if (s->drawn && s->address == p && s->width == in_w && s->height == in_h) from = s.get();
    if (from && mode == Mode::Verify) compare(*from, "frame");
    // from tiles to tiles, half as wide and high: the smaller copies of a texture
    if (from && mode == Mode::On && flags == (0x02000020 | from->format << 8 | from->format << 12) && out_w == in_w && out_h == in_h && in_w % 16 == 0 && in_h % 16 == 0)
        return copy_picture(*from, surface_for(physical(out), in_w / 2, in_h / 2, from->format), 0, 0, in_w / 2, in_h / 2);
    bool to_lcd = !(flags & 2) && !(flags & 0x20) && (flags >> 12 & 7) <= 1;
    if (!from || !to_lcd) return false; // through the game's memory
    uint32_t across = flags >> 24 & 3 ? 2 : 1, down = (flags >> 24 & 3) == 2 ? 2 : 1;
    // the screens are scanned out sideways: the picture's rows are the screen's columns
    int w = int(from->resized() ? from->down : in_h / down), h = int(from->resized() ? from->across : in_w / across);
    Picture kind = observer && mode == Mode::On && (in_h == 320 || in_h == 400) ? observer->done(in_h == 320) : Picture{};
    if (in_h == 320 || in_h == 400) scenery[in_h == 320] = false;
    if (in_h == 400 && top_done) top_done(report);
    bool layer = kind.layer;
    const int screen = in_h == 320;
    struct AtEnd { // whatever way this one goes
        int screen;
        ~AtEnd() {
            if ((screen == 0 || screen == 1) && wanted_detail[screen] != detail_now[screen]) change_detail(screen);
        }
    } at_end{in_h == 320 || in_h == 400 ? screen : -1};
    if (kind.hold && last_shown[screen]) {
        std::lock_guard lk(lcd_lock);
        return lcds[out].same = last_shown[screen], true;
    }
    // One of the size it is wanted in is shown as it is, on its side: no copy. The one that was shown longest ago takes its place
    if (from->resized() && kind.kept < 0 && (flags & 1) && !from->moved && mode == Mode::On) {
        Image *instead = nullptr;
        int slot;
        {
            std::lock_guard lk(lcd_lock);
            Lcd &l = lcds[out];
            if (l.images[2] && l.latest != 2) retire(l.images[2]), l.images[2] = nullptr; // from when they were copied
            slot = l.next % 2, instead = l.images[slot];
            if (instead && (backend::width(instead) != int(from->across) || backend::height(instead) != int(from->down))) retire(instead), instead = l.images[slot] = nullptr;
        }
        if (!instead && (instead = create(backend::Kind::Target, from->across, from->down))) backend::is_of_screen(instead, screen);
        if (instead) {
            std::lock_guard lk(lcd_lock);
            Lcd &l = lcds[out];
            l.images[slot] = from->moved = from->image, from->image = instead;
            l.layers[slot] = layer, l.latest = slot, l.next = slot ^ 1, l.same = nullptr, last_shown[screen] = l.images[slot];
            return true;
        }
    }
    if (kind.coarse) w = int(in_h), h = 240;
    backend::Program *copy = copying(layer);
    Image *image = nullptr;
    int slot;
    {
        std::lock_guard lk(lcd_lock);
        Lcd &l = kind.kept >= 0 ? set_apart[kind.kept] : lcds[out];
        slot = l.next;
        image = l.images[slot];
    }
    if (!image || backend::width(image) != w || backend::height(image) != h) {
        retire(image);
        image = create(backend::Kind::Target, uint32_t(w), uint32_t(h));
    }
    if (!image || !copy) return false;
    backend::Sampler samplers[backend::SAMPLERS];
    samplers[0] = {from->picture(), across * down > 1 || from->resized(), backend::CLAMP, backend::CLAMP}; // linear: averages the pixels it shrinks
    backend::Uniforms u{};
    u.k[0][3] = 1;
    backend::Vertex v[6] = {};
    for (int i = 0; i < 6; i++) {
        int corner = "012213"[i] - '0';
        bool right = corner & 1, top = corner & 2;
        v[i].position[0] = right ? 1.0f : -1.0f, v[i].position[1] = top ? 1.0f : -1.0f;
        v[i].position[2] = 0.5f, v[i].position[3] = 1;
        v[i].tex0[0] = top ? 1.0f : 0.0f, v[i].tex0[1] = right == !(flags & 1) ? 1.0f : 0.0f, v[i].tex0[2] = 1;
    }
    backend::begin(image);
    backend::draw(copy, samplers, u, v, 6);
    {
        Timer t{report.wait_us};
        backend::end();
    }
    passes++;
    std::lock_guard lk(lcd_lock);
    Lcd &l = kind.kept >= 0 ? set_apart[kind.kept] : lcds[out];
    // Nobody is told of what is set apart: the game has two buffers a screen, in turn, and what this one had is older than what is shown
    if (kind.kept >= 0) lcds[out].same = last_shown[in_h == 320];
    else l.same = nullptr, last_shown[in_h == 320] = image;
    l.images[slot] = image, l.layers[slot] = layer, l.latest = slot, l.next = (slot + 1) % (kind.kept >= 0 ? 2 : 3);
    return mode != Mode::Verify; // Verify: the game's memory gets its picture too
}

void before_cpu_read(uint32_t address, uint32_t size) {
    if (mode == Mode::Off || !size) return;
    apply_writes();
    read_range(physical(address), size);
}

void invalidate(uint32_t address, uint32_t size) {
    if (mode == Mode::Off || !size) return;
    {
        std::lock_guard lk(written_lock);
        written_ranges.emplace_back(physical(address), size);
    }
    if (mode == Mode::Verify) return; // the software rasterizer's own copies to the screens
    std::lock_guard lk(lcd_lock);
    if (auto it = lcds.find(address); it != lcds.end()) it->second.latest = -1, it->second.same = nullptr;
}

void vblank() { perf_vita::vblanks++; }
SDL_GPUTexture *top_frame(int *, int *) { return nullptr; }
SDL_GPUTexture *lcd_frame(uint32_t, int *, int *) { return nullptr; }

bool is_layer(const backend::Image *picture) {
    std::lock_guard lk(lcd_lock);
    for (auto &[address, l] : lcds)
        for (int i = 0; i < 3; i++)
            if (l.images[i] == picture) return l.layers[i];
    return false;
}

Image *kept(int number) {
    std::lock_guard lk(lcd_lock);
    const Lcd &l = set_apart[number];
    return l.latest < 0 ? nullptr : l.images[l.latest];
}

bool present_lcd(int screen, uint32_t address, void (*)(int, SDL_GPUTexture *, int, int)) {
    if (mode == Mode::Off || !show_picture) return false;
    std::unique_lock lk(lcd_lock);
    auto it = lcds.find(address);
    if (it == lcds.end() || (it->second.latest < 0 && !it->second.same)) return false;
    Image *latest = it->second.same ? it->second.same : it->second.images[it->second.latest];
    lk.unlock();
    show_picture(screen, latest);
    return mode != Mode::Verify; // then the game's memory has the other renderer's picture
}

} // namespace pica::gpu
