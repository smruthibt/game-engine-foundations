#include "engine/GameKit.hpp"

#include <SDL3_image/SDL_image.h>

#include <cstdlib>
#include <cstring>

namespace engine {
namespace kit {

int ArgInt(int argc, char **argv, const char *flag, int fallback) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], flag) == 0) return std::atoi(argv[i + 1]);
    return fallback;
}

double ArgDouble(int argc, char **argv, const char *flag, double fallback) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], flag) == 0) return std::atof(argv[i + 1]);
    return fallback;
}

std::string ArgText(int argc, char **argv, const char *flag, const char *fallback) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], flag) == 0) return argv[i + 1];
    return fallback;
}

bool ArgFlag(int argc, char **argv, const char *flag) {
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], flag) == 0) return true;
    return false;
}

bool SaveShot(SDL_Renderer *renderer, const std::string &name) {
    SDL_SetRenderViewport(renderer, nullptr);
    SDL_Surface *shot = SDL_RenderReadPixels(renderer, nullptr);
    if (!shot) return false;
    const char *base = SDL_GetBasePath();
    const std::string dir = std::string(base ? base : "") + "../screenshots";
    SDL_CreateDirectory(dir.c_str());
    const std::string path = dir + "/" + name + ".png";
    const bool ok = IMG_SavePNG(shot, path.c_str());
    if (ok) SDL_Log("wrote %s", path.c_str());
    SDL_DestroySurface(shot);
    return ok;
}

void Text(SDL_Renderer *r, float x, float y, const std::string &text, SDL_Color c, float zoom) {
    SDL_SetRenderScale(r, zoom, zoom);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderDebugText(r, x / zoom, y / zoom, text.c_str());
    SDL_SetRenderScale(r, 1.0f, 1.0f);
}

void PoolBar(SDL_Renderer *r, float x, float y, float width, const std::string &label, const PoolStats &s) {
    const float used = static_cast<float>(s.Usage());
    SDL_FRect back = {x, y, width, 10.0f};
    SDL_SetRenderDrawColor(r, 50, 52, 66, 255);
    SDL_RenderFillRect(r, &back);
    SDL_FRect bar = {x, y, width * used, 10.0f};
    if (used < 0.5f) SDL_SetRenderDrawColor(r, 90, 210, 110, 255);
    else if (used < 0.8f) SDL_SetRenderDrawColor(r, 235, 205, 70, 255);
    else SDL_SetRenderDrawColor(r, 235, 80, 70, 255);
    SDL_RenderFillRect(r, &bar);
    char line[96];
    SDL_snprintf(line, sizeof line, "%s %zu/%zu", label.c_str(), s.inUse, s.capacity);
    Text(r, x + width + 8.0f, y + 1.0f, line, {200, 200, 215, 255}, 1.0f);
}

} // namespace kit
} // namespace engine
