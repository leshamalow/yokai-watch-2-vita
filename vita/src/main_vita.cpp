// The Vita's entry point: replaces runtime/src/main.cpp and the launcher. With a game's recompiled
// code linked in, it plays the first dump of that game in ux0:data/clockwork/dump; without one, it
// runs the self-tests. The log is ux0:data/clockwork/log.txt.
#include "frontend_vita.h"
#include "gxm/device.h"
#include "gxm/renderer.h"
#include "perf_vita.h"
#include "selftest.h"
#include "stdio_vita.h"

#include "dump.h"
#include "frontend/games.h"
#include "game_code.h"
#include "kernel/kernel.h"
#include "loader.h"
#include "log.h"
#include "memory.h"
#include "mods.h"
#include "platform.h"
#include "video/gpu/gpu.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <pthread.h>
#include <string>
#include <thread>

#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

extern "C" {
// Memory budget (PORT_NOTES.md, "Mémoire"): guest memory is allocated apart from this heap
int _newlib_heap_size_user = 96 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
unsigned int _pthread_stack_default_user = 512 * 1024; // every std::thread, guest threads included
extern const char *const clockwork_binary;
}

namespace {
constexpr size_t GAME_STACK = 4 * 1024 * 1024; // recompiled code nests as deeply as the guest's calls

void on_fatal(const char *) {
    flush_log();
    frontend_vita::status_screen(0x000060, nullptr, 0); // dark red; the reason is in the log
    frontend_vita::wait_button();
}

std::string find_game() {
    std::error_code ec;
    for (auto &e : std::filesystem::directory_iterator(platform::data_dir() / "dump", ec)) {
        std::string ext = e.path().extension().string(); // of a dump cut in parts, only the first counts
        if (ext.size() == 4 && ext.find_first_not_of("0123456789", 1) == std::string::npos && ext != ".000") continue;
        auto id = peek_program_id(e.path());
        const frontend::KnownDump *d = id ? frontend::find_dump(*id) : nullptr;
        LOG("dump: %s: %s", e.path().c_str(), d ? d->binary : "not a game Clockwork knows");
        if (d && std::strcmp(d->binary, clockwork_binary) == 0) return e.path().string();
    }
    return {};
}

// The GPU's self-check is made once for each version that is installed: gpu_check.txt has when, and what
// came out. Without the file, it is made again
pica::gpu::Check checked_gpu() {
    SceIoStat stat{};
    sceIoGetstat("app0:eboot.bin", &stat);
    const SceDateTime &d = stat.st_mtime;
    char version[80], line[128];
    std::snprintf(version, sizeof version, "%lld %04u-%02u-%02u %02u:%02u:%02u", (long long)stat.st_size, unsigned(d.year), unsigned(d.month), unsigned(d.day),
                  unsigned(d.hour), unsigned(d.minute), unsigned(d.second));
    auto path = platform::data_dir() / "gpu_check.txt";
    std::ifstream in(path);
    std::string before;
    int flat = 0, solid = 0, shapes = 0, stencil = 0, written = 0;
    if (std::getline(in, before) && before == version && in >> flat >> solid >> shapes >> stencil >> written) {
        LOG("gpu: checked before, with this version: %d %d %d %d, programs written as %d", flat, solid, shapes, stencil, written);
        pica::gpu::write_as(written);
        return {flat != 0, solid != 0, shapes != 0, stencil != 0};
    }
    in.close();
    pica::gpu::Check good = pica::gpu::self_check(100);
    if ((!good.flat || !good.solid) && pica::gpu::write_otherwise()) {
        LOG("gpu: the programs aren't right in 16 bits; again in 32");
        good = pica::gpu::self_check(100);
    }
    std::snprintf(line, sizeof line, "%s\n%d %d %d %d %d\n", version, good.flat, good.solid, good.shapes, good.stencil, pica::gpu::written_as());
    std::ofstream(path) << line;
    return good;
}

void *game_main(void *) {
    perf_vita::join_game_core();
    std::string path = find_game();
    if (path.empty()) fatal("no dump for %s in ux0:data/clockwork/dump", clockwork_binary);
    open_dump(path);
    const frontend::KnownDump *known = frontend::find_dump(dump().program_id());
    mods::apply(dump(), known->game, dump().program_id());
    mem::init();
    static GameImage game = load_game();
    kernel::init(game);
    if (pica::gpu::active()) { // a few draws first, compared with the software rasterizer's
        pica::gpu::Check good = checked_gpu();
        LOG("gpu: %s", !good.flat || !good.solid || good.shapes ? "vertex programs too" : "but the processor does the vertices, wrong there");
        if (!good.shapes) pica::gpu::leave_shapes();
        if (!good.stencil) LOG("gpu: but stencils wrong: the processor does those draws"), pica::gpu::leave_stencil();
        LOG("gpu: %s", !good.flat ? "draws wrong here: the processor does it" : good.solid ? "draws everything" : "draws 2D, but 3D wrong: the processor does that");
        if (!good.solid) pica::gpu::leave_3d();
        pica::gpu::start(good.flat ? frontend_vita::gpu_mode() : pica::gpu::Mode::Off);
    }
    kernel::run(game);
}
} // namespace

int main() {
    scePowerSetArmClockFrequency(444); // to start with: see power.h
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    std::error_code ec;
    std::filesystem::create_directories(platform::data_dir() / "dump", ec);
    std::freopen("ux0:data/clockwork/log.txt", "w", stderr);
    std::setvbuf(stderr, nullptr, _IOLBF, 1024);
    setenv("YW2_NO_RECENT", "1", 1); // the in-memory log takes 32 MiB
    log_cfg::init();
    LOG("Clockwork for PS Vita: %s, %u functions", clockwork_binary, unsigned(game_code::function_count()));

    start_log_writer();
    frontend_vita::init();
    if (pica::gpu::active()) gxm::prepare_listed();
    fatal_hook = on_fatal;

    if (!game_code::linked()) {
        bool ok[SELFTEST_MAX];
        int n = selftest(ok);
        frontend_vita::status_screen(0x402010, ok, n);
        frontend_vita::wait_button();
        flush_log();
        sceKernelExitProcess(0);
    }

    bool aside = frontend_vita::draws_aside();
    if (aside) setenv("CLOCKWORK_GPU_ASIDE", "1", 1);
    LOG("gpu: its commands %s", aside ? "on a thread of their own" : "in the game's threads");
    perf_vita::start();

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GAME_STACK);
    pthread_t thread;
    if (pthread_create(&thread, &attr, game_main, nullptr) != 0) fatal("cannot start the game thread");
    pthread_join(thread, nullptr);
    return 0;
}
