// The engine's main loop never returns, which would freeze a browser tab.
// The linker sends each SDL_RenderPresent call here (-Wl,--wrap), and we wait
// for the browser's next frame before letting the loop carry on.
#include <SDL3/SDL.h>
#include <emscripten.h>

EM_ASYNC_JS(void, WaitForNextFrame, (), {
    await new Promise((resolve) => requestAnimationFrame(resolve));
});

extern "C" bool __real_SDL_RenderPresent(SDL_Renderer *renderer);

extern "C" bool __wrap_SDL_RenderPresent(SDL_Renderer *renderer) {
    static const bool configured = SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
    (void)configured;
    const bool ok = __real_SDL_RenderPresent(renderer);
    WaitForNextFrame();
    return ok;
}
