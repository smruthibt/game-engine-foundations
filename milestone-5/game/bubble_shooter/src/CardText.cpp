#include "CardText.hpp"

#include "engine/GameKit.hpp"

#include <cstring>
#include <utility>

namespace bubble {

namespace {

// Body glyphs sit a little closer together than headings.
constexpr float BODY_ADVANCE = 7.0f;

float BodyZoom(float px) { return px / 12.0f; }

// The debug font is ASCII only: plain stand-ins for the card's few
// typographic characters.
std::string Ascii(const std::string &text) {
    static const std::pair<const char *, const char *> swaps[] = {
        {"\xC2\xB7", "-"},        // middle dot
        {"\xC3\x97", "x"},        // multiplication sign
        {"\xE2\x80\x94", "-"},    // em dash
        {"\xE2\x85\x93", "1/3"},  // one third
        {"\xE2\x80\xA2", "-"},    // bullet
    };
    std::string out = text;
    for (const auto &[from, to] : swaps) {
        for (size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + std::strlen(to)))
            out.replace(at, std::strlen(from), to);
    }
    return out;
}

} // namespace

void PixelText(SDL_Renderer *renderer, float x, float y, const std::string &text, SDL_Color color, float zoom, float advance) {
    // One glyph at a time, through the engine's kit::Text, so the letter
    // spacing can be tighter than the font's own 8-pixel cell.
    const std::string ascii = Ascii(text);
    char glyph[2] = {0, 0};
    for (size_t i = 0; i < ascii.size(); ++i) {
        if (ascii[i] == ' ') continue;
        glyph[0] = ascii[i];
        engine::kit::Text(renderer, x + static_cast<float>(i) * advance * zoom, y, glyph, color, zoom);
    }
}

float PixelTextWidth(const std::string &text, float zoom, float advance) {
    const std::string ascii = Ascii(text);
    if (ascii.empty()) return 0.0f;
    return (static_cast<float>(ascii.size() - 1) * advance + 8.0f) * zoom;
}

float CardText::Width(const std::string &text, float px) const { return PixelTextWidth(text, BodyZoom(px), BODY_ADVANCE); }

void CardText::Draw(float x, float y, const std::string &text, SDL_Color color, float px) const {
    if (text.empty()) return;
    PixelText(renderer, x, y + px * 0.12f, text, color, BodyZoom(px), BODY_ADVANCE);
}

} // namespace bubble
