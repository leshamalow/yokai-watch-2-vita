#include "languages.h"

#include <algorithm>
#include <cmath>

namespace languages {

const Language ALL[COUNT] = {
    {"en", 1, 1, "English", "Language", "Language of the game", "The game starts again to change it.", "Choose", "Close", "The game starts again..."},
    {"fr", 2, 2, "Français", "Langue", "Langue du jeu", "Le jeu redémarre pour en changer.", "Choisir", "Fermer", "Le jeu redémarre..."},
    {"de", 3, 4, "Deutsch", "Sprache", "Sprache des Spiels", "Zum Wechseln startet das Spiel neu.", "Wählen", "Schließen", "Das Spiel startet neu..."},
    {"es", 5, 3, "Español", "Idioma", "Idioma del juego", "El juego se reinicia para cambiarlo.", "Elegir", "Cerrar", "El juego se reinicia..."},
    {"it", 4, 5, "Italiano", "Lingua", "Lingua del gioco", "Il gioco si riavvia per cambiarla.", "Scegli", "Chiudi", "Il gioco si riavvia..."},
    {"nl", 8, 6, "Nederlands", "Taal", "Taal van het spel", "Het spel start opnieuw op.", "Kiezen", "Sluiten", "Het spel start opnieuw op..."},
    {"ru", 10, 8, "Русский", "Язык", "Язык игры", "Для смены игра перезапустится.", "Выбрать", "Закрыть", "Игра перезапускается..."}};

int from_system(int vita) {
    for (int i = 0; i < COUNT; i++)
        if (ALL[i].vita == vita) return i;
    return 0;
}

int from_word(const std::string &word, int vita) {
    std::string low;
    for (char c : word) low += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    for (int i = 0; i < COUNT; i++)
        if (low == ALL[i].code) return i;
    return from_system(vita);
}

int within(Set there, int wanted) {
    if (there >> wanted & 1) return wanted;
    for (int i = 0; i < COUNT; i++) // English is the first
        if (there >> i & 1) return i;
    return wanted;
}

Set in_game(const std::function<bool(uint64_t, void *, uint32_t)> &read) {
    // the header: where the directories' and the files' tables are. The root is the first directory, and has its files in a chain
    uint32_t header[10], root[6], file[8];
    uint16_t name[32];
    if (!read(0, header, sizeof header) || header[0] != sizeof header || !read(header[3], root, sizeof root)) return 0;
    Set found = 0;
    uint32_t at = root[3];
    for (int guard = 0; at != ~0u && guard < 1000; guard++, at = file[1]) {
        if (at > header[8] || !read(uint64_t(header[7]) + at, file, sizeof file)) break;
        const uint32_t letters = std::min<uint32_t>(file[7] / 2, 32);
        if (!letters || !read(uint64_t(header[7]) + at + sizeof file, name, letters * 2)) continue;
        std::string s;
        for (uint32_t i = 0; i < letters; i++) s += name[i] < 128 ? char(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]) : '?';
        const size_t mark = s.find("_lg_"); // "engb", too, is English
        for (int i = 0; mark != std::string::npos && i < COUNT; i++)
            if (s.compare(mark + 4, 2, ALL[i].code) == 0) found |= 1u << i;
    }
    return found;
}

Set of_console(frontend::Region region) {
    constexpr Set AMERICA = 1u << 0 | 1u << 1 | 1u << 3; // English, French, Spanish
    return region == frontend::Region::EUR ? EVERY : region == frontend::Region::USA ? AMERICA : 0;
}

// ---- the menu ----

namespace {
constexpr Ink DARK = {24, 22, 46}, PALE = {244, 243, 250}, DIM = {184, 180, 214}, SUN = {250, 214, 62}, GLASS = {62, 56, 112}, NIGHT = {30, 27, 62}, RED = {250, 108, 108}, BLUE = {140, 184, 255};
constexpr int ROW_X = 30, ROW_W = WINDOW.w - 2 * ROW_X, ROW_H = 39, STEP = 44, FIRST = 90; // in the window

void globe(const Canvas &c, float x, float y, float r, Ink ink) {
    c.ring(x, y, r, 2, ink), c.line(x - r, y, x + r, y, 1.6f, ink), c.line(x, y - r, x, y + r, 1.6f, ink);
    for (float side : {-1.0f, 1.0f}) { // the meridians: an ellipse in short lines
        float px = x, py = y - r;
        for (int i = 1; i <= 10; i++) {
            const float a = float(i) * 0.314159f, nx = x + side * r * 0.52f * std::sin(a), ny = y - r * std::cos(a);
            c.line(px, py, nx, ny, 1.5f, ink), px = nx, py = ny;
        }
    }
}
void cross(const Canvas &c, float x, float y, float r, Ink ink) { c.line(x - r, y - r, x + r, y + r, 3, ink), c.line(x - r, y + r, x + r, y - r, 3, ink); }
} // namespace

Place Menu::window() const {
    const int less = STEP * (COUNT - size(there_));
    return {WINDOW.x, WINDOW.y + less / 2, WINDOW.w, WINDOW.h - less};
}

int Menu::row(float x, float y) const {
    const Place w = window();
    int n = int(std::floor((y - float(w.y + FIRST - (STEP - ROW_H) / 2)) / float(STEP)));
    if (x < float(w.x + ROW_X) || x >= float(w.x + ROW_X + ROW_W) || n < 0) return -1;
    for (int i = 0; i < COUNT; i++)
        if ((there_ >> i & 1) && n-- == 0) return i;
    return -1;
}

void Menu::step(int by) {
    do at_ = (at_ + by + COUNT) % COUNT;
    while (!(there_ >> at_ & 1));
}

bool Menu::act(frontend::Input *in, bool *down, float x, float y, bool title) {
    using namespace frontend;
    const float up = in->circle_y;
    const bool tilts = std::fabs(up) > (tilted_ ? 50 : 100);
    const uint32_t held = in->buttons, pressed = held & ~held_, by_stick = tilts && !tilted_ ? uint32_t(up > 0 ? BTN_UP : BTN_DOWN) : 0;
    held_ = held, tilted_ = tilts;
    const bool lands = *down && !was_down_, lifts = !*down && was_down_;
    was_down_ = *down;
    bool ours = open_ || done_, take = false;
    if (done_) ; // the game is about to start again
    else if (!open_) {
        if (title && size(there_) > 1 && ((pressed & BTN_SELECT) || (lands && BUTTON.holds(x, y)))) open_ = ours = true, at_ = current_, on_ = -1, idle_ = *down;
    } else {
        if ((pressed | by_stick) & BTN_UP) step(-1);
        if ((pressed | by_stick) & BTN_DOWN) step(1);
        if (*down && !idle_) {
            on_ = row(x, y);
            if (on_ >= 0) at_ = on_;
            else if (lands && !window().holds(x, y)) open_ = false; // beside it
        } else if (lifts && !idle_ && on_ >= 0) take = true;
        take |= (pressed & BTN_A) != 0;
        if (pressed & (BTN_B | BTN_SELECT)) open_ = false;
    }
    if (take) open_ = false, done_ = at_ != current_; // the same again only closes it
    if (ours) stale_ |= held, finger_ours_ |= *down;
    stale_ &= held, finger_ours_ &= *down, idle_ &= *down;
    in->buttons = held & ~stale_;
    if (ours) in->circle_x = in->circle_y = 0;
    if (finger_ours_) *down = false;
    return take && done_;
}

void Menu::draw(const Canvas &c) const {
    const Language &now = ALL[current_], &l = ALL[at_];
    c.clear();
    if (!open_) {
        const float w = float(BUTTON.w), h = float(BUTTON.h), word = Canvas::measure(Font::SMALL, now.word), left = w - word - 14;
        c.round(left - 124, 1, word + 136, h - 2, h / 2 - 1, PALE, 235), c.round(left - 122, 3, word + 132, h - 6, h / 2 - 3, NIGHT, 235);
        c.round(left - 114, 9, 72, 22, 11, PALE), c.round(left - 112.5f, 10.5f, 69, 19, 9.5f, DARK);
        // SELECT, as small as it is on the console
        static constexpr struct { float ax, ay, bx, by; int letter; } STROKES[] = {
            {4, 0, 1, 0, 0}, {1, 0, 0, 1.5f, 0}, {0, 1.5f, 1, 3, 0}, {1, 3, 3, 3, 0}, {3, 3, 4, 4.5f, 0}, {4, 4.5f, 3, 6, 0}, {3, 6, 0, 6, 0},
            {0, 0, 0, 6, 1}, {0, 0, 4, 0, 1}, {0, 3, 3, 3, 1}, {0, 6, 4, 6, 1}, {0, 0, 0, 6, 2}, {0, 6, 4, 6, 2}, {0, 0, 0, 6, 3}, {0, 0, 4, 0, 3}, {0, 3, 3, 3, 3}, {0, 6, 4, 6, 3},
            {4, 0, 1, 0, 4}, {1, 0, 0, 1, 4}, {0, 1, 0, 5, 4}, {0, 5, 1, 6, 4}, {1, 6, 4, 6, 4}, {0, 0, 4, 0, 5}, {2, 0, 2, 6, 5}};
        for (const auto &s : STROKES) {
            const float o = left - 101 + float(s.letter) * 8.2f;
            c.line(o + s.ax * 1.45f, 15.6f + s.ay * 1.45f, o + s.bx * 1.45f, 15.6f + s.by * 1.45f, 1.5f, PALE);
        }
        globe(c, left - 21, h / 2, 10.5f, SUN);
        return c.write(Font::SMALL, left, 7, now.word, PALE);
    }
    const float w = float(window().w), h = float(window().h);
    c.round(0, 0, w, h, 22, PALE), c.round(3, 3, w - 6, h - 6, 19, NIGHT);
    globe(c, 46, 34, 13, SUN);
    c.write(Font::BIG, 72, 17, l.title, PALE);
    c.write(Font::SMALL, ROW_X, 54, l.note, DIM);
    int rows = 0;
    for (int i = 0; i < COUNT; i++) {
        if (!(there_ >> i & 1)) continue;
        const float y = float(FIRST + STEP * rows++);
        const bool lit = i == at_;
        c.round(ROW_X, y, ROW_W, ROW_H, 12, lit ? SUN : GLASS);
        c.write(Font::BIG, ROW_X + 22, y + 5, ALL[i].name, lit ? DARK : PALE);
        if (i == current_) { // what the game has now: ticked
            const float x = ROW_X + ROW_W - 34, m = y + ROW_H / 2.0f;
            c.line(x - 8, m, x - 2, m + 6, 3.4f, lit ? DARK : SUN), c.line(x - 2, m + 6, x + 9, m - 7, 3.4f, lit ? DARK : SUN);
        }
    }
    const float low = float(FIRST + STEP * rows) + 8;
    c.ring(ROW_X + 12, low + 13, 8, 2.8f, RED), c.write(Font::SMALL, ROW_X + 30, low, l.take, PALE);
    const float x = w - ROW_X - Canvas::measure(Font::SMALL, l.leave);
    cross(c, x - 18, low + 13, 6.5f, BLUE), c.write(Font::SMALL, x, low, l.leave, PALE);
}

void soon(const Canvas &c, int language) {
    c.round(0, 0, float(c.width), float(c.height), 0, NIGHT);
    globe(c, float(c.width) / 2, float(c.height) / 2 - 56, 30, SUN);
    c.centered(Font::BIG, float(c.width) / 2, float(c.height) / 2, ALL[language].name, PALE);
    c.centered(Font::SMALL, float(c.width) / 2, float(c.height) / 2 + 44, ALL[language].soon, DIM);
}

} // namespace languages
