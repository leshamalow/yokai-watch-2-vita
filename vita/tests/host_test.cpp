// Runs the port's self-tests, then the recompiled demo (vita/tests/demo) against the same C built
// natively, on a PC. Build it 32-bit with RECOMP_PAGED_MEMORY, like the Vita: see run_host_test.bat.
#include "log.h"
#include "memory.h"
#include "recomp.h"
#include "selftest.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#define SQRTF std::sqrt
#define NATIVE
extern "C" {
#include "demo/work.h"
}
static_assert(sizeof(void *) == 4, "build this 32-bit, like the Vita");

namespace {
int failures = 0;
uint32_t linear_used = 0x00C00000; // past what the self-tests committed
double ms_since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}
std::chrono::steady_clock::time_point started;

[[noreturn]] void finish() {
    double guest = ms_since(started);
    static uint8_t native_mem[0x400000];
    uint32_t want[2 * RESULTS];
    started = std::chrono::steady_clock::now();
    work(want, native_mem);
    std::memset(native_mem, 0, sizeof native_mem);
    work(want + RESULTS, native_mem);
    double native = ms_since(started);
    want[13] = 7;
    for (int i = 0; i < 2 * RESULTS; i++) {
        uint32_t got = rd32(mem::HEAP_BASE + 0x01000000 + 4 * uint32_t(i));
        if (got != want[i]) failures++, std::printf("  result %2d: recompiled %08x, native %08x  DIFFERENT\n", i, got, want[i]);
    }
    std::printf("demo: %d results compared, %d different (recompiled %.1f ms, native %.1f ms)\n", 2 * RESULTS, failures, guest,
                native);
    std::fflush(stdout);
    std::_Exit(failures ? 1 : 0);
}
RecompFn lookup(uint32_t addr) {
    auto *end = recomp_functions + recomp_function_count;
    auto *it = std::lower_bound(recomp_functions, end, addr & ~1u, [](const RecompEntry &e, uint32_t a) { return e.addr < a; });
    return it != end && it->addr == (addr & ~1u) ? it->fn : nullptr;
}
} // namespace

extern "C" {
void recomp_svc(Ctx *c, uint32_t imm, uint32_t addr) {
    switch (imm) {
    case 0x01: { // ControlMemory; the heap is moved 16 MiB up, away from the self-tests' pages
        uint32_t at = c->r[0] & 0x10000 ? mem::LINEAR_BASE + linear_used : c->r[1] + 0x01000000;
        mem::commit(at, c->r[3]);
        c->r[0] = 0, c->r[1] = at;
        return;
    }
    case 0x3D: std::printf("guest says: %.*s\n", int(c->r[1]), reinterpret_cast<char *>(mem::ptr(c->r[0]))); return;
    case 0x03: finish();
    default: fatal("svc %#x at %08x", imm, addr);
    }
}
void recomp_call_indirect(Ctx *c, uint32_t target) {
    RecompFn fn = lookup(target);
    if (!fn) fatal("jump to %08x, not recompiled", target);
    fn(c);
}
void recomp_unhandled(Ctx *, uint32_t addr, const char *what) { fatal("unhandled %s at %08x", what, addr); }
void recomp_coproc(Ctx *, uint32_t addr, uint32_t raw) { fatal("coprocessor %08x at %08x", raw, addr); }
}

int main(int argc, char **argv) {
    bool ok[SELFTEST_MAX];
    int n = selftest(ok);
    for (int i = 0; i < n; i++) failures += !ok[i];
    std::printf("self-tests: %d run, %d failed\n", n, failures);
    if (argc < 2) return failures != 0;

    std::ifstream f(argv[1], std::ios::binary); // code.bin
    std::vector<char> code((std::istreambuf_iterator<char>(f)), {});
    if (code.empty() || code.size() > 0x00700000) return std::printf("can't use %s\n", argv[1]), 1;
    std::memset(mem::ptr(mem::CODE_BASE), 0, 0x00800000); // the self-tests wrote here; .bss is after the code
    std::memcpy(mem::ptr(mem::CODE_BASE), code.data(), code.size());
    static Ctx ctx;
    ctx.r[13] = mem::STACK_TOP;
    std::printf("demo: %u recompiled functions\n", unsigned(recomp_function_count));
    started = std::chrono::steady_clock::now();
    lookup(mem::CODE_BASE)(&ctx);
    return std::printf("the demo returned without exiting\n"), 1;
}
