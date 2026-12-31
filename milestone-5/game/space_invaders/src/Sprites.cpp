#include "Sprites.hpp"

#include "Palette.hpp"

#include <algorithm>
#include <cmath>

namespace si {

namespace {

// Pixel art. '#' full white, '+' grey (shading that survives the tint), '*'
// a light that is white in frame 0 and dim in frame 1, '.' transparent.
// All original designs.

const char *const DRONE_ART[] = {
    // frame 0
    "...######...", ".##########.", "##++####++##", "##+#....#+##",
    "##++####++##", ".##########.", "..#.#..#.#..", ".#..#..#..#.",
    // frame 1
    "...######...", ".##########.", "##++####++##", "##+#....#+##",
    "##++####++##", ".##########.", "..#.#..#.#..", "..#..##..#..",
};

const char *const LANCER_ART[] = {
    "#..........#", "##........##", "###.####.###", ".##########.",
    "..##++++##..", "...######...", "....#++#....", ".....##.....",
    ".#........#.", "##........##", ".##.####.##.", ".##########.",
    "..##++++##..", "...######...", "....####....", ".....##.....",
};

const char *const BULWARK_ART[] = {
    "..########..", ".##++++++##.", "##+######+##", "##+#.##.#+##",
    "##+######+##", "##++++++++##", ".###.##.###.", "##........##",
    "..########..", ".##++++++##.", "##+######+##", "##+#.##.#+##",
    "##+######+##", "##++++++++##", ".###.##.###.", ".##......##.",
};

const char *const PLAYER_ART[] = {
    ".......#.......", "......###......", "......#+#......", "..###########..",
    ".##+++++++++##.", "###############", "##+##+###+##+##", "###############",
};

// The boss's left half; the right half is its mirror image.
const char *const BOSS_HALF[] = {
    "...........#######", "........##########", "......####+++++++#", "....#####+########",
    "..######+##*######", ".#######+#########", "#########++++++###", "###++++####+**+***",
    "##+####+###+**+***", "##+####+####++++++", ".#+####+##########", "..#++++###*####+##",
    "...####....#######", "...###......######", "...##........##.##", "...#..........#..#",
};

const char *const SHOT_ART[] = {
    "#..", ".#.", "..#", ".#.", "#..", ".#.", "..#", ".#.",
    "..#", ".#.", "#..", ".#.", "..#", ".#.", "#..", ".#.",
};

const char *const ORB_ART[] = {".####.", "##++##", "#++++#", "#++++#", "##++##", ".####."};

const char *const GLYPH_S[] = {".####", "#....", "#....", ".###.", "....#", "....#", "####."};
const char *const GLYPH_R[] = {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"};
const char *const GLYPH_W[] = {"#.#.#", "#.#.#", "#.#.#", ".###.", "..#..", "..#..", "..#.."};

void Put(SDL_Surface *s, int x, int y, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    Uint32 *row = reinterpret_cast<Uint32 *>(static_cast<Uint8 *>(s->pixels) + y * s->pitch);
    row[x] = SDL_MapSurfaceRGBA(s, r, g, b, a);
}

void PutArt(SDL_Surface *s, int x, int y, char c, int frame) {
    switch (c) {
    case '#': Put(s, x, y, 255, 255, 255, 255); break;
    case '+': Put(s, x, y, 150, 150, 160, 255); break;
    case '*': frame == 0 ? Put(s, x, y, 255, 255, 255, 255) : Put(s, x, y, 80, 80, 90, 255); break;
    default: Put(s, x, y, 0, 0, 0, 0); break;
    }
}

SDL_Texture *ToTexture(SDL_Renderer *renderer, SDL_Surface *surface, SDL_ScaleMode mode) {
    if (!surface) return nullptr;
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (!texture) return nullptr;
    SDL_SetTextureScaleMode(texture, mode);   // nearest keeps pixel art crisp at any scale
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return texture;
}

// `frames` frames of w x h, each `h` consecutive rows of `art`, side by side.
SDL_Texture *Sheet(SDL_Renderer *renderer, const char *const *art, int frames, int w, int h) {
    SDL_Surface *s = SDL_CreateSurface(w * frames, h, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int f = 0; f < frames; ++f) {
        for (int y = 0; y < h; ++y) {
            const char *row = art[f * h + y];
            for (int x = 0; x < w; ++x) PutArt(s, f * w + x, y, row[x], f);
        }
    }
    return ToTexture(renderer, s, SDL_SCALEMODE_NEAREST);
}

// Two frames of a mirrored sprite from its left half.
SDL_Texture *MirroredSheet(SDL_Renderer *renderer, const char *const *half, int halfW, int h) {
    const int w = halfW * 2;
    SDL_Surface *s = SDL_CreateSurface(w * 2, h, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int f = 0; f < 2; ++f) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const char c = x < halfW ? half[y][x] : half[y][w - 1 - x];
                PutArt(s, f * w + x, y, c, f);
            }
        }
    }
    return ToTexture(renderer, s, SDL_SCALEMODE_NEAREST);
}

// A pickup capsule: a grey frame around a white 5x7 glyph.
SDL_Texture *PickupIcon(SDL_Renderer *renderer, const char *const *glyph) {
    const int n = 11;
    SDL_Surface *s = SDL_CreateSurface(n, n, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const bool corner = (x == 0 || x == n - 1) && (y == 0 || y == n - 1);
            const bool edge = x == 0 || y == 0 || x == n - 1 || y == n - 1;
            char c = '.';
            if (edge && !corner) c = '+';
            if (x >= 3 && x < 8 && y >= 2 && y < 9 && glyph[y - 2][x - 3] == '#') c = '#';
            if (c == '.' && !edge) Put(s, x, y, 255, 255, 255, 55);   // a faint fill reads as a capsule
            else PutArt(s, x, y, c, 0);
        }
    }
    return ToTexture(renderer, s, SDL_SCALEMODE_NEAREST);
}

// A soft ellipse outline, optionally with a faint fill and scan lines.
SDL_Texture *Ellipse(SDL_Renderer *renderer, int w, int h, float edge, Uint8 fill, bool scan) {
    SDL_Surface *s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    const float cx = (static_cast<float>(w) - 1.0f) * 0.5f, cy = (static_cast<float>(h) - 1.0f) * 0.5f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float dx = (static_cast<float>(x) - cx) / (cx + 0.5f);
            const float dy = (static_cast<float>(y) - cy) / (cy + 0.5f);
            const float d = std::sqrt(dx * dx + dy * dy);
            float a = std::max(0.0f, 1.0f - std::fabs(d - (1.0f - edge)) / edge) * 255.0f;
            if (d < 1.0f - edge) {
                float inner = static_cast<float>(fill);
                if (scan && (y % 4) == 0) inner *= 1.8f;
                a = std::max(a, inner);
            }
            Put(s, x, y, 255, 255, 255, static_cast<Uint8>(std::clamp(a, 0.0f, 255.0f)));
        }
    }
    return ToTexture(renderer, s, SDL_SCALEMODE_LINEAR);
}

} // namespace

SpriteBank::SpriteBank(SDL_Renderer *renderer) {
    Add(sprite::DRONE, Sheet(renderer, DRONE_ART, 2, 12, 8));
    Add(sprite::LANCER, Sheet(renderer, LANCER_ART, 2, 12, 8));
    Add(sprite::BULWARK, Sheet(renderer, BULWARK_ART, 2, 12, 8));
    Add(sprite::PLAYER, Sheet(renderer, PLAYER_ART, 1, 15, 8));
    Add(sprite::BOSS, MirroredSheet(renderer, BOSS_HALF, 18, 16));
    Add(sprite::ENEMY_SHOT, Sheet(renderer, SHOT_ART, 2, 3, 8));
    Add(sprite::ORB, Sheet(renderer, ORB_ART, 1, 6, 6));
    Add(sprite::PICKUP_SHIELD, PickupIcon(renderer, GLYPH_S));
    Add(sprite::PICKUP_RAPID, PickupIcon(renderer, GLYPH_R));
    Add(sprite::PICKUP_SPREAD, PickupIcon(renderer, GLYPH_W));
    Add(sprite::RING, Ellipse(renderer, 116, 72, 0.12f, 18, false));
    Add(sprite::BOSS_SHIELD, Ellipse(renderer, 170, 88, 0.08f, 34, true));
}

SpriteBank::~SpriteBank() {
    for (auto &entry : textures) {
        if (entry.second) SDL_DestroyTexture(entry.second);
    }
    textures.clear();
}

void SpriteBank::Add(const std::string &name, SDL_Texture *texture) {
    if (!texture) {
        failed = true;
        SDL_Log("[sprites] could not create %s: %s", name.c_str(), SDL_GetError());
    }
    textures.emplace_back(name, texture);
}

void SpriteBank::Register(engine::TextureCache &cache) const {
    for (const auto &entry : textures) cache.Put(entry.first, entry.second);
}

SDL_Texture *SpriteBank::Get(const std::string &name) const {
    for (const auto &entry : textures) {
        if (entry.first == name) return entry.second;
    }
    return nullptr;
}

bool SpriteBank::Complete() const { return !failed; }

} // namespace si
