#pragma once
// Which of the game's languages the player wants. The game reads it from what it takes for a 3DS's settings, once, as it starts: the console's own
// language, or the one in config.txt. A button on the title screen opens a small menu to choose another, and the game starts again with that.
// Nothing here is the Vita's own, so that vita/tests can try it on a PC.
#include "canvas.h"
#include "frontend/frontend.h"
#include "frontend/games.h"

#include <cstdint>
#include <functional>
#include <string>

namespace languages {

struct Language {
    const char *code; // in config.txt
    int ctr, vita;    // what a 3DS calls it, and the Vita
    const char *name, *word, *title, *note, *take, *leave, *soon; // all of them in that language
};
constexpr int COUNT = 7;
extern const Language ALL[COUNT]; // those any version of the game has in Europe and America

int from_system(int vita); // which of them the console itself is set to; else English
int from_word(const std::string &word, int vita); // one of the codes; "auto", nothing or anything else is the console's own

using Set = uint32_t; // one bit each, in the order of ALL
constexpr Set EVERY = (1u << COUNT) - 1;
constexpr int size(Set s) { int n = 0; for (; s; s &= s - 1) n++; return n; }
int within(Set there, int wanted); // that one, or else English, or else the first there is
// Which the player's copy has: each has an archive of its own at the top of the game's files, "yw2_lg_fr.fa". None: there is but one language, as in
// Japan and Korea. `read` has `size` bytes of the RomFS (its third level) from `at` on
Set in_game(const std::function<bool(uint64_t at, void *to, uint32_t size)> &read);
Set of_console(frontend::Region region); // which a 3DS of that region can be set to, as runtime/src/hle/cfg.cpp answers the game

struct Place { // on the console's screen
    int x, y, w, h;
    bool holds(float px, float py) const { return px >= float(x) && px < float(x + w) && py >= float(y) && py < float(y + h); }
};
constexpr Place WINDOW = {250, 46, 460, 452}, BUTTON = {698, 496, 252, 40}; // the window with every language in it: with fewer it is lower
constexpr int PICTURE_W = 512, PICTURE_H = 512; // what draw() needs. The window or the button is in its upper left corner

class Menu {
public:
    explicit Menu(int current = 0, Set there = EVERY) : current_(current), at_(current), there_(there) {}
    // What the player does goes through here first. `title`: the game's title is on the screen, and so is the button. While the menu is open all of it
    // is the menu's, and what is still held then never gets to the game. True: another language was taken, taken() has it
    bool act(frontend::Input *in, bool *down, float x, float y, bool title);
    bool open() const { return open_; }
    int taken() const { return at_; }
    // changes with what draw() would draw
    int look(bool title) const { return open_ ? 16 + at_ : title && size(there_) > 1 ? 1 : 0; }
    void draw(const Canvas &to) const; // the window, or the button
    int row(float x, float y) const;   // which language's place that is, or -1
    Place window() const;

private:
    int current_, at_;
    Set there_;
    void step(int by);
    bool open_ = false, done_ = false;
    uint32_t held_ = 0, stale_ = 0;
    bool was_down_ = false, finger_ours_ = false, idle_ = false; // it isn't the game's until it is lifted; nor the menu's, which it has opened
    bool tilted_ = false;
    int on_ = -1;
};
void soon(const Canvas &to, int language); // the whole screen, until the game is there again

} // namespace languages
