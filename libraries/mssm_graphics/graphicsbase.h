#ifndef GROBS_H
#define GROBS_H

#include <deque>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include "paths.h"

#include "array.h"
#include "canvas2d.h"
#include "image.h"
#include "rand.h"
#include "soundengine.h"

#include "graphicsbackend.h"
#include "mutedevents.h"
#include "windowevents.h"

void splitRows(std::deque<std::string>& lines, const std::string& str, size_t keepLast);

namespace mssm {
//class GraphicsBase;
class SoundHost;

class Sound
{
private:
    SoundHandle snd;

public:
    Sound(SoundHost &g, const std::string &filename);
    friend class SoundHost;
};

using Key = mssm::Key;
using MouseButton = mssm::MouseButton;
using Event = mssm::Event;
using EvtType = mssm::EvtType;
using ModKey = mssm::ModKey;

class SoundHost {
protected:

    SoundEngine soundEngine;
    SoundHandle musicHandle{};
    double musicVolume{1};
public:
    explicit SoundHost(SoundEngine::Output output = SoundEngine::Output::speakers) : soundEngine{output} {}

    // Volumes go from 0 to 1
    void play(Sound sound, double volume = 1);
    void music(const std::string &filename); // repeats until stopped, at the volume used last
    void music(const std::string &filename, double volume, bool loop = true);
    void stopMusic();
    bool isMusicPlaying() const; // false after stopMusic, and at the end of music that doesn't repeat
    void setMusicVolume(double volume); // also used for the next music
protected:
    SoundEngine &getSoundPlayer() { return soundEngine; }
    friend class Sound;
};


template <typename WINDOW, typename CANVAS>
class GraphicsBase : public SoundHost, public mssm::EvtSourceWrapper
{
protected:
    std::unique_ptr<GraphicsBackendBase<WINDOW, CANVAS>> backend; // owns the window and the canvas
    WINDOW *window{};
    CANVAS *canvas{};
    std::unique_ptr<mssm::MutedEvents> mutedEvents; // used instead of the window's while its input is muted
public:
    GraphicsBase(std::string title, int width, int height, std::function<GraphicsBackendBase<WINDOW, CANVAS> *(std::string title, int width, int height)> loadGraphicsBackend);
    virtual ~GraphicsBase() {}

    mssm::EventSource &evtSource() { return *eventSource; }
    mssm::CoreWindow *getWindow() { return window; }

    std::stringstream cout;
    std::stringstream cerr;
    std::deque<std::string> cerrLines;

    // Helper function to format a string
    template<typename... Args>
    inline std::string format_helper(std::format_string<Args...> fmt_str, Args&&... args) {
        return std::vformat(fmt_str.get(), std::make_format_args(args...));
    }

    // Common print methods using the helper
    template<typename... Args>
    inline void print(
        std::format_string<Args...> fmt,
        Args&&... args)
    {
        this->cout << format_helper(fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void println(
        std::format_string<Args...> fmt,
        Args&&... args)
    {
        this->cout << format_helper(fmt, std::forward<Args>(args)...) << std::endl;
    }

    template<typename... Args>
    inline void printError(
        std::format_string<Args...> fmt,
        Args&&... args)
    {
        std::string formatted = format_helper(fmt, std::forward<Args>(args)...);
        //this->cerr << formatted << std::endl;
        cerrLines.push_back(formatted);
    }

    // Empty format string overload for println
    inline void println()
    {
        this->cout << std::endl;
    }

    Vec2d mousePos() const { return eventSource->mousePos<Vec2d>(); }

    // captureMouse(true) hides the pointer and keeps it in the window. Then mouseMovement tells
    // how the mouse moves, without stopping at an edge. Starts or ends at the next draw. Give
    // the player a key that ends it, such as Esc.
    void captureMouse(bool capture) { window->captureMouse(capture); }

    // Vsync, full screen, shadows and more. Changes take effect at the next draw. To let the player
    // change them, use SettingsPanel in settingspanel.h.
    GraphicsSettings& settings() { return window->settings(); }

    // The size that the player chose for everything on the monitor: 1.5 for 150% in Windows. Give
    // it to Widgets::setScale(), or multiply text sizes by it.
    double displayScale() const { return window->displayScale(); }

    bool draw();
    void drawFromStream(std::stringstream &ss, std::deque<std::string> &lines, Vec2d start, Color c);

    bool isClosed() const;

    Vec2d mouseDragStart(MouseButton button) const { return eventSource->mouseDragStart<Vec2d>(button); }

    const std::vector<Event>& events() { return eventSource->events(); }

    int randomInt(int minVal, int maxVal) { return ::randomInt(minVal, maxVal); }
    double randomDouble(double minVal, double maxVal) { return ::randomDouble(minVal, maxVal); }
    bool randomTrue(double pct) { return ::randomTrue(pct); }

};


template <typename WINDOW, typename CANVAS>
mssm::GraphicsBase<WINDOW, CANVAS>::GraphicsBase(std::string title,
                                                 int width, int height,
                                                 std::function<GraphicsBackendBase<WINDOW, CANVAS>*(std::string title, int width, int height)> loadGraphicsBackend)
    : mssm::EvtSourceWrapper{{}}
{
    backend.reset(loadGraphicsBackend(title, width, height));
    canvas = backend->getCanvas1();
    window = backend->getWindow1();
    eventSource = backend->eventSource();
    mutedEvents = std::make_unique<MutedEvents>(eventSource);
}

template <typename WINDOW, typename CANVAS>
void mssm::GraphicsBase<WINDOW, CANVAS>::drawFromStream(std::stringstream& ss, std::deque<std::string>& lines, Vec2d start, Color c)
{
    std::string tmp = ss.str();
    if (!tmp.empty()) {
        splitRows(lines, tmp, (canvas->height()-40)/25);
        ss.str("");
    }

    double y = start.y;
    for (const auto& row : lines) {
        canvas->text({start.x, y}, 20, row, c);
        y += 25;
    }
}

template <typename WINDOW, typename CANVAS>
bool mssm::GraphicsBase<WINDOW, CANVAS>::draw()
{
    std::deque<std::string> lines;
    drawFromStream(cout, lines, { 10, 20 }, PURPLE);
    drawFromStream(cerr, cerrLines, { canvas->width()/2, 20 }, RED);
    const bool isOpen = window->update(true);
    mutedEvents->update();
    eventSource = window->isInputMuted() ? mutedEvents.get() : backend->eventSource();
    return isOpen;
}



} // namespace mssm

#endif // GROBS_H
