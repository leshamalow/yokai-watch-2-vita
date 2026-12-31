#pragma once
// What the port draws by itself, by the processor: round shapes and words, for its own few screens. Nothing here is the Vita's own, so that
// vita/tests can look at them on a PC.
#include <cstdint>
#include <string>

struct Ink {
    int r, g, b;
};
enum class Font { BIG, SMALL };

struct Canvas { // 8 bits each: red lowest, then green, blue and how much is covered; the colors come multiplied by that
    uint32_t *to;
    int width, height, stride;

    void clear() const; // to nothing at all
    void mix(int x, int y, Ink c, int much) const; // of 255
    void round(float x, float y, float w, float h, float radius, Ink c, int much = 255) const;
    void ring(float x, float y, float radius, float thick, Ink c) const; // around a point
    void line(float ax, float ay, float bx, float by, float thick, Ink c) const;
    // `text` is UTF-8; a letter there is no picture of is left out
    static float measure(Font font, const std::string &text);
    static int high(Font font); // of a line, from one to the next
    void write(Font font, float x, float y, const std::string &text, Ink c) const; // from its upper left corner
    void centered(Font font, float x, float y, const std::string &text, Ink c) const { write(font, x - measure(font, text) / 2, y, text, c); }
    int paragraph(Font font, float x, float y, float wide, const std::string &text, Ink c) const; // broken between words; where the next line would be
};
