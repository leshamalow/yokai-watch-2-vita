#include "selftest.h"

#include "log.h"
#include "memory.h"
#include "recomp.h"

#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

namespace {
// the regions a game uses are mapped, and a write through one view shows in the other
bool regions() {
    mem::commit(mem::CODE_BASE, 0x00800000);
    mem::commit(mem::STACK_TOP - 0x8000, 0x8000);
    mem::commit(mem::VRAM_BASE, mem::VRAM_SIZE);
    mem::commit(mem::CONFIG_PAGE, 3 * mem::PAGE);
    for (uint32_t a : {mem::CODE_BASE, mem::CODE_BASE + 0x7FFFFC, mem::STACK_TOP - 4, mem::VRAM_BASE + mem::VRAM_SIZE - 4,
                       mem::TLS_BASE}) {
        wr32(a, a ^ 0x5A5A5A5A);
        uint32_t v, back;
        std::memcpy(&v, mem::ptr(a), 4);
        if (v != (a ^ 0x5A5A5A5A) || !mem::guest_address(mem::ptr(a), &back) || back != a) return false;
    }
    return true;
}
// the heaps grow piece by piece and stay contiguous for the host
bool growth() {
    for (uint32_t base : {mem::HEAP_BASE, mem::LINEAR_BASE}) {
        for (uint32_t i = 0; i < 8; i++) mem::commit(base + i * 0x180000, 0x180000);
        uint8_t *p = mem::ptr(base);
        for (uint32_t off = 0; off < 0xC00000; off += 0xFFFF)
            if (mem::ptr(base + off) != p + off) return false;
        wr32(base + 0xFFFFE, 0x11223344); // across a MiB boundary
        if (rd32(base + 0xFFFFE) != 0x11223344 || rd16(base + 0x100000) != 0x1122) return false;
    }
    return true;
}
// memory given back reads as zero when it's taken again
bool recommit() {
    wr32(mem::HEAP_BASE + 0x1000, 0xDEADBEEF);
    mem::decommit(mem::HEAP_BASE + 0x1000, 0x1000);
    if (mem::is_committed(mem::HEAP_BASE + 0x1000)) return false;
    mem::commit(mem::HEAP_BASE + 0x1000, 0x1000);
    return rd32(mem::HEAP_BASE + 0x1000) == 0;
}
bool unmapped() { return recomp_page[0x40000000u >> RECOMP_PAGE_SHIFT] == 0 && !mem::is_committed(0x40000000); }
bool arm_ops() {
    uint32_t c = 0, v = 0, q = 0;
    Ctx ctx{};
    return add_cv(0x7FFFFFFF, 1, 0, &c, &v) == 0x80000000 && c == 0 && v == 1 && ssat(40000, 16, &q) == 32767 && q == 1 &&
           clz32(1) == 31 && recomp_parallel(&ctx, 3, 4, 0xFF010203, 0x01010101) == 0x00020304 && ctx.ge == 8;
}
// the kernel hands the CPU between host threads with a mutex and condition variables
bool threads() {
    std::mutex m;
    std::condition_variable cv;
    int turn = 0, count = 0;
    auto play = [&](int me) {
        for (int i = 0; i < 200; i++) {
            std::unique_lock lk(m);
            cv.wait(lk, [&] { return turn == me; });
            count++, turn ^= 1;
            cv.notify_all();
        }
    };
    std::thread a(play, 0), b(play, 1);
    a.join(), b.join();
    return count == 400;
}
} // namespace

int selftest(bool *ok) {
    mem::init();
    static constexpr struct {
        const char *name;
        bool (*run)();
    } TESTS[] = {{"memory regions", regions}, {"heap growth", growth},   {"recommit", recommit},
                 {"unmapped", unmapped},      {"ARM operations", arm_ops}, {"threads", threads}};
    int n = 0;
    for (auto &t : TESTS) {
        ok[n] = t.run();
        LOG("self-test: %s: %s", t.name, ok[n] ? "ok" : "FAILED");
        n++;
    }
    return n;
}
