// The Vita's entry point: replaces runtime/src/main.cpp and the launcher. It plays the player's copy of the game, whatever version that is, with the code
// the player has made from it, both in ux0:data/ykw2/rom (home.h); without them it says what is missing. Built for no game, it runs the self-tests.
// The log is ux0:data/ykw2/log.txt.
#include "frontend_vita.h"
#include "gxm/device.h"
#include "gxm/renderer.h"
#include "perf_vita.h"
#include "selftest.h"
#include "stdio_vita.h"

#include "dump.h"
#include "frontend/games.h"
#include "game_code_vita.h"
#include "home.h"
#include "languages.h"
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
extern const char *const clockwork_plays; // CMakeLists.txt: a game, as frontend/games.h has it; or nothing, for the self-tests
}

namespace {
constexpr size_t GAME_STACK = 4 * 1024 * 1024; // recompiled code nests as deeply as the guest's calls

home::Files files; // the player's

void on_fatal(const char *why) {
    flush_log();
    frontend_vita::stopped_screen(why);
    frontend_vita::wait_button();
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
    open_dump(files.dump);
    frontend_vita::languages_are(languages::in_game([](uint64_t at, void *to, uint32_t size) { return dump().read_romfs(at, to, size) == size; }) & languages::of_console(files.version->region));
    const frontend::KnownDump *known = files.version;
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

    for (const auto &folder : {home::now, home::now / "rom"}) sceIoMkdir(folder.string().c_str(), 0777); // for the player to find
    std::freopen((home::now / "log.txt").string().c_str(), "w", stderr);
    std::setvbuf(stderr, nullptr, _IOLBF, 1024);
    setenv("YW2_NO_RECENT", "1", 1); // the in-memory log takes 32 MiB
    log_cfg::init();
    LOG("Clockwork for PS Vita: %s", *clockwork_plays ? clockwork_plays : "self-tests");

    const bool testing = !*clockwork_plays;
    if (!testing) {
        files = home::find(clockwork_plays);
        std::string why; // before all else: it takes 18 MB in one piece
        if (files.state == home::Files::GOOD && !game_code::load(files.code, *files.version, &why)) files.state = home::Files::BAD_CODE, files.about = why;
    }
    start_log_writer();
    frontend_vita::init();
    if (pica::gpu::active()) gxm::prepare_listed(files.programs.string());
    fatal_hook = on_fatal;

    if (!testing && !game_code::linked()) {
        frontend_vita::missing_screen(files);
        frontend_vita::wait_button();
        flush_log();
        sceKernelExitProcess(0);
    }
    if (testing) {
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
