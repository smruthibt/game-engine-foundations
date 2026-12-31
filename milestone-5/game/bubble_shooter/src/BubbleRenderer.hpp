#pragma once

// Drawing. Both Worlds go through the engine's systems::Render (every
// bubble, the projectile, walls, ceiling, danger line, every effect), with a
// Camera and the engine's Scaling factor; text and pool bars go through
// engine::kit::Text and kit::PoolBar. What the engine has no primitive for -
// a rotated launcher barrel, the dotted guide, panels, overlays - is drawn
// here with SDL through the same camera transform.

#include "BubbleGame.hpp"
#include "CardText.hpp"

#include "engine/Components.hpp"
#include "engine/Systems.hpp"

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace bubble {

// The world-to-window mapping for one frame: the engine's scale factor (in
// Proportional mode the 1920x1080 design space fits the window), centred by
// a Camera whose position is the letterbox margin in world units.
struct View {
    float scale = 1.0f;
    engine::Camera camera;
    engine::Vec2 ToScreen(engine::Vec2 world) const {
        return {(world.x - camera.position.x) * scale, (world.y - camera.position.y) * scale};
    }
    static View For(int windowWidth, int windowHeight, float scale);
};

class BubbleRenderer {
public:
    explicit BubbleRenderer(SDL_Renderer *renderer);
    int TextureCount() const { return textureCount; }
    void Draw(const BubbleGame &game, const View &view, double gameSeconds, double realSeconds);

private:
    void Guide(const BubbleGame &game, const View &view);
    void LauncherAndQueue(const BubbleGame &game, const View &view);
    void BoardMarks(const BubbleGame &game, const View &view, double realSeconds);
    void Messages(const BubbleGame &game, const View &view);
    // The minimal in-game HUD: score, combo, next drop, precision, a key hint, pools.
    void Hud(const BubbleGame &game, const View &view);
    // The full rules, before the first shot (Phase::Intro) and while paused.
    void RulesCard(const View &view, bool paused, double realSeconds);
    struct Run {
        std::string text;
        SDL_Color color;
    };
    // Card typography, in world units, all in the pixel font: headings, body text, wrapped
    // paragraphs (returns the y below the last line; `draw` false only measures).
    void Heading(const View &view, float x, float y, const char *text, SDL_Color color = SDL_Color{120, 200, 255, 255},
                 float zoom = 2.0f);
    void Body(const View &view, float x, float y, const std::string &text, SDL_Color color, float px = 18.0f);
    float BodyWidth(const View &view, const std::string &text, float px = 18.0f);
    float Paragraph(const View &view, float x, float y, float width, const std::vector<Run> &runs, bool draw = true,
                    float px = 18.0f);
    void Bullet(const View &view, float x, float y);
    void Keycap(const View &view, float x, float y, float w, const char *label,
                SDL_Color fill = SDL_Color{34, 40, 66, 255}, SDL_Color ink = SDL_Color{232, 236, 248, 255}, float zoom = 1.25f);
    void ArrowCap(const View &view, float x, float y, int direction);
    float Divider(const View &view, float x, float y, float width);
    void EndCard(const BubbleGame &game, const View &view, double realSeconds);

    void Text(const View &view, float x, float y, const char *text, SDL_Color color, float zoom = 2.0f);
    void TextCentered(const View &view, float cx, float y, const char *text, SDL_Color color, float zoom = 2.0f);
    void TextRight(const View &view, float right, float y, const char *text, SDL_Color color, float zoom = 2.0f);
    void Rect(const View &view, float x, float y, float w, float h, SDL_Color color, bool fill = true);
    void Bar(const View &view, float x, float y, float w, float h, float fraction, SDL_Color color);
    void Sprite(const View &view, const char *name, engine::Vec2 center, float size, Uint8 alpha = 255);
    void Dots(const View &view, engine::Vec2 a, engine::Vec2 b, SDL_Color color, float spacing, float size);

    SDL_Renderer *renderer;
    engine::TextureCache textures;
    CardText cardText;
    int textureCount = 0;
};

} // namespace bubble
