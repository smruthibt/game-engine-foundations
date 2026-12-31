#pragma once

#include "engine/Memory.hpp"

#include <SDL3/SDL.h>

#include <string>

namespace engine {

// Shared helpers for game executables.
namespace kit {

// Command-line flag lookup with fallbacks.
int ArgInt(int argc, char **argv, const char *flag, int fallback);
double ArgDouble(int argc, char **argv, const char *flag, double fallback);
std::string ArgText(int argc, char **argv, const char *flag, const char *fallback);
bool ArgFlag(int argc, char **argv, const char *flag);

// Saves the current frame to screenshots/NAME.png.
bool SaveShot(SDL_Renderer *renderer, const std::string &name);

// Draws text with SDL's debug font.
void Text(SDL_Renderer *renderer, float x, float y, const std::string &text, SDL_Color color = {235, 235, 245, 255},
          float zoom = 2.0f);

// Draws a pool usage bar colored by fill level.
void PoolBar(SDL_Renderer *renderer, float x, float y, float width, const std::string &label, const PoolStats &stats);

} // namespace kit
} // namespace engine
