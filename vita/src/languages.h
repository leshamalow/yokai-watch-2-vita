#pragma once
// Which of the game's languages the player wants: asked once, before the game starts, on a screen of the console's own, and kept in lang.txt.
// The game reads it from what it takes for a 3DS's settings, once, as it starts. Nothing here is the Vita's own, so that vita/tests can try it on a PC.
#include <cstdint>
#include <string>

namespace languages {

struct Language {
    const char *code; // in lang.txt
    int ctr, vita;    // what a 3DS calls it, and the Vita
};
constexpr int COUNT = 7;
extern const Language ALL[COUNT]; // those the European game has

int from_system(int vita); // which of them the console itself is set to; else English
// The first word of lang.txt: one of the codes, "auto" for the console's own, or "ask". -1: the player is to be asked
int from_file(const std::string &text, int vita);
std::string to_file(int language);

constexpr int WIDTH = 960, HEIGHT = 544;
struct Picker {
    int at = 0;        // the one that is lit
    bool done = false;
    void press(bool up, bool down, bool take); // each only when it is newly held
    void finger(bool down, float x, float y);  // it lights what it is on, and takes that once it is lifted there
    void draw(uint32_t *to, int stride) const; // 8 bits each: red lowest, then green, blue and the highest at 255
    static int row(float x, float y);          // or -1

private:
    int on_ = -1;
    bool down_ = false;
};

} // namespace languages
