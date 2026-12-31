#include "BubbleRenderer.hpp"

#include "BubbleTextures.hpp"

#include "engine/GameKit.hpp"
#include "engine/Memory.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace bubble {

namespace {

const SDL_Color INK{232, 236, 248, 255};
const SDL_Color DIM{140, 148, 176, 255};
const SDL_Color FAINT{96, 104, 136, 255};
const SDL_Color HEAD{120, 200, 255, 255};
const SDL_Color GOLD{255, 214, 90, 255};
const SDL_Color CYAN{110, 230, 255, 255};
const SDL_Color RED{255, 92, 100, 255};
const SDL_Color ORANGE{255, 156, 64, 255};
const SDL_Color GREEN{110, 220, 130, 255};
const SDL_Color EDGE{58, 70, 112, 255};

// The minimal HUD hugs the board: left of it, right-aligned; right of it, left-aligned.
constexpr float HUD_LEFT_EDGE = BOARD_LEFT - 46.0f;    // right edge of the left column
constexpr float HUD_RIGHT_X = BOARD_RIGHT + 46.0f;     // left edge of the right column

SDL_FColor F(SDL_Color c, float alpha = 1.0f) { return SDL_FColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * alpha}; }

} // namespace

View View::For(int windowWidth, int windowHeight, float scale) {
    View v;
    v.scale = scale > 0.0f ? scale : 1.0f;
    // Centre the 1920x1080 design space: the camera's top-left is the margin,
    // in world units. systems::Render applies (world - camera) * scale.
    v.camera.position = {-(static_cast<float>(windowWidth) - 1920.0f * v.scale) * 0.5f / v.scale,
                         -(static_cast<float>(windowHeight) - 1080.0f * v.scale) * 0.5f / v.scale};
    v.camera.view = {static_cast<float>(windowWidth) / v.scale, static_cast<float>(windowHeight) / v.scale};
    return v;
}

BubbleRenderer::BubbleRenderer(SDL_Renderer *r) : renderer(r), cardText(r) { textureCount = MakeTextures(renderer, textures); }

// --- primitives in world units -----------------------------------------------------------

void BubbleRenderer::Text(const View &view, float x, float y, const char *text, SDL_Color color, float zoom) {
    const engine::Vec2 p = view.ToScreen({x, y});
    engine::kit::Text(renderer, p.x, p.y, text, color, zoom * view.scale);
}

void BubbleRenderer::TextCentered(const View &view, float cx, float y, const char *text, SDL_Color color, float zoom) {
    const float width = 8.0f * zoom * static_cast<float>(std::strlen(text));   // the debug font is 8 px a glyph
    Text(view, cx - width * 0.5f, y, text, color, zoom);
}

void BubbleRenderer::TextRight(const View &view, float right, float y, const char *text, SDL_Color color, float zoom) {
    Text(view, right - 8.0f * zoom * static_cast<float>(std::strlen(text)), y, text, color, zoom);
}

void BubbleRenderer::Rect(const View &view, float x, float y, float w, float h, SDL_Color color, bool fill) {
    const engine::Vec2 p = view.ToScreen({x, y});
    const SDL_FRect rect{p.x, p.y, w * view.scale, h * view.scale};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    if (fill) SDL_RenderFillRect(renderer, &rect);
    else SDL_RenderRect(renderer, &rect);
}

void BubbleRenderer::Bar(const View &view, float x, float y, float w, float h, float fraction, SDL_Color color) {
    Rect(view, x, y, w, h, SDL_Color{44, 50, 74, 255});
    Rect(view, x, y, w * std::clamp(fraction, 0.0f, 1.0f), h, color);
}

void BubbleRenderer::Sprite(const View &view, const char *name, engine::Vec2 center, float size, Uint8 alpha) {
    SDL_Texture *texture = textures.Get(renderer, name);
    if (!texture) return;
    const engine::Vec2 p = view.ToScreen({center.x - size * 0.5f, center.y - size * 0.5f});
    const SDL_FRect dst{p.x, p.y, size * view.scale, size * view.scale};
    SDL_SetTextureColorMod(texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(texture, alpha);
    SDL_RenderTexture(renderer, texture, nullptr, &dst);
    SDL_SetTextureAlphaMod(texture, 255);
}

void BubbleRenderer::Dots(const View &view, engine::Vec2 a, engine::Vec2 b, SDL_Color color, float spacing, float size) {
    SDL_Texture *dot = textures.Get(renderer, "fx_shard");
    if (!dot) return;
    const float length = Distance(a, b);
    SDL_SetTextureColorMod(dot, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(dot, color.a);
    for (float s = 0.0f; s <= length; s += spacing) {
        const float t = length > 0.0f ? s / length : 0.0f;
        const engine::Vec2 p = view.ToScreen({a.x + (b.x - a.x) * t - size * 0.5f, a.y + (b.y - a.y) * t - size * 0.5f});
        const SDL_FRect dst{p.x, p.y, size * view.scale, size * view.scale};
        SDL_RenderTexture(renderer, dot, nullptr, &dst);
    }
    SDL_SetTextureColorMod(dot, 255, 255, 255);
    SDL_SetTextureAlphaMod(dot, 255);
}

// --- the frame -----------------------------------------------------------------------------

void BubbleRenderer::Draw(const BubbleGame &game, const View &view, double gameSeconds, double realSeconds) {
    SDL_SetRenderDrawColor(renderer, 10, 12, 24, 255);
    SDL_RenderClear(renderer);

    // The engine draws every object of both Worlds: board background, walls,
    // ceiling, danger line, bubbles, the projectile; then pops, shards and
    // falling bubbles. Sprites are the procedural textures in `textures`.
    engine::systems::Render(game.BoardWorld(), renderer, view.camera, view.scale, gameSeconds, &textures);
    BoardMarks(game, view, realSeconds);
    engine::systems::Render(game.FxWorld(), renderer, view.camera, view.scale, gameSeconds, &textures);

    Guide(game, view);
    LauncherAndQueue(game, view);
    Messages(game, view);

    const bool paused = game.Paused() && game.GetPhase() == Phase::Playing;
    if (game.GetPhase() != Phase::Intro && !paused) Hud(game, view);   // the card covers it otherwise
    if (game.GetPhase() == Phase::Intro) RulesCard(view, false, realSeconds);
    else if (paused) RulesCard(view, true, realSeconds);
    else if (game.GetPhase() != Phase::Playing) EndCard(game, view, realSeconds);
}

void BubbleRenderer::BoardMarks(const BubbleGame &game, const View &view, double realSeconds) {
    const Layout &layout = game.GetLayout();
    // The descent countdown, as a bar under the ceiling.
    const float fraction = game.DescentRemaining() / std::max(0.001f, game.DescentPeriodNow());
    const SDL_Color countdown = game.Precision() == PrecisionState::Active ? CYAN : ORANGE;
    Rect(view, BOARD_LEFT, layout.ceilingY - 7.0f, BOARD_WIDTH * std::clamp(fraction, 0.0f, 1.0f), 5.0f, countdown);

    // The danger line pulses when the board is within a row and a half of it.
    const float rows = game.RowsToDanger();
    if (game.GetPhase() == Phase::Playing && rows < 1.5f) {
        const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(realSeconds * 9.0));
        Rect(view, BOARD_LEFT, DANGER_Y - 5.0f, BOARD_WIDTH, 10.0f,
             SDL_Color{255, 60, 70, static_cast<Uint8>(60.0f + 150.0f * pulse)});
    }
    Text(view, BOARD_RIGHT - 104.0f, DANGER_Y + 10.0f, "DANGER", RED, 1.75f);
}

void BubbleRenderer::Guide(const BubbleGame &game, const View &view) {
    if (game.GetPhase() != Phase::Playing) return;
    const bubble::Guide guide = game.ComputeGuide();
    SDL_Texture *dot = textures.Get(renderer, "fx_shard");
    if (!dot) return;
    const SDL_Color color = guide.extended ? CYAN : INK;
    const float spacing = 26.0f, skip = 64.0f;   // start past the barrel
    float along = 0.0f, nextDot = skip;
    float total = 0.0f;
    for (size_t i = 1; i < guide.path.size(); ++i) total += Distance(guide.path[i - 1], guide.path[i]);
    for (size_t i = 1; i < guide.path.size(); ++i) {
        const engine::Vec2 a = guide.path[i - 1], b = guide.path[i];
        const float length = Distance(a, b);
        while (length > 0.0f && nextDot <= along + length) {
            const float t = (nextDot - along) / length;
            const engine::Vec2 p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
            const float fade = guide.extended ? 0.9f : std::max(0.15f, 1.0f - nextDot / std::max(total, 1.0f) * 0.85f);
            const float size = guide.extended ? 11.0f : 9.0f;
            const engine::Vec2 s = view.ToScreen({p.x - size * 0.5f, p.y - size * 0.5f});
            const SDL_FRect dst{s.x, s.y, size * view.scale, size * view.scale};
            SDL_SetTextureColorMod(dot, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(dot, static_cast<Uint8>(230.0f * fade));
            SDL_RenderTexture(renderer, dot, nullptr, &dst);
            nextDot += spacing;
        }
        along += length;
    }
    SDL_SetTextureColorMod(dot, 255, 255, 255);
    SDL_SetTextureAlphaMod(dot, 255);
    // Precision mode shows where the shot will come to rest.
    if (guide.landing) {
        const engine::Vec2 c = game.GetBoard().Grid().Center(*guide.landing, game.GetLayout());
        Sprite(view, BubbleGame::SpriteFor(game.Current()), c, BUBBLE_DIAMETER, 110);
        if (SDL_Texture *ring = textures.Get(renderer, "fx_ring")) {
            const engine::Vec2 s = view.ToScreen({c.x - 38.0f, c.y - 38.0f});
            const SDL_FRect dst{s.x, s.y, 76.0f * view.scale, 76.0f * view.scale};
            SDL_SetTextureColorMod(ring, CYAN.r, CYAN.g, CYAN.b);
            SDL_RenderTexture(renderer, ring, nullptr, &dst);
            SDL_SetTextureColorMod(ring, 255, 255, 255);
        }
    }
}

void BubbleRenderer::LauncherAndQueue(const BubbleGame &game, const View &view) {
    const engine::Vec2 pivot{LAUNCHER_X, LAUNCHER_Y};
    const engine::Vec2 d = AimDirection(game.Aim());
    const engine::Vec2 n{-d.y, d.x};
    const float length = 96.0f, half = 18.0f;
    auto vertex = [&](engine::Vec2 world, SDL_FColor color) {
        const engine::Vec2 s = view.ToScreen(world);
        return SDL_Vertex{SDL_FPoint{s.x, s.y}, color, SDL_FPoint{0, 0}};
    };
    // The barrel: the one rotated shape, which systems::Render (boxes and
    // sprites) cannot draw.
    const engine::Vec2 tip{pivot.x + d.x * length, pivot.y + d.y * length};
    const SDL_FColor breech = F(SDL_Color{110, 124, 160, 255}), muzzle = F(SDL_Color{190, 204, 236, 255});
    const SDL_Vertex barrel[4] = {
        vertex({pivot.x + n.x * half, pivot.y + n.y * half}, breech),
        vertex({pivot.x - n.x * half, pivot.y - n.y * half}, breech),
        vertex({tip.x - n.x * half * 0.8f, tip.y - n.y * half * 0.8f}, muzzle),
        vertex({tip.x + n.x * half * 0.8f, tip.y + n.y * half * 0.8f}, muzzle),
    };
    const int quad[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, barrel, 4, quad, 6);

    // The base: a dome.
    constexpr int SEGMENTS = 24;
    SDL_Vertex dome[SEGMENTS + 2];
    int indices[SEGMENTS * 3];
    dome[0] = vertex(pivot, F(SDL_Color{60, 70, 104, 255}));
    for (int i = 0; i <= SEGMENTS; ++i) {
        const float a = 3.14159265f + 3.14159265f * static_cast<float>(i) / SEGMENTS;
        dome[i + 1] = vertex({pivot.x + std::cos(a) * 58.0f, pivot.y + std::sin(a) * 58.0f + 18.0f},
                             F(SDL_Color{84, 96, 136, 255}));
    }
    for (int i = 0; i < SEGMENTS; ++i) {
        indices[i * 3] = 0;
        indices[i * 3 + 1] = i + 1;
        indices[i * 3 + 2] = i + 2;
    }
    SDL_RenderGeometry(renderer, nullptr, dome, SEGMENTS + 2, indices, SEGMENTS * 3);
    Rect(view, pivot.x - 70.0f, pivot.y + 18.0f, 140.0f, 10.0f, SDL_Color{84, 96, 136, 255});

    // The loaded shot sits in the breech; dimmed while the last one is in flight.
    const bool loaded = !game.ShotInFlight() && game.GetPhase() == Phase::Playing;
    Sprite(view, BubbleGame::SpriteFor(game.Current()), pivot, BUBBLE_DIAMETER, loaded ? 255 : 120);
    const engine::Vec2 nextAt{pivot.x + 124.0f, pivot.y + 26.0f};
    Sprite(view, BubbleGame::SpriteFor(game.Next()), nextAt, 44.0f);
    TextCentered(view, nextAt.x, nextAt.y + 30.0f, "NEXT", DIM, 1.5f);
}

void BubbleRenderer::Messages(const BubbleGame &game, const View &view) {
    for (const Feedback &f : game.Messages()) {
        if (f.life <= 0.0f || f.age >= f.life) continue;
        const float k = f.age / f.life;
        const Uint8 alpha = static_cast<Uint8>(255.0f * std::clamp(1.4f * (1.0f - k), 0.0f, 1.0f));
        const float y = f.position.y - 46.0f * f.age - 12.0f;
        const float x = std::clamp(f.position.x, BOARD_LEFT + 110.0f, BOARD_RIGHT - 110.0f);
        TextCentered(view, x + 2.0f, y + 2.0f, f.text, SDL_Color{0, 0, 0, alpha}, 2.25f);
        TextCentered(view, x, y, f.text, SDL_Color{f.color.r, f.color.g, f.color.b, alpha}, 2.25f);
    }
}

// The whole in-game HUD: score (and a combo only while one runs) on the
// left; the next drop, precision and a short controls list on the right,
// with a two-line pool readout under it when TAB has turned it on.
// Everything else is on the rules card.
void BubbleRenderer::Hud(const BubbleGame &game, const View &view) {
    char line[96];

    // Left of the board.
    TextRight(view, HUD_LEFT_EDGE, 110.0f, "SCORE", DIM, 1.75f);
    std::snprintf(line, sizeof line, "%d", game.Score());
    TextRight(view, HUD_LEFT_EDGE, 136.0f, line, GOLD, 5.0f);
    if (game.Combo() >= 2) {
        std::snprintf(line, sizeof line, "x%d COMBO", game.ComboMultiplier());
        TextRight(view, HUD_LEFT_EDGE, 196.0f, line, GOLD, 2.5f);
    }

    // Right of the board: the next drop...
    const float x = HUD_RIGHT_X, w = 220.0f;
    const bool slowed = game.Precision() == PrecisionState::Active;
    Text(view, x, 110.0f, "NEXT DROP", DIM, 1.75f);
    std::snprintf(line, sizeof line, "%.1f s", static_cast<double>(game.DescentRemaining()));
    Text(view, x, 136.0f, line, slowed ? CYAN : ORANGE, 3.5f);
    Bar(view, x, 172.0f, w, 6.0f, game.DescentRemaining() / std::max(0.001f, game.DescentPeriodNow()), slowed ? CYAN : ORANGE);
    if (slowed) Text(view, x, 186.0f, "slowed to 1/3", CYAN, 1.5f);

    // ...and precision.
    Text(view, x, 236.0f, "PRECISION", DIM, 1.75f);
    switch (game.Precision()) {
    case PrecisionState::Ready:
        Text(view, x, 262.0f, "READY", GREEN, 2.5f);
        Text(view, x, 292.0f, "LEFT + RIGHT", FAINT, 1.5f);
        break;
    case PrecisionState::Active:
        std::snprintf(line, sizeof line, "ON  %.1f s", static_cast<double>(game.PrecisionRemaining()));
        Text(view, x, 262.0f, line, CYAN, 2.5f);
        Bar(view, x, 292.0f, w, 6.0f, game.PrecisionRemaining() / PRECISION_DURATION, CYAN);
        break;
    case PrecisionState::Cooldown:
        std::snprintf(line, sizeof line, "RECHARGE %.0f s", std::ceil(static_cast<double>(game.PrecisionCooldown())));
        Text(view, x, 262.0f, line, ORANGE, 2.0f);
        Bar(view, x, 292.0f, w, 6.0f, 1.0f - game.PrecisionCooldown() / PRECISION_COOLDOWN, ORANGE);
        break;
    }

    // Right column, above the pools: the keys, in brief (the rules card has the
    // rest). Same heading style and left edge as NEXT DROP / PRECISION; key
    // names in a lit column, their actions aligned in a second column.
    Text(view, x, 870.0f, "CONTROLS", DIM, 1.75f);
    const struct { const char *key, *action; } keys[] = {{"LEFT/RIGHT", "aim"}, {"SPACE", "fire"}, {"P", "rules"}};
    float ky = 898.0f;
    for (const auto &k : keys) {
        Text(view, x, ky, k.key, HEAD, 1.5f);
        Text(view, x + 140.0f, ky, k.action, INK, 1.5f);
        ky += 24.0f;
    }

    // Bottom right: the engine pools, compactly - only when TAB has turned them on.
    if (!game.ShowStats()) return;
    const engine::PoolStats b = game.BoardWorld().Objects().Stats();
    const engine::PoolStats f = game.FxWorld().Objects().Stats();
    size_t heap = game.BoardWorld().Objects().HeapLive() + game.FxWorld().Objects().HeapLive();
    for (const engine::PoolReport &r : engine::PoolReports()) heap += r.heapLive;
    std::snprintf(line, sizeof line, "pools  board %zu/%zu  fx %zu/%zu", b.inUse, b.capacity, f.inUse, f.capacity);
    Text(view, x, 1006.0f, line, FAINT, 1.5f);
    std::snprintf(line, sizeof line, "peak %zu / %zu   heap %zu", b.peak, f.peak, heap);
    Text(view, x, 1028.0f, line, heap ? RED : FAINT, 1.5f);
}

// --- the rules card ------------------------------------------------------------------------
// Shown before the first shot and whenever the game is paused, so the playing
// screen can stay minimal. Two columns: playing on the left (goal, controls,
// board rules), special mechanics on the right (precision, special bubbles,
// scoring). All in the engine's pixel font: headings, and smaller, more
// tightly spaced body text (CardText).

namespace {
const SDL_Color BODY{214, 220, 236, 255};
const SDL_Color SOFT{158, 166, 192, 255};
const SDL_Color DIVIDER{40, 48, 80, 255};
const SDL_Color CAP{34, 40, 66, 255};
const SDL_Color CAP_EDGE{78, 90, 130, 255};
constexpr float BODY_PX = 18.0f, LINE = 24.0f;
} // namespace

void BubbleRenderer::Heading(const View &view, float x, float y, const char *text, SDL_Color color, float zoom) {
    const engine::Vec2 p = view.ToScreen({x, y});
    PixelText(renderer, p.x, p.y, text, color, zoom * view.scale);
}

float BubbleRenderer::BodyWidth(const View &view, const std::string &text, float px) {
    return cardText.Width(text, px * view.scale) / view.scale;
}

void BubbleRenderer::Body(const View &view, float x, float y, const std::string &text, SDL_Color color, float px) {
    const engine::Vec2 p = view.ToScreen({x, y});
    cardText.Draw(p.x, p.y, text, color, px * view.scale);
}

float BubbleRenderer::Paragraph(const View &view, float x, float y, float width, const std::vector<Run> &runs, bool draw,
                                float px) {
    struct Word {
        std::string text;
        SDL_Color color;
        float w;
    };
    std::vector<Word> words;
    for (const Run &run : runs) {
        size_t at = 0;
        while (at < run.text.size()) {
            const size_t next = run.text.find(' ', at);
            const std::string word = run.text.substr(at, next == std::string::npos ? std::string::npos : next - at);
            if (!word.empty()) words.push_back(Word{word, run.color, BodyWidth(view, word, px)});
            if (next == std::string::npos) break;
            at = next + 1;
        }
    }
    const float space = BodyWidth(view, "a a", px) - BodyWidth(view, "aa", px);
    size_t i = 0;
    while (i < words.size()) {
        // Greedy: as many words as fit the width.
        float lineWidth = words[i].w;
        size_t j = i + 1;
        while (j < words.size() && lineWidth + space + words[j].w <= width) lineWidth += space + words[j++].w;
        if (draw) {
            // One draw per run of same-coloured words.
            float cx = x;
            for (size_t k = i; k < j;) {
                std::string run = words[k].text;
                size_t m = k + 1;
                const SDL_Color c = words[k].color;
                while (m < j && words[m].color.r == c.r && words[m].color.g == c.g && words[m].color.b == c.b) run += " " + words[m++].text;
                Body(view, cx, y, run, c, px);
                cx += BodyWidth(view, run, px) + space;
                k = m;
            }
        }
        y += LINE;
        i = j;
    }
    return y;
}

void BubbleRenderer::Bullet(const View &view, float x, float y) {
    Sprite(view, "fx_shard", {x + 4.0f, y + BODY_PX * 0.55f}, 6.0f, 200);
}

void BubbleRenderer::Keycap(const View &view, float x, float y, float w, const char *label, SDL_Color fill,
                            SDL_Color ink, float zoom) {
    const float h = 24.0f * zoom / 1.25f;
    Rect(view, x, y, w, h, fill);
    Rect(view, x, y, w, h, CAP_EDGE, false);
    const float lw = PixelTextWidth(label, zoom);
    Heading(view, x + (w - lw) * 0.5f, y + (h - 8.0f * zoom) * 0.5f, label, ink, zoom);
}

void BubbleRenderer::ArrowCap(const View &view, float x, float y, int direction) {
    Keycap(view, x, y, 28.0f, "", CAP, INK, 1.25f);
    // A triangle drawn, not a glyph: the pixel font has no arrows.
    const float cx = x + 14.0f, cy = y + 12.0f, s = 6.0f * static_cast<float>(direction);
    const engine::Vec2 a = view.ToScreen({cx + s, cy}), b = view.ToScreen({cx - s, cy - 6.0f}), c = view.ToScreen({cx - s, cy + 6.0f});
    const SDL_FColor ink = F(INK);
    const SDL_Vertex tri[3] = {{SDL_FPoint{a.x, a.y}, ink, SDL_FPoint{0, 0}},
                               {SDL_FPoint{b.x, b.y}, ink, SDL_FPoint{0, 0}},
                               {SDL_FPoint{c.x, c.y}, ink, SDL_FPoint{0, 0}}};
    SDL_RenderGeometry(renderer, nullptr, tri, 3, nullptr, 0);
}

float BubbleRenderer::Divider(const View &view, float x, float y, float width) {
    Rect(view, x, y + 14.0f, width, 2.0f, DIVIDER);   // 2 units: still a full pixel in a small window
    return y + 34.0f;
}

void BubbleRenderer::RulesCard(const View &view, bool paused, double realSeconds) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 4, 6, 14, 225);
    SDL_RenderFillRect(renderer, nullptr);   // dim the whole window, letterbox included
    Rect(view, 96.0f, 34.0f, 1728.0f, 1012.0f, SDL_Color{12, 16, 34, 252});
    Rect(view, 96.0f, 34.0f, 1728.0f, 3.0f, HEAD);

    const char *title = paused ? "PAUSED" : "BUBBLE SHOOTER";
    Heading(view, 960.0f - PixelTextWidth(title, 4.5f) * 0.5f, 60.0f, title, HEAD, 4.5f);
    const std::string subtitle = "How to play";
    Body(view, 960.0f - BodyWidth(view, subtitle) * 0.5f, 106.0f, subtitle, SOFT);
    Rect(view, 960.0f, 150.0f, 1.0f, 760.0f, DIVIDER);

    const float L = 160.0f, R = 1020.0f, W = 740.0f, top = 150.0f, gap = 30.0f;

    // ---- left column: playing ----
    float y = top;
    Heading(view, L, y, "GOAL");
    y = Paragraph(view, L, y + gap, W, {{"Clear every bubble. You lose when any attached bubble touches the red danger line.", BODY}});
    y = Divider(view, L, y, W);

    Heading(view, L, y, "CONTROLS");
    y += gap;
    const float action = L + 170.0f;
    Heading(view, L, y, "KEY", FAINT, 1.25f);
    Heading(view, action, y, "ACTION", FAINT, 1.25f);
    y += 18.0f;
    Rect(view, L, y, W, 1.0f, DIVIDER);
    y += 8.0f;
    struct Row {
        int keys;   // 0: a labelled key; 1: LEFT / RIGHT; 2: LEFT + RIGHT
        const char *label;
        float capWidth;
        const char *text;
    };
    const Row rows[] = {
        {1, "", 0.0f, "Aim \xC2\xB7 tap for precision, hold for speed"},
        {0, "SPACE", 72.0f, "Shoot"},
        {2, "", 0.0f, "Activate precision mode"},
        {0, "P", 28.0f, "Pause / resume and show this card"},
        {0, "R", 28.0f, "Restart"},
        {0, "ESC", 44.0f, "Quit"},
        {0, "TAB", 44.0f, "Show / hide the memory pool stats"},
    };
    for (size_t i = 0; i < std::size(rows); ++i) {
        const Row &row = rows[i];
        if (row.keys == 0) {
            Keycap(view, L, y + 2.0f, row.capWidth, row.label);
        } else {
            ArrowCap(view, L, y + 2.0f, -1);
            const char *join = row.keys == 1 ? "/" : "+";
            Heading(view, L + 43.0f - PixelTextWidth(join, 1.5f) * 0.5f, y + 2.0f + (24.0f - 12.0f) * 0.5f, join, SOFT, 1.5f);
            ArrowCap(view, L + 58.0f, y + 2.0f, 1);
        }
        Body(view, action, y + 2.0f, row.text, BODY);
        y += 34.0f;
        if (i + 1 < std::size(rows)) Rect(view, L, y - 5.0f, W, 1.0f, SDL_Color{28, 34, 58, 255});
    }
    y = Divider(view, L, y - 8.0f, W);

    Heading(view, L, y, "BOARD RULES");
    y += gap;
    for (const char *rule : {"Match 3+ of one color to pop them.", "Bubbles disconnected from the ceiling fall.",
                             "Shots bounce off side walls.",
                             "The board drops one row every 15 seconds initially, accelerating to 8 seconds."}) {
        Bullet(view, L, y);
        y = Paragraph(view, L + 20.0f, y, W - 20.0f, {{rule, BODY}});
    }
    Bullet(view, L, y);
    const std::string symbols = "Each color has a distinct symbol.";
    Body(view, L + 20.0f, y, symbols, BODY);
    const char *colors[] = {"bubble_red", "bubble_green", "bubble_blue", "bubble_yellow"};
    const float iconX = L + 20.0f + BodyWidth(view, symbols) + 22.0f;
    for (int i = 0; i < 4; ++i) Sprite(view, colors[i], {iconX + 32.0f * static_cast<float>(i), y + 10.0f}, 26.0f);

    // ---- right column: special mechanics ----
    // Precision, on a subtle panel. Its height is measured first so the
    // background goes down before the text.
    const std::string third = "1/3";
    const std::vector<Run> press{{"Press both arrows within 0.15 seconds of each other.", BODY}};
    const std::vector<Run> recharge{{"Recharge: 12 seconds.", BODY},
                                    {"Shot speed, aiming speed, and other gameplay stay unchanged. Holding one arrow and "
                                     "tapping the other does not activate it.",
                                     SOFT}};
    const char *during[] = {nullptr, "The aiming guide follows up to 3 wall bounces.",
                            "A ghost bubble marks the predicted landing cell."};
    const std::string descent = "The descent countdown runs at " + third + " speed.";
    float py = Paragraph(view, R, top + gap, W, press, false) + 6.0f + LINE;
    for (int i = 0; i < 3; ++i) py = Paragraph(view, R + 20.0f, py, W - 20.0f, {{i ? during[i] : descent, BODY}}, false);
    py = Paragraph(view, R, py + 6.0f, W, recharge, false) + 10.0f;
    const float diagramY = py, diagramH = 90.0f, panelBottom = diagramY + diagramH + 36.0f;
    Rect(view, R - 20.0f, top - 16.0f, W + 40.0f, panelBottom - (top - 16.0f), SDL_Color{18, 34, 54, 255});

    y = top;
    Heading(view, R, y, "PRECISION MODE", CYAN);
    y = Paragraph(view, R, y + gap, W, press) + 6.0f;
    Body(view, R, y, "For 6 seconds:", INK);
    y += LINE;
    for (int i = 0; i < 3; ++i) {
        Bullet(view, R, y);
        y = Paragraph(view, R + 20.0f, y, W - 20.0f, {{i ? during[i] : descent, BODY}});
    }
    Paragraph(view, R, y + 6.0f, W, recharge);

    // Directly beneath: the normal guide beside the precision guide.
    const float aX = R, bX = R + 390.0f, boxW = 350.0f;
    Rect(view, aX, diagramY, boxW, diagramH, SDL_Color{12, 22, 38, 255});
    Rect(view, bX, diagramY, boxW, diagramH, SDL_Color{12, 22, 38, 255});
    for (int i = 0; i < 9; ++i) {
        Sprite(view, colors[(i * 3) % 4], {aX + 80.0f + 22.0f * static_cast<float>(i), diagramY + 12.0f}, 20.0f);
        Sprite(view, colors[(i * 3) % 4], {bX + 30.0f + 22.0f * static_cast<float>(i), diagramY + 12.0f}, 20.0f);
    }
    const engine::Vec2 la{aX + 170.0f, diagramY + 78.0f}, lb{bX + 170.0f, diagramY + 78.0f};
    Sprite(view, "bubble_blue", la, 20.0f);
    Sprite(view, "bubble_blue", lb, 20.0f);
    Dots(view, {la.x - 16.0f, la.y - 4.0f}, {la.x - 76.0f, la.y - 18.0f}, SDL_Color{232, 236, 248, 200}, 12.0f, 6.0f);
    const engine::Vec2 wall{bX + 4.0f, lb.y - 37.0f}, ghost{bX + 44.0f, diagramY + 32.0f};   // an equal-angle bounce
    Dots(view, {lb.x - 16.0f, lb.y - 4.0f}, wall, CYAN, 12.0f, 6.0f);
    Dots(view, wall, {ghost.x - 10.0f, ghost.y + 2.0f}, CYAN, 12.0f, 6.0f);
    Sprite(view, "bubble_blue", ghost, 20.0f, 110);
    Body(view, aX + (boxW - BodyWidth(view, "Normal", 16.0f)) * 0.5f, diagramY + diagramH + 6.0f, "Normal", SOFT, 16.0f);
    Body(view, bX + (boxW - BodyWidth(view, "Precision", 16.0f)) * 0.5f, diagramY + diagramH + 6.0f, "Precision", CYAN, 16.0f);

    y = panelBottom + 22.0f;   // the panel is the precision section; the usual gap follows it
    Heading(view, R, y, "SPECIAL BUBBLES");
    y += gap;
    struct Special {
        const char *sprite, *name, *text;
    };
    const Special specials[] = {
        {"armor_full", "Armor:", "Colorless; cannot match. Breaks after two hits or adjacent matches."},
        {"bomb", "Bomb:", "A direct hit or adjacent match detonates it, clearing its six neighbors and triggering nearby bombs."},
        {"bomb_shot", "Bomb shot:", "Loads when only special bubbles remain, allowing you to clear the board."},
    };
    for (const Special &sp : specials) {
        Sprite(view, sp.sprite, {R + 16.0f, y + 16.0f}, 32.0f);
        const float end = Paragraph(view, R + 48.0f, y, W - 48.0f, {{sp.name, INK}, {sp.text, SOFT}});
        y = std::max(end, y + 34.0f) + 6.0f;
    }
    y = Divider(view, R, y - 14.0f, W);

    Heading(view, R, y, "SCORING");
    y += gap;
    Body(view, R, y, "Pop 10 \xC2\xB7 Bomb blast 15 \xC2\xB7 Drop 20 \xC2\xB7 Break armor 40", BODY);
    Body(view, R, y + LINE, "Clear the board +500", BODY);
    Paragraph(view, R, y + 2.0f * LINE + 6.0f, W,
              {{"Consecutive shots that remove bubbles increase the multiplier from \xC3\x97" "1 to \xC3\x97" "5. A shot that "
                "removes nothing resets it.",
                SOFT}});

    // ---- the action: the brightest thing on the card ----
    const char *verb = paused ? "RESUME" : "START GAME";
    const float capW = 116.0f, dashW = 26.0f, verbW = PixelTextWidth(verb, 3.0f);
    const float total = capW + 18.0f + dashW + 18.0f + verbW;
    float ax = 960.0f - total * 0.5f;
    const float ay = 950.0f;
    const float pulse = 0.82f + 0.18f * static_cast<float>(std::sin(realSeconds * 4.0));
    const SDL_Color bright{255, static_cast<Uint8>(200 + 30 * pulse), static_cast<Uint8>(70 + 40 * pulse), 255};
    Keycap(view, ax, ay, capW, "SPACE", bright, SDL_Color{24, 20, 10, 255}, 2.0f);
    ax += capW + 18.0f;
    Rect(view, ax, ay + 18.0f, dashW, 3.0f, bright);   // the dash, drawn: no font needed
    ax += dashW + 18.0f;
    Heading(view, ax, ay + 7.0f, verb, bright, 3.0f);
    // The other keys, quieter, as separate items so their spacing does not
    // depend on the width of a space in the font.
    const std::vector<std::string> others = paused ? std::vector<std::string>{"P resume", "R restart", "Esc quit"}
                                                   : std::vector<std::string>{"Esc quit"};
    const float itemGap = 40.0f;
    float othersWidth = itemGap * static_cast<float>(others.size() - 1);
    for (const std::string &o : others) othersWidth += BodyWidth(view, o, 16.0f);
    float ox = 960.0f - othersWidth * 0.5f;
    for (const std::string &o : others) {
        Body(view, ox, ay + 52.0f, o, SOFT, 16.0f);
        ox += BodyWidth(view, o, 16.0f) + itemGap;
    }
}

void BubbleRenderer::EndCard(const BubbleGame &game, const View &view, double realSeconds) {
    Rect(view, BOARD_LEFT, BOARD_TOP, BOARD_WIDTH, BOARD_BOTTOM - BOARD_TOP, SDL_Color{6, 8, 18, 185});
    // A solid card behind the text, so it reads over any board.
    Rect(view, BOARD_LEFT + 24.0f, 320.0f, BOARD_WIDTH - 48.0f, 310.0f, SDL_Color{10, 13, 28, 240});
    Rect(view, BOARD_LEFT + 24.0f, 320.0f, BOARD_WIDTH - 48.0f, 310.0f, EDGE, false);
    char line[96];
    const float cx = 960.0f;
    const bool won = game.GetPhase() == Phase::Won;
    const float pulse = 0.85f + 0.15f * static_cast<float>(std::sin(realSeconds * 4.0));
    const SDL_Color title = won ? GOLD : RED;
    TextCentered(view, cx, 360.0f, won ? "VICTORY" : "DEFEAT", SDL_Color{title.r, title.g, title.b, static_cast<Uint8>(255 * pulse)}, 9.0f);
    TextCentered(view, cx, 460.0f, won ? "the board is clear" : "the bubbles reached the danger line", INK, 2.25f);
    std::snprintf(line, sizeof line, "score %d     best combo %d     shots %d", game.Score(), game.BestCombo(), game.ShotsFired());
    TextCentered(view, cx, 510.0f, line, GOLD, 2.25f);
    TextCentered(view, cx, 570.0f, won ? "R  play again      ESC  quit" : "R  try again      ESC  quit", INK, 2.5f);
}

} // namespace bubble
