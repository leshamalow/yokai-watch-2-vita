// vita/src/languages.cpp and config.h, on a PC: what config.txt says, the button on the title and its menu, by the pad and by a finger, and both as
// pictures.
//   languages_test [folder for language_<code>.png]
#include <algorithm>

#include "config.h"
#include "languages.h"
#include "png.h"

#include <cstdio>
#include <vector>

using namespace languages;
using namespace frontend;

static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}

struct Hand { // the player's, on one menu
    Menu m;
    bool taken = false, down = false; // what act() said, and whether the game had the finger
    uint32_t got = 0;                 // and which buttons
    explicit Hand(int current) : m(current) {}
    void step(uint32_t buttons, bool finger = false, float x = 0, float y = 0, bool title = true, int stick = 0) {
        Input in;
        in.buttons = buttons, in.circle_y = int16_t(stick);
        down = finger, taken = m.act(&in, &down, x, y, title), got = in.buttons;
    }
    void press(uint32_t b, bool title = true) { step(b, false, 0, 0, title), step(0, false, 0, 0, title); }
};
static float middle(int row) { return float(WINDOW.y + 90 + 44 * row + 19); }

int main(int argc, char **argv) {
    check(from_system(2) == 1 && from_system(1) == 0 && from_system(18) == 0 && from_system(0) == 0, "French is French, English and the languages the game hasn't are English");
    check(from_word("fr", 1) == 1 && from_word("FR", 1) == 1 && from_word("", 2) == 1 && from_word("auto", 5) == 4 && from_word("klingon", 4) == 2, "a word; anything else is the console's own");
    // config.txt
    const std::string mine = "# mine\r\nhud=off\r\nlanguage=de # my own\r\norders=right";
    check(config::get(mine, "language") == "de" && config::get(mine, "hud") == "off" && config::get(mine, "orders") == "right" && config::get(mine, "lang").empty(), "what is in the file");
    check(config::get("\xEF\xBB\xBFlanguage=it\n", "language") == "it" && config::get("", "language").empty() && config::get("language=", "language").empty(), "with an editor's mark, or nothing");
    const std::string after = config::set(mine, "language", "fr");
    check(config::get(after, "language") == "fr" && config::get(after, "hud") == "off" && config::get(after, "orders") == "right" && after.find("# mine") == 0, "the rest stays as it was");
    check(config::set("", "language", "ru") == "language=ru\n" && config::set("hud=off", "language", "ru") == "hud=off\nlanguage=ru\n", "a new line");
    check(config::get(config::set("\xEF\xBB\xBFlanguage=it\n", "language", "nl"), "language") == "nl", "over an editor's mark");
    for (int i = 0; i < COUNT; i++) check(from_system(ALL[i].vita) == i, "each is one of the console's");

    // it never opens by itself, nor anywhere else than on the title
    Hand h(1);
    for (int i = 0; i < 50; i++) h.step(0);
    check(!h.m.open() && h.m.look(true) == 1 && h.m.look(false) == 0, "only a button on the title");
    h.press(BTN_SELECT, false), check(!h.m.open(), "not elsewhere");
    h.step(BTN_A), check(!h.m.open() && h.got == BTN_A, "the title's own buttons are the game's"), h.step(0);
    h.step(BTN_SELECT), check(h.m.open() && h.got == 0 && h.m.taken() == 1, "SELECT opens it, on the language there is"), h.step(0);
    h.press(BTN_DOWN), check(h.m.taken() == 2 && !h.taken, "down");
    h.press(BTN_UP), h.press(BTN_UP), h.press(BTN_UP), check(h.m.taken() == COUNT - 1, "up, and around");
    h.step(0, false, 0, 0, true, -150), h.step(0, false, 0, 0, true, -150), h.step(0, false, 0, 0, true, 0), check(h.m.taken() == 0, "the stick, once each time");
    h.step(BTN_B), check(!h.m.open() && h.got == 0, "closed, and the game doesn't get that button"), h.step(BTN_B), check(h.got == 0, "nor while it is held");
    h.step(0), h.step(BTN_B), check(h.got == BTN_B, "but the next time"), h.step(0);
    h.press(BTN_SELECT), check(h.m.taken() == 1, "it begins where the game is"), h.step(BTN_A), check(!h.m.open() && !h.taken && h.got == 0, "the same again changes nothing"), h.step(BTN_A), check(h.got == 0, "and isn't the game's"), h.step(0);
    h.press(BTN_SELECT), h.press(BTN_SELECT), check(!h.m.open(), "SELECT closes it, too");
    h.press(BTN_SELECT), h.press(BTN_DOWN), h.step(BTN_A), check(h.taken && h.m.taken() == 2 && h.got == 0, "another one is taken"), h.step(BTN_A), check(!h.taken && h.got == 0, "once");

    // by a finger
    for (int i = 0; i < COUNT; i++) {
        Hand f(1);
        f.step(0, true, 100, 300), check(f.down && !f.m.open(), "elsewhere on the title it is the game's"), f.step(0);
        f.step(0, true, 860, 516), check(f.m.open() && !f.down, "on the button it opens the menu"), f.step(0, true, 860, 516), check(!f.down && f.m.open(), "and stays"), f.step(0);
        check(f.m.open() && !f.taken && f.m.taken() == 1, "lifting it chooses nothing");
        check(Menu::row(480, middle(i)) == i, "a row");
        f.step(0, true, 480, middle(i)), check(f.m.taken() == i && !f.taken && !f.down, "it lights up"), f.step(0), check(f.taken == (i != 1) && !f.m.open() == (i == 1 || f.taken), "and is taken once the finger is lifted");
        Hand s(1);
        s.press(BTN_SELECT), s.step(0, true, 480, middle(i)), s.step(0, true, 270, middle(i)), s.step(0), check(!s.taken && s.m.open(), "not when it slid off");
        s.step(0, true, 100, 300), check(!s.m.open() && !s.down, "beside the window: closed, and nothing for the game"), s.step(0, true, 100, 300), check(!s.down, "until it is lifted"), s.step(0), s.step(0, true, 100, 300), check(s.down, "then it is again");
    }

    // what is drawn
    constexpr int STRIDE = PICTURE_W + 16;
    std::vector<uint32_t> px(size_t(STRIDE) * PICTURE_H, 0x01020304), tight(size_t(PICTURE_W) * PICTURE_H);
    const Canvas canvas{px.data(), PICTURE_W, PICTURE_H, STRIDE};
    auto save = [&](const std::string &name, const Place &place) {
        int covered = 0, beyond = 0;
        for (int y = 0; y < PICTURE_H; y++) {
            for (int x = 0; x < PICTURE_W; x++) {
                const uint32_t p = tight[size_t(y) * PICTURE_W + x] = px[size_t(y) * STRIDE + x];
                (x < place.w && y < place.h ? covered : beyond) += p >> 24 != 0;
                check((p & 255) <= p >> 24 && (p >> 8 & 255) <= p >> 24 && (p >> 16 & 255) <= p >> 24, "colors that come multiplied");
            }
            check(px[size_t(y) * STRIDE + PICTURE_W] == 0x01020304, "nothing beside the picture");
        }
        check(covered > place.w * place.h / 3 && beyond == 0, "within its place");
        if (argc > 1) write_png(std::string(argv[1]) + "/" + name + ".png", tight.data(), PICTURE_W, PICTURE_H);
    };
    for (int i = 0; i < COUNT; i++) {
        Hand d(i);
        d.m.draw(canvas), save(std::string("language_button_") + ALL[i].code, BUTTON);
        check(Canvas::measure(Font::SMALL, ALL[i].word) + 136 < float(BUTTON.w) - 4, "the word has room");
        d.press(BTN_SELECT), d.m.draw(canvas), save(std::string("language_") + ALL[i].code, WINDOW);
        check(Canvas::measure(Font::SMALL, ALL[i].note) < float(WINDOW.w - 50), "the note has room"), check(Canvas::measure(Font::BIG, ALL[i].title) < float(WINDOW.w - 90), "the title has room");
        check(Canvas::measure(Font::SMALL, ALL[i].take) + Canvas::measure(Font::SMALL, ALL[i].leave) < float(WINDOW.w - 160), "the buttons' names have room");
    }
    std::vector<uint32_t> whole(960 * 544);
    soon({whole.data(), 960, 544, 960}, 1);
    check(whole[0] >> 24 == 255 && whole[960 * 544 - 1] >> 24 == 255, "the whole screen");
    if (argc > 1) write_png(std::string(argv[1]) + "/language_soon.png", whole.data(), 960, 544);
    std::printf("languages: %d wrong\n", failures);
    return failures != 0;
}
