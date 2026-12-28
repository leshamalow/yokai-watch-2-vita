// Replaces runtime/src/game_code.cpp: the game's code is always linked into the eboot (the Vita
// has no compiler to build a module with).
#include "game_code.h"

#include "platform.h"

namespace game_code {
bool linked() { return clockwork_linked_functions != nullptr; }
const RecompEntry *functions() { return clockwork_linked_functions; }
size_t function_count() { return linked() ? *clockwork_linked_function_count : 0; }
std::filesystem::path module_path(const std::string &binary) { return platform::data_dir() / "modules" / binary; }
bool load_module(const std::string &, std::string *why) {
    *why = "game modules aren't supported on the PS Vita";
    return false;
}
} // namespace game_code
