// The rules card's body font: the glyph table is well formed, covers what
// the card writes, and measures lines the way it draws them.
#include "BodyFont.hpp"
#include "TestHarness.hpp"

#include <string>

using namespace si;
using sitest::Check;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Body font verification\n");

    sitest::Section("The glyph table");
    {
        std::string why;
        const bool valid = bodyfont::TableValid(&why);
        if (!valid) std::printf("        %s\n", why.c_str());
        Check(valid, "every glyph has 9 rows of one width; all printable ASCII is there");
        bool narrow = true;
        for (char32_t c = 0x20; c <= 0x7E; ++c) {
            const bodyfont::Glyph *g = bodyfont::Find(c);
            if (!g || g->width < 1 || g->width > 7) narrow = false;
        }
        Check(narrow, "glyphs are 1 to 7 columns wide (proportional, not a fixed cell)");
        Check(bodyfont::Find(U'i')->width < bodyfont::Find(U'm')->width, "'i' is narrower than 'm'");
        bool descends = false;
        for (int row = bodyfont::CAP_ROWS; row < bodyfont::ROWS; ++row) descends = descends || bodyfont::Find(U'g')->rows[row];
        Check(descends, "'g' has a descender below the baseline");
        bool capsStayUp = true;
        for (char32_t c = U'A'; c <= U'Z'; ++c) {
            for (int row = bodyfont::CAP_ROWS; row < bodyfont::ROWS; ++row) capsStayUp = capsStayUp && !bodyfont::Find(c)->rows[row];
        }
        Check(capsStayUp, "capitals sit on the baseline");
    }

    sitest::Section("The card's symbols");
    {
        for (const char *symbol : {bodyfont::LEFT, bodyfont::RIGHT, bodyfont::DOT, bodyfont::DASH, bodyfont::TIMES}) {
            const std::u32string cps = bodyfont::Decode(symbol);
            Check(cps.size() == 1 && bodyfont::Find(cps[0]) != nullptr, "a UTF-8 symbol decodes to one drawable character");
        }
        const std::string objective = std::string("Lose all 3 lives") + bodyfont::DASH + "or let invaders reach the defense line" +
                                      bodyfont::DASH + "and the game ends.";
        Check(bodyfont::Missing(objective).empty(), "the objective line has a glyph for every character");
        Check(bodyfont::Missing("Press both at once (within 0.12 s) - Cooldown 0.9 s").empty(),
              "digits, brackets and punctuation are all drawable");
        Check(bodyfont::Missing("\xE2\x82\xAC").size() == 1, "a character it cannot draw is reported (the euro sign)");
        Check(bodyfont::Decode("\xE2\x86").size() == 1 && bodyfont::Decode("\xE2\x86")[0] == U'�',
              "a cut-off UTF-8 sequence becomes one replacement character");
    }

    sitest::Section("Measuring");
    {
        Check(bodyfont::Columns("") == 0, "an empty line is 0 wide");
        Check(bodyfont::Columns("i") == bodyfont::Find(U'i')->width, "one glyph: its own width, no gap after it");
        const int ab = bodyfont::Find(U'a')->width + bodyfont::GAP + bodyfont::Find(U'b')->width;
        Check(bodyfont::Columns("ab") == ab, "two glyphs: both widths and one gap", bodyfont::Columns("ab"), ab);
        Check(bodyfont::Columns("Move") + bodyfont::GAP + bodyfont::Columns(" fast") == bodyfont::Columns("Move fast"),
              "spans drawn one after another measure the same as the whole line");
        Check(bodyfont::Columns(bodyfont::LEFT) == bodyfont::Find(U'←')->width, "a multi-byte symbol is one glyph wide");
        // The card's longest line fits its 720-unit panel at the body size (8/3 world units per font pixel).
        const float longest = static_cast<float>(bodyfont::Columns("Press together to fire three shots that way")) * 8.0f / 3.0f;
        Check(longest < 720.0f, "the card's longest special-move line fits inside its panel", longest, 720.0);
    }

    return sitest::Finish("si_bodyfont_test");
}
