#ifndef WINDOWBASE_H
#define WINDOWBASE_H

#include <vector>
#include <iostream>
#include <chrono>
#include <optional>

#include "eventmanager.h"
#include "graphicssettings.h"

namespace mssm {

class CoreWindow : public EventManager
{

    std::string title;

    bool        configured{false};  // configures on first call to update
    bool        closed{false};
    bool        isDrawing{false};

    int         closeAfterFrames{0}; // 0 means never
    int         framesDrawn{0};

    GraphicsSettings    graphicsSettings;
    std::optional<bool> forcedVsync;    // from MSSM_VSYNC
    bool        hasVsync{true};         // what the window has now. The settings say what it should have.
    bool        isFullScreen{false};

    bool        inputIsMuted{false};
    bool        requestCapturedMouse{false};
    int         currentWidth{100};
    int         currentHeight{100};

    bool        gotResizeEvent{false};

    std::chrono::microseconds::rep start_time;
    std::chrono::steady_clock::time_point lastDrawTime;
    std::chrono::microseconds::rep elapsed{0};

public:
    CoreWindow(std::string title, int width, int height);
    virtual ~CoreWindow();
protected:
    virtual void detachRenderer(bool releaseSurface) { }
private:

public:
    int    width()   { return currentWidth; }
    int    height()  { return currentHeight; }

    std::string getTitle() { return title; }

    // How much larger things should be than on an ordinary monitor, such as 1.5 for 150% in
    // Windows' display settings. It is 1 where the system makes the window larger by itself, as
    // on a Mac. It changes when the window goes to another monitor.
    virtual double displayScale() const { return 1; }

    bool update(bool autoEndDrawing);
    void close() { closed = true; }

    // Closes the window by itself after this many frames, for automatic checks. The environment
    // variable MSSM_CLOSE_AFTER_FRAMES does the same without changing the program.
    void setCloseAfterFrames(int frames) { closeAfterFrames = frames; }

    double mousePosNormalizedX() const { return 2.0 * mousePosX() / currentWidth - 1.0; }
    double mousePosNormalizedY() const { return 1.0 - 2.0 * mousePosY() / currentHeight; }

    virtual void setCursor(CoreWindowCursor cursor) = 0;

    // Hides the pointer and keeps it in the window, so that the mouse can turn a camera without
    // stopping at an edge. Starts or ends at the next update.
    void captureMouse(bool capture) { requestCapturedMouse = capture; }

    // Changes take effect at the next update
    GraphicsSettings& settings() { return graphicsSettings; }
    // Whether the settings besides vsync and full screen do something
    virtual bool hasQualitySettings() const { return false; }

    // How long the graphics card drew an earlier frame. It's 0 until measureDrawing is called, and it
    // stays 0 if that can't be measured.
    virtual void measureDrawing() {}
    virtual double getDrawingMs() const { return 0; }

    bool isVsyncForced() const { return forcedVsync.has_value(); } // so the setting does nothing

    // For something on top of the game that needs the keyboard and mouse. The program's Graphics
    // doesn't pass them on to the game, and the mouse isn't captured. This window still has all of
    // them. Starts or ends at the next update.
    void muteInput(bool mute) { inputIsMuted = mute; }
    bool isInputMuted() const { return inputIsMuted; }

protected:
    virtual void configure();
    virtual void lateConfigure();
    virtual bool shouldClose() const = 0;
    virtual void handleToggleFullScreen() = 0;
    virtual void handleCaptureMouse(bool capture) = 0;
    virtual void handleVsync(bool /*vsync*/) {} // it's on at first
    virtual void pollEvents() = 0;
    // For windows where beginDrawing waits for the monitor. Reads the input that came during the
    // wait, so that the program doesn't have to react to it one frame later.
    virtual void pollEventsAfterWait() {}
    virtual bool beginDrawing(bool wasResized) = 0;
    virtual void endDrawing(bool closing) = 0;
protected:
    bool isClosed() const { return closed; }
    void toggleFullScreen() override;
    void setGotResize(int width, int height) override;
public:
    double timeMicros() const override
    {
        auto microseconds_since_epoch =
            std::chrono::duration_cast<std::chrono::microseconds>
            (std::chrono::steady_clock::now().time_since_epoch()).count();

        return microseconds_since_epoch - start_time;
    }

    double timeSeconds() const override{ return timeMicros() / 1000000.0; }
    double timeMs() const override { return timeMicros() / 1000.0; }
    double elapsedMs() const override{ return elapsed/1000.0; }
    double elapsedMicros() const override { return elapsed; }
    double elapsedSeconds() const override { return elapsed/1000000.0; }
};
}

#endif // WINDOWBASE_H
