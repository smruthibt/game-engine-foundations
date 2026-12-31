#pragma once

// Procedural sprites. Every Renderable::sprite name the game uses is drawn
// here into an SDL surface and handed to the engine's TextureCache with
// Put(), so engine::systems::Render draws bubbles as textured sprites and
// nothing is ever loaded from disk (no fonts, no image files).
//
// Each bubble type differs by colour AND by shape, for colour-blind players:
//   red triangle, green ring, blue square, yellow cross;
//   armored: steel with rivets (cracked when it has lost armor);
//   bomb: black with an orange warning rim and a burst; bomb shot: gold rim.

#include "engine/Systems.hpp"   // engine::TextureCache

#include <SDL3/SDL.h>

namespace bubble {

// Returns how many textures it made (all of them, unless SDL failed).
int MakeTextures(SDL_Renderer *renderer, engine::TextureCache &cache);

} // namespace bubble
