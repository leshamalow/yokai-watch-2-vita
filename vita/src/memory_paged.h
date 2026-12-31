#pragma once
#include <cstdint>

namespace mem {
void share_pages(uintptr_t *table); // another recomp_page to keep like the runtime's: the one in the game's own file (game_module.h)
}
