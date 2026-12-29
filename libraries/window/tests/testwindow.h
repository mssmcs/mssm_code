#ifndef TESTWINDOW_H
#define TESTWINDOW_H

#include "windowbase.h"

#include <vector>

// A window that isn't on the screen. It gets its keys, mouse and controllers from the test.
class TestWindow : public mssm::CoreWindow
{
public:
    std::vector<mssm::GamepadState> devices = std::vector<mssm::GamepadState>(16);

    TestWindow() : CoreWindow{"Test", 100, 100} {}
    using CoreWindow::postEvent;
    std::vector<bool> vsyncChanges;
    int fullScreenChanges{0};

    void nextFrame() { update(true); }
    void press(mssm::Key key) { postEvent(0, 0, mssm::EvtType::KeyPress, mssm::ModKey::None, key); }
    void moveMouse(double x, double y) { setMousePos(x, y); }

    void nextFrameWith(mssm::EvtType type, int x, int y, int arg = 0)
    {
        nextFrame();
        moveMouse(x, y);
        postEvent(x, y, type, mssm::ModKey::None, arg);
    }

    void setCursor(mssm::CoreWindowCursor) override {}
protected:
    bool shouldClose() const override { return false; }
    void handleToggleFullScreen() override { fullScreenChanges++; }
    void handleVsync(bool vsync) override { vsyncChanges.push_back(vsync); }
    void handleCaptureMouse(bool) override {}
    void pollEvents() override { updateGamepads(devices); }
    bool beginDrawing(bool) override { return true; }
    void endDrawing(bool) override {}
};

#endif // TESTWINDOW_H
