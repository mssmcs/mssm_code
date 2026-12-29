#ifndef GRAPHICSSETTINGS_H
#define GRAPHICSSETTINGS_H

#include <string>

namespace mssm {

// What the player can choose about the graphics. A program can change them at any time with
// g.settings(), and they take effect at the next draw. SettingsPanel lets the player change them.
struct GraphicsSettings
{
    // Whether each frame waits for the monitor. Without it, a program that moves things a fixed
    // distance in each frame runs much too fast. The environment variable MSSM_VSYNC can turn it
    // off (0) or on (1) for measuring, and then this does nothing.
    bool vsync{true};

    bool fullScreen{false}; // Alt+Enter changes it too

    bool operator==(const GraphicsSettings&) const = default;

    // A text file with a line like "vsync = on" for each setting. What the file doesn't have, or
    // what makes no sense, stays as it is.
    void load(const std::string& filename);
    bool save(const std::string& filename) const; // returns false if it couldn't be written
};

} // namespace mssm

#endif // GRAPHICSSETTINGS_H
