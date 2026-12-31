// Replaces runtime/src/platform.cpp: everything lives in one folder of the card, home.h's.
#include "platform.h"

#include "home.h"
#include "log.h"

#include <cstdio>
#include <fstream>
#include <random>

namespace platform {

// where the saves are: what goes with them stays beside them
std::filesystem::path data_dir() {
    static const std::filesystem::path there = home::place("games").parent_path();
    return there;
}

std::filesystem::path state_dir() { return data_dir(); }

std::filesystem::path game_dir(uint64_t program_id) {
    char id[17];
    std::snprintf(id, sizeof id, "%016llx", (unsigned long long)program_id);
    return state_dir() / "games" / id;
}

int instance_slot() { return 0; } // the Vita runs one application at a time

uint64_t console_id() {
    static const uint64_t id = [] {
        auto file = data_dir() / "console_id";
        uint64_t v = 0;
        if (std::ifstream in(file); in) in >> std::hex >> v;
        if (!v) {
            std::random_device rd;
            uint64_t bits = uint64_t(rd()) << 32 | rd();
            v = (bits & 0x7FFFFFFFFull) | ((bits >> 32) & 0xFFFF) << 48; // the 3DS's format (platform.h)
            std::ofstream(file) << std::hex << v << "\n";
        }
        return v;
    }();
    return id;
}

} // namespace platform
