// Guest memory for 32-bit hosts: replaces runtime/src/memory.cpp, which reserves 4 GiB.
//
// Each part of the 3DS address map the game uses is one contiguous host block (an arena), so host
// pointers into guest memory stay valid across MiB boundaries, as the renderer and services
// expect. recomp_page (recomp.h) maps guest MiBs to arenas. Regions that grow (heap, linear heap)
// are reserved at their full size the first time they're used.
//
// Unlike the 4 GiB version, a stray access inside an arena to a page the game hasn't committed
// doesn't fault; one outside every arena does.
#include "memory.h"
#include "memory_paged.h"

#include "log.h"
#include "recomp.h"

#include <algorithm>
#include <bitset>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#ifdef __vita__
#include <psp2/kernel/sysmem.h>
#endif

uintptr_t recomp_page[1u << (32 - RECOMP_PAGE_SHIFT)];

namespace mem {
namespace {
uintptr_t *shared = nullptr; // the same table again, in the game's own file
constexpr uint64_t SPACE = uint64_t(1) << 32;
constexpr uint32_t MIB = 1u << RECOMP_PAGE_SHIFT;

struct Reserve {
    uint32_t start, size;
};
// An old 3DS application has 64 MiB for its heap and linear heap together (APPMEMALLOC, see
// kernel::init). The split is the game's choice, so each can hold all of it
constexpr Reserve RESERVES[] = {
    {HEAP_BASE, 64 * MIB},
    // the main thread's stack, which starts at 0x10000000 and grows down, and after it the shared memory blocks
    // (kernel.h, next_shared). In one: see RECOMP_HOST_BY
    {0x0FF00000, 9 * MIB},
    {LINEAR_BASE, 64 * MIB},
};

struct Arena {
    uint32_t start, size;
    uint8_t *host;
};
std::vector<Arena> arenas;
std::unique_ptr<std::bitset<SPACE / PAGE>> committed; // one bit per guest page

uint8_t *host_alloc(uint32_t size) {
#ifdef __vita__
    SceUID id = sceKernelAllocMemBlock("clockwork_guest", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, nullptr);
    void *base = nullptr;
    if (id < 0 || sceKernelGetMemBlockBase(id, &base) < 0) return nullptr;
    return static_cast<uint8_t *>(base);
#else
    return static_cast<uint8_t *>(std::calloc(size, 1)); // the host tests (vita/tests)
#endif
}

Arena *arena_at(uint32_t addr) {
    for (Arena &a : arenas)
        if (addr - a.start < a.size) return &a;
    return nullptr;
}

void add_arena(uint32_t addr, uint32_t size) {
    uint32_t start = addr & ~(MIB - 1);
    uint64_t end = (uint64_t(addr) + size + MIB - 1) & ~uint64_t(MIB - 1);
    for (const Reserve &r : RESERVES)
        if (addr - r.start < r.size) start = r.start, end = std::max<uint64_t>(end, uint64_t(r.start) + r.size);
    for (const Arena &a : arenas)
        if (start < uint64_t(a.start) + a.size && a.start < end)
            fatal("guest memory %08x+%08x runs into the block at %08x+%08x", addr, size, a.start, a.size);
    Arena a{start, uint32_t(end - start), nullptr};
    a.host = host_alloc(a.size);
    if (!a.host) fatal("not enough memory for guest %08x+%08x (%u MiB)", a.start, a.size, a.size / MIB);
    for (uint32_t m = 0; m < a.size; m += MIB) recomp_page[(start + m) >> RECOMP_PAGE_SHIFT] = uintptr_t(a.host) - start;
    // A register may point just past a block, or just before it, and an offset lead back into it: the pages
    // beside it have its entry too (RECOMP_HOST_BY), but for the first one, where null pointers go
    for (uint32_t beside : {(start >> RECOMP_PAGE_SHIFT) - 1, uint32_t(end >> RECOMP_PAGE_SHIFT)})
        if (beside && beside < SPACE / MIB && !recomp_page[beside]) recomp_page[beside] = uintptr_t(a.host) - start;
    if (shared) std::memcpy(shared, recomp_page, sizeof recomp_page);
    arenas.push_back(a);
    LOG("guest memory %08x+%08x at %p", a.start, a.size, static_cast<void *>(a.host));
}

void check_range(uint32_t addr, uint32_t size) {
    if (addr % PAGE || size % PAGE || uint64_t(addr) + size > SPACE)
        fatal("bad memory range %08x+%08x", addr, size);
}
} // namespace

void share_pages(uintptr_t *table) { std::memcpy(shared = table, recomp_page, sizeof recomp_page); }

void init() {
    committed = std::make_unique<std::bitset<SPACE / PAGE>>();
    for (const Reserve &r : RESERVES) add_arena(r.start, r.size); // all before the game runs: RECOMP_PAGE_FIXED
}

void commit(uint32_t addr, uint32_t size) {
    check_range(addr, size);
    if (!size) return;
    if (!arena_at(addr)) add_arena(addr, size);
    const Arena &a = *arena_at(addr);
    if (uint64_t(addr) + size > uint64_t(a.start) + a.size)
        fatal("guest memory %08x+%08x outgrows its block (%08x+%08x)", addr, size, a.start, a.size);
    for (uint64_t p = addr; p < uint64_t(addr) + size; p += PAGE) {
        if (committed->test(size_t(p / PAGE))) continue;
        std::memset(ptr(uint32_t(p)), 0, PAGE);
        committed->set(size_t(p / PAGE));
    }
}

void decommit(uint32_t addr, uint32_t size) {
    check_range(addr, size);
    for (uint64_t p = addr; p < uint64_t(addr) + size; p += PAGE) committed->reset(size_t(p / PAGE));
}

bool is_committed(uint32_t addr) { return committed->test(addr / PAGE); }

uint8_t *ptr(uint32_t addr) { return RECOMP_HOST(addr); }

uint32_t read32(uint32_t addr) { return rd32(addr); }

void write32(uint32_t addr, uint32_t value) { wr32(addr, value); }

bool guest_address(const void *host, uint32_t *out) {
    auto p = static_cast<const uint8_t *>(host);
    for (const Arena &a : arenas)
        if (p >= a.host && p < a.host + a.size) {
            *out = a.start + uint32_t(p - a.host);
            return true;
        }
    return false;
}

} // namespace mem
