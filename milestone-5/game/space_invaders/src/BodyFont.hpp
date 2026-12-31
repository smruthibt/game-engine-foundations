#pragma once

// The body font: a small proportional pixel font for running text on the
// rules card (the title and pause screens). Titles, headings and labels stay
// in the engine's pixel font (kit::Text, SDL's 8x8 debug font); this one is
// for sentences, where the debug font's fixed 8-pixel cell and serifs make
// lines wide and slow to read.
//
// No font files and no font library: every glyph is a hand-drawn bitmap in
// BodyFont.cpp, drawn as filled rectangles through the SDL renderer the
// engine already owns. Glyphs are 9 rows tall - 7 above the baseline
// (capitals and ascenders), 2 below (descenders) - and 1 to 7 columns wide,
// with one empty column between letters. Printable ASCII is covered, plus
// the few symbols the card uses (arrows, middle dot, em dash, times sign).

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

namespace si::bodyfont {

constexpr int ROWS = 9;       // rows 0-6 sit above the baseline, rows 7-8 below it
constexpr int CAP_ROWS = 7;   // the height of a capital letter
constexpr int GAP = 1;        // empty columns between two glyphs

// UTF-8 for the non-ASCII symbols the font draws.
constexpr const char *LEFT = "\xE2\x86\x90";     // <-
constexpr const char *RIGHT = "\xE2\x86\x92";    // ->
constexpr const char *DOT = "\xC2\xB7";          // middle dot
constexpr const char *DASH = "\xE2\x80\x94";     // em dash
constexpr const char *TIMES = "\xC3\x97";        // multiplication sign

struct Glyph {
    char32_t code = 0;
    int width = 0;             // columns, at most 8
    uint8_t rows[ROWS] = {};   // bit c set: column c of that row is ink
};

// nullptr when the font has no glyph for that character.
const Glyph *Find(char32_t code);

// UTF-8 to code points. A malformed byte becomes U+FFFD (which has no glyph).
std::u32string Decode(const std::string &utf8);

// The width of one line in font pixels: glyph widths plus the gaps between
// them (none after the last). Missing characters measure as '?'.
int Columns(const std::string &utf8);

// The characters in `utf8` the font cannot draw (they draw as '?').
std::u32string Missing(const std::string &utf8);

// The glyph table is well formed: every glyph has ROWS rows of one width,
// only '.' and '#', and all of printable ASCII is there. `why` names the
// first problem.
bool TableValid(std::string *why = nullptr);

// Draws one line. (x, y) is the top-left of the capital height and `pixel`
// is the size of one font pixel, both in screen pixels. Pixel edges are
// rounded to whole screen pixels, so strokes never blur or leave seams.
void Draw(SDL_Renderer *renderer, float x, float y, const std::string &utf8, SDL_Color color, float pixel);

} // namespace si::bodyfont
