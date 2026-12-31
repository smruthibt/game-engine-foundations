// Browser stand-in for SDL3_image. The web games generate every texture in
// code, so image loading and PNG screenshots just report that they failed.
#pragma once
#include <SDL3/SDL.h>

inline SDL_Texture *IMG_LoadTexture(SDL_Renderer *, const char *) {
    SDL_SetError("Image files are not available in the web build");
    return nullptr;
}

inline bool IMG_SavePNG(SDL_Surface *, const char *) {
    return SDL_SetError("Screenshots are not available in the web build");
}
