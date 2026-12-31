/* Compiled into the game's file with its generated code: what that code calls, and the way in (game_module.h). */
#include "game_module.h"

uintptr_t recomp_page[1u << (32 - RECOMP_PAGE_SHIFT)]; /* the runtime writes it */
static GameHost host = {GAME_MODULE_VERSION, 0, 0, 0, 0}; /* not all zeros: vita-elf-create needs a file with some data */

/* The kernel starts a module on a thread of its own, with a small stack, and waits for it. `size` bytes at `args` are the caller's. */
int module_start(unsigned size, const void *args) {
    GameHandshake with;
    if (size != sizeof with) return 1; /* SCE_KERNEL_START_NO_RESIDENT */
    memcpy(&with, args, sizeof with);
    const int room = with.module->count == GAME_MODULE_HAS_ROOM;
    with.module->magic = GAME_MODULE_MAGIC, with.module->version = GAME_MODULE_VERSION, with.module->count = 0;
    if (with.host->version != GAME_MODULE_VERSION) return 0; /* the runtime says so */
    host = *with.host;
    static const char binary[] = GAME_BINARY;
    memcpy(with.module->binary, binary, sizeof binary);
    with.module->functions = recomp_functions, with.module->count = (uint32_t)recomp_function_count, with.module->page = recomp_page;
#ifndef GAME_PROGRAMS /* vita/CMakeLists.txt has them from what `recomp` was given */
#define GAME_PROGRAMS 0
#endif
    static const uint64_t programs[GAME_MODULE_PROGRAMS] = {GAME_PROGRAMS};
    if (room) memcpy(with.module->programs, programs, sizeof programs);
    return 0; /* SCE_KERNEL_START_SUCCESS */
}
int module_stop(unsigned size, const void *args) { (void)size, (void)args; return 0; }

void recomp_svc(Ctx *ctx, uint32_t imm, uint32_t addr) { host.svc(ctx, imm, addr); }
void recomp_unhandled(Ctx *ctx, uint32_t addr, const char *what) { host.unhandled(ctx, addr, what); }
void recomp_coproc(Ctx *ctx, uint32_t addr, uint32_t raw) { host.coproc(ctx, addr, raw); }

/* As in runtime/src/kernel/kernel.cpp: thousands of calls in each picture, to a few hundred functions, so those found last are
   remembered. Here, they don't leave this file. One guest thread runs at a time, and hands over under a lock */
void recomp_call_indirect(Ctx *ctx, uint32_t target) {
    static struct {
        uint32_t target;
        RecompFn fn;
    } found[8192];
    uint32_t at = (target >> 1 ^ target >> 14) % 8192;
    if (found[at].target != target || !found[at].fn) {
        size_t low = 0, high = recomp_function_count;
        const uint32_t addr = target & ~1u; /* that bit only tells Thumb code */
        while (low < high) {
            size_t middle = (low + high) / 2;
            if (recomp_functions[middle].addr < addr) low = middle + 1;
            else high = middle;
        }
        if (low == recomp_function_count || recomp_functions[low].addr != addr) {
            host.call_indirect(ctx, target); /* it isn't there: the runtime knows what to say */
            return;
        }
        found[at].target = target, found[at].fn = recomp_functions[low].fn;
    }
    found[at].fn(ctx);
}

/* The C library's mathematics tell of their errors here. Nobody asks, and its own would bring its memory and its threads along */
int *__errno(void) {
    static int nobody_asks;
    return &nobody_asks;
}
