// Replaces runtime/src/game_code.cpp: the game's code is a file of its own, which the player makes on a PC and puts beside the dump (home.h,
// game_module.h). Nothing of it is in the application.
#include "game_code.h"

#include "game_module.h"
#include "game_code_vita.h"
#include "log.h"
#include "memory_paged.h"

#include <cstdio>
#include <cstring>

#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>

extern "C" void recomp_svc(Ctx *ctx, uint32_t imm, uint32_t addr);

namespace game_code {
namespace {
GameModule game{};
std::filesystem::path file;
} // namespace

bool linked() { return game.functions != nullptr; }
const RecompEntry *functions() { return game.functions; }
size_t function_count() { return game.count; }
std::filesystem::path module_path(const std::string &) { return file; }
void is_at(const std::filesystem::path &path) { file = path; }

bool load_module(const std::string &binary, std::string *why) {
    static const GameHost host = {GAME_MODULE_VERSION, recomp_svc, recomp_call_indirect, recomp_unhandled, recomp_coproc};
    GameModule found{};
    GameHandshake with = {&host, &found}; // module_start gets a copy
    int started = -1;
    const uint64_t from = sceKernelGetProcessTimeWide();
    const SceUID id = sceKernelLoadStartModule(file.string().c_str(), sizeof with, &with, 0, nullptr, &started);
    const double ms = double(sceKernelGetProcessTimeWide() - from) / 1000;
    char text[96];
    std::snprintf(text, sizeof text, "0x%08X, %d", unsigned(id), started);
    LOG("game code: %s: %s in %.0f ms; version %u, for %.31s, %u functions", file.string().c_str(), text, ms, unsigned(found.version), found.binary, unsigned(found.count));
    if (id < 0) *why = std::string("load ") + text; // for the console's kernel to say: an unfinished copy, mostly
    else if (found.magic != GAME_MODULE_MAGIC) *why = std::string("start ") + text;
    else if (found.version != GAME_MODULE_VERSION || !found.functions) *why = "version " + std::to_string(found.version) + "/" + std::to_string(GAME_MODULE_VERSION);
    else if (binary != found.binary) *why = std::string("game ") + found.binary;
    else {
        mem::share_pages(found.page);
        game = found;
        return true;
    }
    return false;
}
} // namespace game_code
