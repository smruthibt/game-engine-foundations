#pragma once

// The rules card's text, in the engine's pixel font.
//
// engine::kit::Text draws SDL's 8x8 debug font with an 8-pixel letter cell.
// The card draws the same font one glyph at a time so its letter spacing can
// be tighter (`advance`), for headings and for the smaller body text. The
// font is ASCII only, so the few typographic characters in the card's copy
// (middle dot, multiplication sign, one third) get plain stand-ins.
//
// Everything here works in screen pixels; the renderer converts.

#include <SDL3/SDL.h>

#include <string>

namespace bubble {

// The pixel font with adjustable letter spacing: `advance` is the distance
// between glyph starts, in glyph pixels (the font's cell is 8).
void PixelText(SDL_Renderer *renderer, float x, float y, const std::string &text, SDL_Color color, float zoom,
               float advance = 7.5f);
float PixelTextWidth(const std::string &text, float zoom, float advance = 7.5f);

// Body text for the card, sized by `px` (screen pixels per line of text):
// the pixel font at a zoom of px / 12, with tighter spacing than headings.
class CardText {
public:
    explicit CardText(SDL_Renderer *r) : renderer(r) {}
    float Width(const std::string &text, float px) const;
    void Draw(float x, float y, const std::string &text, SDL_Color color, float px) const;

private:
    SDL_Renderer *renderer;
};

} // namespace bubble
