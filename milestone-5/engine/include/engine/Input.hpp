#pragma once

#include <SDL3/SDL.h>

#include <vector>

namespace engine {

// Keyboard state polled once per frame.
class Input {
public:
    // Called by Engine::Run before the update callback.
    static void Update();

    // True while the key is held.
    static bool IsKeyPressed(SDL_Scancode scancode);

    // True only on the frame the key goes down.
    static bool IsKeyJustPressed(SDL_Scancode scancode);

private:
    static std::vector<bool> current;
    static std::vector<bool> previous;
    static int numKeys;
};

} // namespace engine
