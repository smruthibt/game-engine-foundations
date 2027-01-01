#include "BubbleTextures.hpp"

#include "BubbleGame.hpp"   // each colour and its sprite name

#include <algorithm>
#include <cmath>
#include <functional>

namespace bubble {

namespace {

constexpr int SIZE = 128;     // drawn at 128 px, shown at 64 world units: smooth when scaled
constexpr int SAMPLES = 3;    // 3x3 supersampling for anti-aliased edges

struct RGBA {
    float r = 0, g = 0, b = 0, a = 0;
};

RGBA Mix(RGBA under, RGBA over) {   // `over` composited onto `under` (straight alpha)
    const float a = over.a + under.a * (1.0f - over.a);
    if (a <= 0.0f) return RGBA{};
    auto ch = [&](float o, float u) { return (o * over.a + u * under.a * (1.0f - over.a)) / a; };
    return RGBA{ch(over.r, under.r), ch(over.g, under.g), ch(over.b, under.b), a};
}

RGBA Scaled(RGBA c, float k) { return RGBA{std::min(1.0f, c.r * k), std::min(1.0f, c.g * k), std::min(1.0f, c.b * k), c.a}; }
RGBA From(int r, int g, int b, float a = 1.0f) { return RGBA{r / 255.0f, g / 255.0f, b / 255.0f, a}; }

// `paint(u, v)` is evaluated in a unit disc: u, v in [-1, 1], the bubble's
// edge at radius 1 (the texture keeps a 2 px margin for the anti-aliasing).
SDL_Texture *Paint(SDL_Renderer *renderer, const std::function<RGBA(float, float)> &paint) {
    SDL_Surface *surface = SDL_CreateSurface(SIZE, SIZE, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    const float half = SIZE * 0.5f, radius = half - 2.0f;
    for (int y = 0; y < SIZE; ++y) {
        Uint8 *row = static_cast<Uint8 *>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < SIZE; ++x) {
            // Average premultiplied samples, then un-premultiply.
            float r = 0, g = 0, b = 0, a = 0;
            for (int sy = 0; sy < SAMPLES; ++sy) {
                for (int sx = 0; sx < SAMPLES; ++sx) {
                    const float px = static_cast<float>(x) + (static_cast<float>(sx) + 0.5f) / SAMPLES;
                    const float py = static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / SAMPLES;
                    const RGBA c = paint((px - half) / radius, (py - half) / radius);
                    r += c.r * c.a;
                    g += c.g * c.a;
                    b += c.b * c.a;
                    a += c.a;
                }
            }
            const float n = SAMPLES * SAMPLES;
            Uint8 *p = row + x * 4;
            const float alpha = a / n;
            p[0] = static_cast<Uint8>(std::clamp(alpha > 0 ? r / a : 0.0f, 0.0f, 1.0f) * 255.0f);
            p[1] = static_cast<Uint8>(std::clamp(alpha > 0 ? g / a : 0.0f, 0.0f, 1.0f) * 255.0f);
            p[2] = static_cast<Uint8>(std::clamp(alpha > 0 ? b / a : 0.0f, 0.0f, 1.0f) * 255.0f);
            p[3] = static_cast<Uint8>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
        }
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    return texture;
}

// A lit sphere of colour `base` with a dark outline and a highlight.
RGBA Sphere(float u, float v, RGBA base, RGBA outline, float outlineFrom = 0.88f) {
    const float r2 = u * u + v * v;
    if (r2 > 1.0f) return RGBA{};
    const float r = std::sqrt(r2);
    if (r > outlineFrom) return outline;
    const float nz = std::sqrt(std::max(0.0f, 1.0f - r2));
    const float light = std::max(0.0f, -0.45f * u - 0.55f * v + 0.70f * nz);
    RGBA c = Scaled(base, 0.50f + 0.62f * light);
    // Specular highlight, top left.
    const float hx = u + 0.36f, hy = v + 0.42f;
    const float h = std::max(0.0f, 1.0f - std::sqrt(hx * hx + hy * hy * 1.6f) / 0.26f);
    c = Mix(c, RGBA{1, 1, 1, h * 0.85f});
    return c;
}

bool InTriangle(float u, float v) {
    // Up-pointing, centred a little low so it looks centred.
    const float ax = 0.0f, ay = -0.42f, bx = -0.40f, by = 0.30f, cx = 0.40f, cy = 0.30f;
    auto edge = [](float x0, float y0, float x1, float y1, float x, float y) { return (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0); };
    const float e0 = edge(ax, ay, bx, by, u, v), e1 = edge(bx, by, cx, cy, u, v), e2 = edge(cx, cy, ax, ay, u, v);
    return (e0 <= 0 && e1 <= 0 && e2 <= 0) || (e0 >= 0 && e1 >= 0 && e2 >= 0);
}

bool InSymbol(int color, float u, float v) {
    const float r = std::sqrt(u * u + v * v);
    switch (color) {
    case 0: return InTriangle(u, v);                                   // red: triangle
    case 1: return r > 0.17f && r < 0.36f;                             // green: ring
    case 2: return std::fabs(u) < 0.29f && std::fabs(v) < 0.29f;       // blue: square
    default: return (std::fabs(u) < 0.11f && std::fabs(v) < 0.38f) ||  // yellow: cross
                    (std::fabs(v) < 0.11f && std::fabs(u) < 0.38f);
    }
}

// Distance from (u, v) to the segment a-b.
float SegmentDistance(float u, float v, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    const float t = std::clamp(((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    const float x = ax + dx * t - u, y = ay + dy * t - v;
    return std::sqrt(x * x + y * y);
}

RGBA Armored(float u, float v, bool cracked) {
    const RGBA steel = From(150, 160, 178), dark = From(46, 52, 66);
    RGBA c = Sphere(u, v, steel, dark, 0.84f);
    if (c.a == 0.0f) return c;
    const float r = std::sqrt(u * u + v * v);
    if (r <= 0.84f) {
        // A recessed central plate with a bevel, and six rivets around it.
        if (r < 0.44f) c = Scaled(c, 0.78f);
        else if (r < 0.50f) c = Mix(c, RGBA{1, 1, 1, 0.35f});
        for (int i = 0; i < 6; ++i) {
            if (cracked && i == 1) continue;   // a rivet popped out
            const float a = static_cast<float>(i) * 1.0471976f + 0.5235988f;
            const float rx = u - 0.66f * std::cos(a), ry = v - 0.66f * std::sin(a);
            const float d = std::sqrt(rx * rx + ry * ry);
            if (d < 0.085f) c = Mix(From(70, 76, 92), RGBA{1, 1, 1, std::max(0.0f, 0.6f - d * 6.0f)});
        }
        // A horizontal slot across the plate: "armor", not a colour.
        if (std::fabs(v) < 0.06f && std::fabs(u) < 0.30f) c = dark;
        if (cracked) {
            const float pts[][2] = {{-0.70f, -0.42f}, {-0.28f, -0.12f}, {-0.40f, 0.12f}, {0.06f, 0.30f}, {0.00f, 0.62f}};
            for (int i = 0; i + 1 < 5; ++i) {
                if (SegmentDistance(u, v, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1]) < 0.045f) c = From(20, 22, 30);
            }
        }
    }
    return c;
}

RGBA Bomb(float u, float v, RGBA rim) {
    RGBA c = Sphere(u, v, From(60, 60, 74), rim, 0.86f);
    if (c.a == 0.0f) return c;
    const float r = std::sqrt(u * u + v * v);
    if (r <= 0.86f) {
        const float theta = std::atan2(v, u);
        const float burst = 0.20f + 0.20f * std::pow(std::fabs(std::cos(4.0f * theta)), 3.0f);
        if (r < burst) c = r < 0.12f ? From(255, 240, 160) : From(255, 160, 40);
    }
    return c;
}

} // namespace

int MakeTextures(SDL_Renderer *renderer, engine::TextureCache &cache) {
    int made = 0;
    auto put = [&](const char *name, SDL_Texture *texture) {
        if (!texture) {
            SDL_Log("[bubble] could not make texture %s: %s", name, SDL_GetError());
            return;
        }
        cache.Put(name, texture);
        ++made;
    };

    // The four colours, each with the tint of its symbol.
    const RGBA symbols[COLOR_COUNT] = {From(255, 245, 245, 0.92f), From(245, 255, 245, 0.92f), From(245, 248, 255, 0.92f),
                                       From(70, 50, 10, 0.88f)};
    for (int i = 0; i < COLOR_COUNT; ++i) {
        const SDL_Color color = BubbleGame::ColorOf(i);
        const RGBA base = From(color.r, color.g, color.b), symbol = symbols[i];
        put(BubbleGame::SpriteFor(ShotType::Color(i)), Paint(renderer, [base, symbol, i](float u, float v) {
            RGBA c = Sphere(u, v, base, Scaled(base, 0.42f));
            if (c.a > 0.0f && u * u + v * v < 0.8f && InSymbol(i, u, v)) c = Mix(c, symbol);
            return c;
        }));
    }
    put("armor_full", Paint(renderer, [](float u, float v) { return Armored(u, v, false); }));
    put("armor_cracked", Paint(renderer, [](float u, float v) { return Armored(u, v, true); }));
    put("bomb", Paint(renderer, [](float u, float v) { return Bomb(u, v, From(235, 90, 40)); }));
    put("bomb_shot", Paint(renderer, [](float u, float v) { return Bomb(u, v, From(255, 214, 80)); }));

    // Effects: white, so the Renderable colour tints them.
    put("fx_ring", Paint(renderer, [](float u, float v) {
        const float r = std::sqrt(u * u + v * v);
        const float a = std::max(0.0f, 1.0f - std::fabs(r - 0.86f) / 0.12f);
        return RGBA{1, 1, 1, a};
    }));
    put("fx_shard", Paint(renderer, [](float u, float v) {
        const float r = std::sqrt(u * u + v * v);
        return RGBA{1, 1, 1, std::clamp((1.0f - r) / 0.25f, 0.0f, 1.0f)};
    }));
    put("fx_flash", Paint(renderer, [](float u, float v) {
        const float r = std::sqrt(u * u + v * v);
        return RGBA{1, 1, 1, r >= 1.0f ? 0.0f : std::pow(1.0f - r, 1.6f)};
    }));
    return made;
}

} // namespace bubble
