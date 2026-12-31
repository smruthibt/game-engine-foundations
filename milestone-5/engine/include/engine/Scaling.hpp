#pragma once

namespace engine {

enum class ScaleMode {
    // One world unit per screen pixel.
    Pixel,
    // Design resolution stretched to fit the window.
    Proportional
};

// Computes the uniform world-to-screen factor for the active mode.
class Scaling {
public:
    static void Toggle();
    static ScaleMode GetMode();
    static const char *GetModeName();

    static float GetFactor(int windowWidth, int windowHeight, int baseWidth, int baseHeight);

private:
    static ScaleMode mode;
};

} // namespace engine
