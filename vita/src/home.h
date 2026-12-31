#pragma once
// Where things are on the console's card. All of the port's is in ux0:data/ykw2; what the player brings goes in rom/ there, since nothing of the
// game is in the .vpk, which is the same for all versions of it:
//
//   ux0:data/ykw2/rom/<any name>.3ds   the cartridge's copy, whole or in parts (.000, .001, ...): it says itself which version it is
//   ux0:data/ykw2/rom/yw2_eur.suprx    that version's code, compiled on a PC from that copy by vita/build_game.ps1. The name is the version's in
//                                      frontend/games.h: yw2_eur is Psychic Specters in Europe, yw2 in the USA, yw2bf_eur Bony Spirits and Fleshy Souls
//   ux0:data/ykw2/rom/programs.bin     if there is one: the programs for the GPU to compile in advance
//   ux0:data/ykw2/config.txt           the player's wishes, and log.txt
//
// Until the end of 2026 it was ux0:data/clockwork, with the copy in dump/. What is still there is used where it is, saves first of all.
// Nothing here is the Vita's own, so that vita/tests can try it on a PC.
#include "frontend/games.h"
#include "game_module.h"

#include <filesystem>
#include <string>
#include <vector>

namespace home {

extern std::filesystem::path now, before; // the two folders

// where `name`, a file or a folder of the port's own, is: in the new folder, unless only the old one has it
std::filesystem::path place(const char *name);

struct Files {
    enum State { GOOD, NO_DUMP, UNREADABLE, OTHER, NO_CODE, BAD_CODE } state = NO_DUMP;
    const frontend::KnownDump *version = nullptr; // whose copy it is
    std::filesystem::path dump, code, programs;   // what was found, or for the first two where they should be: rom/ alone for the code of nobody knows which version
    bool has_dump = false, has_code = false;
    std::string about; // the file that is wrong, or what is wrong with the code
};
// `game`: "yw2", whatever version of it (frontend/games.h). With copies of several, the one that has its code; of those the one that `copy=` in
// config.txt names, else the first
Files find(const char *game);

// what is wrong with a code that has been loaded for that version, or nothing
std::string wrong_code(const GameModule &code, const frontend::KnownDump &version);

std::string wishes(); // config.txt, after the two files there were before it

} // namespace home
