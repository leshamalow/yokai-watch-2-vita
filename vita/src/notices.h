#pragma once
// What the port has to say before or instead of the game, over the whole screen: which of the player's files is missing and where it goes, or what has
// stopped the game. In French where the console is, else in English. Nothing here is the Vita's own, so that vita/tests can look at it on a PC.
#include "canvas.h"
#include "home.h"

namespace notices {

void missing(const Canvas &to, const home::Files &files, bool french);
void stopped(const Canvas &to, const std::string &why, const std::string &log, bool french);

} // namespace notices
