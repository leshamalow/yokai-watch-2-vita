#pragma once
#include "frontend/games.h"
#include "game_code.h"

namespace game_code {
// from the file beside the dump (home.h), for that version of the game; false: `why` says what is wrong
bool load(const std::filesystem::path &path, const frontend::KnownDump &version, std::string *why);
}
