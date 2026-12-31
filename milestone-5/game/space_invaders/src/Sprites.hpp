#pragma once

// Every sprite the game draws, generated in code at startup: pixel art from
// strings, and two soft ellipses (the shield ring and the boss's bubble). No
// file is loaded, so the game runs from any directory and cannot miss an
// asset. Sprites are white and grey so each object's Renderable::color tints
// them (the engine multiplies the sprite by the colour); sheets with two
// frames side by side are animated by systems::Render on the game clock.

#include "engine/Systems.hpp"   // engine::TextureCache

#include <SDL3/SDL.h>

#include <string>
#include <utility>
#include <vector>

namespace si {

class SpriteBank {
public:
    explicit SpriteBank(SDL_Renderer *renderer);
    // Destroys every texture it made. Call (or let it go out of scope) while
    // the renderer still exists - main.cpp does, before Engine::Shutdown().
    ~SpriteBank();
    SpriteBank(const SpriteBank &) = delete;
    SpriteBank &operator=(const SpriteBank &) = delete;

    // Hands every texture to the engine's cache under its name, so
    // Renderable::sprite finds it (TextureCache::Put).
    void Register(engine::TextureCache &cache) const;
    SDL_Texture *Get(const std::string &name) const;
    size_t Count() const { return textures.size(); }
    bool Complete() const;   // every texture was created

private:
    void Add(const std::string &name, SDL_Texture *texture);
    std::vector<std::pair<std::string, SDL_Texture *>> textures;
    bool failed = false;
};

} // namespace si
