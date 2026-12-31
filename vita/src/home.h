#pragma once
// Where things are on the console's card. All of the port's is in ux0:data/ykw2; what the player brings goes in rom/ there, since nothing of the
// game is in the .vpk:
//
//   ux0:data/ykw2/rom/yw2_eur.3ds      the cartridge's copy, whole or in parts (.000, .001, ...); any name will do
//   ux0:data/ykw2/rom/yw2_eur.suprx    the game's code, compiled on a PC from that copy by vita/build_game.ps1
//   ux0:data/ykw2/rom/programs.bin     if there is one: the programs for the GPU to compile in advance
//   ux0:data/ykw2/config.txt           the player's wishes, and log.txt
//
// Until the end of 2026 it was ux0:data/clockwork, with the copy in dump/. What is still there is used where it is, saves first of all.
// Nothing here is the Vita's own, so that vita/tests can try it on a PC.
#include <filesystem>
#include <string>
#include <vector>

namespace home {

extern std::filesystem::path now, before; // the two folders

// where `name`, a file or a folder of the port's own, is: in the new folder, unless only the old one has it
std::filesystem::path place(const char *name);

struct Files {
    enum State { GOOD, NO_DUMP, UNREADABLE, OTHER, NO_CODE, BAD_CODE } state = NO_DUMP;
    std::filesystem::path dump, code, programs; // what was found, or for the first two where they should be
    bool has_dump = false, has_code = false;
    std::string about; // the file that is wrong, or whose copy it is
};
// `binary`: the game this was built for (frontend/games.h)
Files find(const char *binary);

std::string wishes(); // config.txt, after the two files there were before it

} // namespace home
