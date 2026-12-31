#pragma once

// Presentation. Game objects are drawn by the engine (systems::Render, which
// reads each object's Transform and Renderable and animates sprite sheets on
// the clock it is given). This class adds what is not a game object: the
// starfield, the field lines, boss telegraphs, the HUD, banners and the
// pause, title, victory and defeat screens. Text and pool bars are the
// engine's GameKit helpers (kit::Text, kit::PoolBar). Everything is laid out
// in the 1920x1080 world and multiplied by the engine's scale when drawn.

#include "Game.hpp"
#include "Sprites.hpp"

#include "engine/Systems.hpp"

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace si {

struct ViewOptions {
    double fps = 0.0;
    bool showStats = false;   // TAB: the pool readout (and fps) in the HUD's right corner
};

class View {
public:
    View();
    void Draw(SDL_Renderer *renderer, const Game &game, engine::TextureCache &textures, const SpriteBank &sprites,
              float scale, double gameSeconds, double realSeconds, const ViewOptions &options);

private:
    struct Star {
        float x, y, size, phase;
        Uint8 base;
    };

    void Background(const Game &game, double gameSeconds);
    void FieldLines(const Game &game, double realSeconds);
    void Telegraphs(const Game &game, double realSeconds);
    void Hud(const Game &game, const SpriteBank &sprites, const ViewOptions &options);
    void Legend(const SpriteBank &sprites);
    void Banner(const Game &game, double realSeconds);
    void TitleScreen(const Game &game, const SpriteBank &sprites, double realSeconds);
    void PauseScreen(const Game &game, const SpriteBank &sprites, double realSeconds);
    void EndScreen(const Game &game, double realSeconds);
    void EnemyLegend(const SpriteBank &sprites, float x, float y, float zoom);

    // The rules card the title and pause screens share: two panels, enemies
    // and pickups on the left, controls and special moves on the right.
    void RulesCard(const Game &game, const SpriteBank &sprites, double realSeconds);
    void CardButton(const std::string &label, double realSeconds);

    // A run of body text in several colours, on one line.
    struct Span {
        std::string text;
        SDL_Color color;
    };
    // A keyboard key drawn as a key cap, or plain words between key caps.
    struct Key {
        std::string label;
        bool cap;
    };

    // Drawing in world units.
    void Fill(float x, float y, float w, float h, SDL_Color c);
    void Outline(float x, float y, float w, float h, SDL_Color c);
    void Line(float x1, float y1, float x2, float y2, SDL_Color c);
    void Text(float x, float y, const std::string &text, SDL_Color c, float zoom);
    void TextCentered(float cx, float y, const std::string &text, SDL_Color c, float zoom);
    void Icon(SDL_Texture *texture, float x, float y, float w, float h, SDL_Color tint, int frame = 0, int frames = 1);
    void Triangle(Vec2 a, Vec2 b, Vec2 c, SDL_Color color);
    // Body text (BodyFont): `unit` is world units per font pixel.
    void Body(float x, float y, const std::string &text, SDL_Color c, float unit);
    void BodyCentered(float cx, float y, const std::string &text, SDL_Color c, float unit);
    float Spans(float x, float y, const std::vector<Span> &spans, float unit);   // returns where the line ends
    void SpansCentered(float cx, float y, const std::vector<Span> &spans, float unit);
    float Keys(float x, float top, const std::vector<Key> &keys);                // returns where the row ends

    std::vector<Star> stars;
    SDL_Renderer *r = nullptr;
    float s = 1.0f;
};

} // namespace si
