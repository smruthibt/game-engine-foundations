#include "BodyFont.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

namespace si::bodyfont {

namespace {

// Each glyph: ROWS rows, top to bottom, separated by spaces; '#' is ink.
// Row 6 rests on the baseline; rows 7 and 8 are for descenders.
struct Source {
    char32_t code;
    const char *rows;
};

// clang-format off
const Source SOURCE[] = {
    {U' ',  "... ... ... ... ... ... ... ... ..."},
    {U'!',  "# # # # # . # . ."},
    {U'"',  "#.# #.# ... ... ... ... ... ... ..."},
    {U'#',  ".#.#. .#.#. ##### .#.#. ##### .#.#. .#.#. ..... ....."},
    {U'$',  "..#.. .#### #.#.. .###. ..#.# ####. ..#.. ..... ....."},
    {U'%',  "##... ##..# ...#. ..#.. .#... #..## ...## ..... ....."},
    {U'&',  ".##.. #..#. #.#.. .#... #.#.# #..#. .##.# ..... ....."},
    {U'\'', "# # . . . . . . ."},
    {U'(',  ".# #. #. #. #. #. .# .. .."},
    {U')',  "#. .# .# .# .# .# #. .. .."},
    {U'*',  "..... ..#.. #.#.# .###. #.#.# ..#.. ..... ..... ....."},
    {U'+',  "..... ..... ..#.. ..#.. ##### ..#.. ..#.. ..... ....."},
    {U',',  ".. .. .. .. .. .. .# #. .."},
    {U'-',  "... ... ... ... ### ... ... ... ..."},
    {U'.',  ". . . . . . # . ."},
    {U'/',  "..# ..# .#. .#. .#. #.. #.. ... ..."},
    {U'0',  ".##. #..# #..# #..# #..# #..# .##. .... ...."},
    {U'1',  ".#. ##. .#. .#. .#. .#. ### ... ..."},
    {U'2',  ".##. #..# ...# ..#. .#.. #... #### .... ...."},
    {U'3',  "###. ...# ...# .##. ...# ...# ###. .... ...."},
    {U'4',  "..#. .##. #.#. #.#. #### ..#. ..#. .... ...."},
    {U'5',  "#### #... ###. ...# ...# #..# .##. .... ...."},
    {U'6',  ".##. #... #... ###. #..# #..# .##. .... ...."},
    {U'7',  "#### ...# ..#. ..#. .#.. .#.. .#.. .... ...."},
    {U'8',  ".##. #..# #..# .##. #..# #..# .##. .... ...."},
    {U'9',  ".##. #..# #..# .### ...# ...# .##. .... ...."},
    {U':',  ". . . # . . # . ."},
    {U';',  ".. .. .. .# .. .. .# #. .."},
    {U'<',  "... ..# .#. #.. .#. ..# ... ... ..."},
    {U'=',  ".... .... .... #### .... #### .... .... ...."},
    {U'>',  "... #.. .#. ..# .#. #.. ... ... ..."},
    {U'?',  ".##. #..# ...# ..#. .#.. .... .#.. .... ...."},
    {U'@',  ".###. #...# #.### #.#.# #.### #.... .###. ..... ....."},
    {U'A',  ".###. #...# #...# ##### #...# #...# #...# ..... ....."},
    {U'B',  "####. #...# #...# ####. #...# #...# ####. ..... ....."},
    {U'C',  ".###. #...# #.... #.... #.... #...# .###. ..... ....."},
    {U'D',  "####. #...# #...# #...# #...# #...# ####. ..... ....."},
    {U'E',  "#### #... #... ###. #... #... #### .... ...."},
    {U'F',  "#### #... #... ###. #... #... #... .... ...."},
    {U'G',  ".###. #...# #.... #.### #...# #...# .#### ..... ....."},
    {U'H',  "#...# #...# #...# ##### #...# #...# #...# ..... ....."},
    {U'I',  "### .#. .#. .#. .#. .#. ### ... ..."},
    {U'J',  "...# ...# ...# ...# ...# #..# .##. .... ...."},
    {U'K',  "#...# #..#. #.#.. ##... #.#.. #..#. #...# ..... ....."},
    {U'L',  "#... #... #... #... #... #... #### .... ...."},
    {U'M',  "#...# ##.## #.#.# #.#.# #...# #...# #...# ..... ....."},
    {U'N',  "#...# #...# ##..# #.#.# #..## #...# #...# ..... ....."},
    {U'O',  ".###. #...# #...# #...# #...# #...# .###. ..... ....."},
    {U'P',  "####. #...# #...# ####. #.... #.... #.... ..... ....."},
    {U'Q',  ".###. #...# #...# #...# #.#.# #..#. .##.# ..... ....."},
    {U'R',  "####. #...# #...# ####. #.#.. #..#. #...# ..... ....."},
    {U'S',  ".###. #...# #.... .###. ....# #...# .###. ..... ....."},
    {U'T',  "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..... ....."},
    {U'U',  "#...# #...# #...# #...# #...# #...# .###. ..... ....."},
    {U'V',  "#...# #...# #...# #...# #...# .#.#. ..#.. ..... ....."},
    {U'W',  "#...# #...# #...# #.#.# #.#.# #.#.# .#.#. ..... ....."},
    {U'X',  "#...# #...# .#.#. ..#.. .#.#. #...# #...# ..... ....."},
    {U'Y',  "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#.. ..... ....."},
    {U'Z',  "##### ....# ...#. ..#.. .#... #.... ##### ..... ....."},
    {U'[',  "## #. #. #. #. #. ## .. .."},
    {U'\\', "#.. #.. .#. .#. .#. ..# ..# ... ..."},
    {U']',  "## .# .# .# .# .# ## .. .."},
    {U'^',  ".#. #.# ... ... ... ... ... ... ..."},
    {U'_',  ".... .... .... .... .... .... .... #### ...."},
    {U'`',  "#. .# .. .. .. .. .. .. .."},
    {U'a',  ".... .... .##. ...# .### #..# .### .... ...."},
    {U'b',  "#... #... ###. #..# #..# #..# ###. .... ...."},
    {U'c',  ".... .... .### #... #... #... .### .... ...."},
    {U'd',  "...# ...# .### #..# #..# #..# .### .... ...."},
    {U'e',  ".... .... .##. #..# #### #... .### .... ...."},
    {U'f',  "..## .#.. ###. .#.. .#.. .#.. .#.. .... ...."},
    {U'g',  ".... .... .### #..# #..# #..# .### ...# .##."},
    {U'h',  "#... #... ###. #..# #..# #..# #..# .... ...."},
    {U'i',  "# . # # # # # . ."},
    {U'j',  "..# ... ..# ..# ..# ..# ..# #.# .#."},
    {U'k',  "#... #... #..# #.#. ##.. #.#. #..# .... ...."},
    {U'l',  "#. #. #. #. #. #. .# .. .."},
    {U'm',  "..... ..... ##.#. #.#.# #.#.# #.#.# #.#.# ..... ....."},
    {U'n',  ".... .... ###. #..# #..# #..# #..# .... ...."},
    {U'o',  ".... .... .##. #..# #..# #..# .##. .... ...."},
    {U'p',  ".... .... ###. #..# #..# #..# ###. #... #..."},
    {U'q',  ".... .... .### #..# #..# #..# .### ...# ...#"},
    {U'r',  ".... .... #.## ##.. #... #... #... .... ...."},
    {U's',  ".... .... .### #... .##. ...# ###. .... ...."},
    {U't',  "... .#. ### .#. .#. .#. ..# ... ..."},
    {U'u',  ".... .... #..# #..# #..# #..# .### .... ...."},
    {U'v',  "..... ..... #...# #...# .#.#. .#.#. ..#.. ..... ....."},
    {U'w',  "..... ..... #...# #...# #.#.# #.#.# .#.#. ..... ....."},
    {U'x',  "..... ..... #...# .#.#. ..#.. .#.#. #...# ..... ....."},
    {U'y',  ".... .... #..# #..# #..# #..# .### ...# .##."},
    {U'z',  ".... .... #### ...# .##. #... #### .... ...."},
    {U'{',  ".## .#. .#. #.. .#. .#. .## ... ..."},
    {U'|',  "# # # # # # # # ."},
    {U'}',  "##. .#. .#. ..# .#. .#. ##. ... ..."},
    {U'~',  ".... .... .#.# #.#. .... .... .... .... ...."},
    {U'←', "....... ..#.... .#..... ####### .#..... ..#.... ....... ....... ......."},   // left arrow
    {U'→', "....... ....#.. .....#. ####### .....#. ....#.. ....... ....... ......."},   // right arrow
    {U'·', ".. .. .. ## ## .. .. .. .."},                                                  // middle dot
    {U'—', "...... ...... ...... ...... ###### ...... ...... ...... ......"},              // em dash
    {U'×', "..... ..... #...# .#.#. ..#.. .#.#. #...# ..... ....."},                      // times
};
// clang-format on

struct Table {
    std::vector<Glyph> glyphs;
    std::string problem;   // empty when every source glyph parsed
};

Table Build() {
    Table t;
    for (const Source &src : SOURCE) {
        Glyph g;
        g.code = src.code;
        int row = 0, col = 0;
        bool bad = false;
        for (const char *p = src.rows;; ++p) {
            const char ch = *p;
            if (ch == ' ' || ch == '\0') {
                if (row >= ROWS) bad = true;
                else if (row == 0) g.width = col;
                else if (col != g.width) bad = true;
                ++row;
                col = 0;
                if (ch == '\0') break;
                continue;
            }
            if ((ch != '#' && ch != '.') || col >= 8) {
                bad = true;
            } else if (ch == '#' && row < ROWS) {
                g.rows[row] = static_cast<uint8_t>(g.rows[row] | (1u << col));
            }
            ++col;
        }
        if (row != ROWS || g.width <= 0) bad = true;
        if (bad && t.problem.empty()) {
            char line[64];
            std::snprintf(line, sizeof line, "glyph U+%04X is malformed", static_cast<unsigned>(src.code));
            t.problem = line;
        }
        t.glyphs.push_back(g);
    }
    return t;
}

const Table &TheTable() {
    static const Table table = Build();
    return table;
}

} // namespace

const Glyph *Find(char32_t code) {
    const Table &t = TheTable();
    // Printable ASCII is stored in order from ' ', so it is a direct index.
    if (code >= 0x20 && code <= 0x7E) {
        const size_t i = static_cast<size_t>(code - 0x20);
        if (i < t.glyphs.size() && t.glyphs[i].code == code) return &t.glyphs[i];
    }
    for (const Glyph &g : t.glyphs) {
        if (g.code == code) return &g;
    }
    return nullptr;
}

std::u32string Decode(const std::string &utf8) {
    std::u32string out;
    out.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();) {
        const auto b = static_cast<unsigned char>(utf8[i]);
        int extra = 0;
        char32_t cp = 0;
        if (b < 0x80) {
            cp = b;
        } else if ((b & 0xE0) == 0xC0) {
            cp = b & 0x1F;
            extra = 1;
        } else if ((b & 0xF0) == 0xE0) {
            cp = b & 0x0F;
            extra = 2;
        } else if ((b & 0xF8) == 0xF0) {
            cp = b & 0x07;
            extra = 3;
        } else {
            out.push_back(U'�');
            ++i;
            continue;
        }
        if (i + static_cast<size_t>(extra) >= utf8.size()) {   // cut off before its last byte
            out.push_back(U'�');
            break;
        }
        bool ok = true;
        for (int k = 1; k <= extra; ++k) {
            const auto c = static_cast<unsigned char>(utf8[i + static_cast<size_t>(k)]);
            if ((c & 0xC0) != 0x80) ok = false;
            cp = (cp << 6) | (c & 0x3F);
        }
        out.push_back(ok ? cp : U'�');
        i += ok ? static_cast<size_t>(extra) + 1 : 1;
    }
    return out;
}

int Columns(const std::string &utf8) {
    const Glyph *fallback = Find(U'?');
    int columns = 0;
    bool first = true;
    for (char32_t cp : Decode(utf8)) {
        const Glyph *g = Find(cp);
        if (!g) g = fallback;
        columns += (first ? 0 : GAP) + g->width;
        first = false;
    }
    return columns;
}

std::u32string Missing(const std::string &utf8) {
    std::u32string missing;
    for (char32_t cp : Decode(utf8)) {
        if (!Find(cp)) missing.push_back(cp);
    }
    return missing;
}

bool TableValid(std::string *why) {
    const Table &t = TheTable();
    std::string problem = t.problem;
    for (char32_t c = 0x20; problem.empty() && c <= 0x7E; ++c) {
        if (!Find(c)) {
            char line[64];
            std::snprintf(line, sizeof line, "no glyph for '%c'", static_cast<char>(c));
            problem = line;
        }
    }
    if (why) *why = problem;
    return problem.empty();
}

void Draw(SDL_Renderer *renderer, float x, float y, const std::string &utf8, SDL_Color color, float pixel) {
    if (!renderer || utf8.empty() || pixel <= 0.0f) return;
    const Glyph *fallback = Find(U'?');
    static std::vector<SDL_FRect> rects;   // reused between calls: no allocation per line once warm
    rects.clear();

    // A font pixel's edges, rounded to whole screen pixels: neighbouring
    // pixels share an edge exactly, and every stroke stays sharp.
    auto edgeX = [&](int column) { return std::round(x + static_cast<float>(column) * pixel); };
    auto edgeY = [&](int row) { return std::round(y + static_cast<float>(row) * pixel); };

    int pen = 0;
    for (char32_t cp : Decode(utf8)) {
        const Glyph *g = Find(cp);
        if (!g) {
            static std::set<char32_t> reported;
            if (reported.insert(cp).second) SDL_Log("[space_invaders] body font has no glyph for U+%04X", static_cast<unsigned>(cp));
            g = fallback;
        }
        for (int row = 0; row < ROWS; ++row) {
            const unsigned bits = g->rows[row];
            // One rectangle per horizontal run of ink, not per pixel.
            for (int c = 0; c < g->width;) {
                if (!(bits & (1u << c))) {
                    ++c;
                    continue;
                }
                const int start = c;
                while (c < g->width && (bits & (1u << c))) ++c;
                const float x0 = edgeX(pen + start), x1 = std::max(edgeX(pen + c), x0 + 1.0f);
                const float y0 = edgeY(row), y1 = std::max(edgeY(row + 1), y0 + 1.0f);
                rects.push_back(SDL_FRect{x0, y0, x1 - x0, y1 - y0});
            }
        }
        pen += g->width + GAP;
    }
    if (rects.empty()) return;
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderFillRects(renderer, rects.data(), static_cast<int>(rects.size()));
}

} // namespace si::bodyfont
