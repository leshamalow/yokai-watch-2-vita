// vita/src/languages.cpp, on a PC: what lang.txt says, the buttons and a finger on the screen that asks, and that screen as pictures.
//   languages_test [folder for language_<code>.png]
#include "languages.h"
#include "png.h"

#include <cstdio>
#include <vector>

using namespace languages;

static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}

int main(int argc, char **argv) {
    check(from_system(2) == 1 && from_system(1) == 0 && from_system(18) == 0 && from_system(0) == 0, "French is French, English and the languages the game hasn't are English");
    check(from_file("", 2) < 0 && from_file("ask\n", 2) < 0 && from_file("klingon", 2) < 0, "without an answer it asks");
    check(from_file("fr", 1) == 1 && from_file("\xEF\xBB\xBF FR\r\n# en", 1) == 1 && from_file("  de # x", 1) == 2, "a word, however it is written");
    check(ALL[from_file("auto", 5)].ctr == 4, "or as the console: Italian");
    for (int i = 0; i < COUNT; i++) {
        check(from_file(to_file(i), 0) == i, "what was chosen is read again");
        check(from_system(ALL[i].vita) == i, "each is one of the console's");
    }
    Picker p;
    p.at = 1;
    p.press(false, true, false), check(p.at == 2 && !p.done, "down");
    p.press(true, false, false), p.press(true, false, false), p.press(true, false, false), check(p.at == COUNT - 1, "up, and around");
    p.press(false, true, false), check(p.at == 0, "and back");
    p.press(true, true, false), check(p.at == 0, "both are none");
    p.press(false, false, true), check(p.done, "taken");
    for (int i = 0; i < COUNT; i++) {
        Picker q;
        const float y = 104 + 53.0f * float(i) + 23;
        check(Picker::row(480, y) == i, "a finger is on that one");
        q.finger(true, 480, y), check(q.at == i && !q.done, "it lights up"), q.finger(false, 0, 0), check(q.done && q.at == i, "and is taken once the finger is lifted");
        Picker r;
        r.at = 3, r.finger(true, 480, y), r.finger(true, 20, y), r.finger(false, 0, 0), check(!r.done, "not when it slid off");
        r.finger(true, 20, y), r.finger(false, 0, 0), check(!r.done, "nor beside it");
    }
    std::vector<uint32_t> px(size_t(WIDTH + 64) * HEIGHT, 0x01020304), tight(size_t(WIDTH) * HEIGHT);
    for (int i = 0; i < COUNT; i++) {
        Picker q;
        q.at = i, q.draw(px.data(), WIDTH + 64);
        for (int y = 0; y < HEIGHT; y++) {
            for (int x = 0; x < WIDTH; x++) tight[size_t(y) * WIDTH + x] = px[size_t(y) * (WIDTH + 64) + x];
            check(px[size_t(y) * (WIDTH + 64) + WIDTH] == 0x01020304, "nothing beside the picture");
        }
        int light = 0; // the letters: something light above, on every row and below
        for (int y = 40; y < 78; y++) for (int x = 200; x < 760; x++) light += (tight[size_t(y) * WIDTH + x] & 255) > 200;
        check(light > 800, "a title");
        if (argc > 1) write_png(std::string(argv[1]) + "/language_" + ALL[i].code + ".png", tight.data(), WIDTH, HEIGHT);
    }
    Picker chosen;
    chosen.at = 1, chosen.done = true, chosen.draw(tight.data(), WIDTH);
    int yellow = 0;
    for (uint32_t p : tight) yellow += (p & 0xFFFFFF) == 0x3ED6FA;
    check(yellow > 8000 && yellow < 300 * 46, "what was chosen stays while the game loads");
    if (argc > 1) write_png(std::string(argv[1]) + "/language_chosen.png", tight.data(), WIDTH, HEIGHT);
    std::printf("languages: %d wrong\n", failures);
    return failures != 0;
}
