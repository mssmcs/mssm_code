#ifndef GRAPHICSSETTINGS_H
#define GRAPHICSSETTINGS_H

#include <string>

namespace mssm {

// The numbers are for CanvasRenderer::setShadowMapSize
enum class ShadowQuality {
    Off = 0,
    Low = 1024, // faster, but the edges of the shadows are rougher
    High = 2048
};

// How much detail things that are far away keep, compared to normal, in percent
enum class FarDetail {
    Low = 50, // faster, but some shapes visibly change when the camera comes closer
    Normal = 100,
    High = 200
};

// What the player can choose about the graphics. A program can change them at any time with
// g.settings(), and they take effect at the next draw. SettingsPanel lets the player change them.
struct GraphicsSettings
{
    // Whether each frame waits for the monitor. Without it, a program that moves things a fixed
    // distance in each frame runs much too fast. The environment variable MSSM_VSYNC can turn it
    // off (0) or on (1) for measuring, and then this does nothing.
    bool vsync{true};

    bool fullScreen{false}; // Alt+Enter changes it too

    // How large all Widgets are, on top of their own setScale. 1.5 is one and a half times as large.
    // Files only have 0.5 to 3.
    double uiSize{1};

    // These only do something with Vulkan and WebGPU. Turning them down makes a slow graphics card
    // faster.
    ShadowQuality shadows{ShadowQuality::High}; // if the program has any. See setShadowDistance.
    bool smoothEdges{true};                     // text and ellipses always have them
    bool glow{true};                            // the halos around what glows in 3D
    bool ambientOcclusion{true};                // if the program has any. See setAmbientOcclusion.
    FarDetail farDetail{FarDetail::Normal};     // of models with many triangles

    bool showFrameTimes{false}; // a bar that shows what takes how long. See drawTimeStats.
    bool showDetail{false};     // a marker above each 3D model that says how much detail it has now. See FarDetail.

    bool operator==(const GraphicsSettings&) const = default;

    // A text file with a line like "vsync = on" or "shadows = low" for each
    // setting. What the file doesn't have, or what makes no sense, stays as it is.
    void load(const std::string& filename);
    bool save(const std::string& filename) const; // returns false if it couldn't be written
};

} // namespace mssm

#endif // GRAPHICSSETTINGS_H
