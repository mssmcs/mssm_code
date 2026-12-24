#ifndef EVENTMANAGER_H
#define EVENTMANAGER_H

#include <vector>
#include <cstdint>
#include <cmath>

#include "windowevents.h"

namespace mssm {

class EventManager : public WindowEventSink, public EventSource {
private:
    struct FocusContext {
        uint32_t context;
        FocusContext() : context{0} {}
        FocusContext(uint32_t context) : context{context} {}
    };

    enum class KeyState {
        up,            // still up (2nd and subsequent frames after release)
        justPressed,   // just pressed this frame
        down,          // still down (2nd and subsequent frames after press)
        justReleased,  // just released this frame
        tapped,        // pressed and released, both in this frame
    };

    class KeyTracker {
        KeyState state{KeyState::up};
        FocusContext focus;
    public:
        void setJustPressed() { state = KeyState::justPressed; }
        void setJustReleased()
        {
            // A quick tap must not get lost when frames are slow
            bool isTap = state == KeyState::justPressed || state == KeyState::tapped;
            state = isTap ? KeyState::tapped : KeyState::justReleased;
        }
        void setDown() { state = KeyState::down; }
        void setUp() { state = KeyState::up; }
        KeyState getState() const { return state; }
        bool isPressed() const { return state == KeyState::down || isJustPressed(); }
        bool isJustPressed() const { return state == KeyState::justPressed || state == KeyState::tapped; }
        bool isJustReleased() const { return state == KeyState::justReleased || state == KeyState::tapped; }
    };

    class MouseTracker : public KeyTracker {
    public:
        int mouseDownX;
        int mouseDownY;
        int mouseDragMaxX;
        int mouseDragMaxY;
    public:
        void onMouseDown(int x, int y) { setJustPressed(); mouseDownX = x; mouseDownY = y; mouseDragMaxX = 0; mouseDragMaxY = 0; }
        void onMouseDrag(int x, int y) { mouseDragMaxX = std::max(mouseDragMaxX, std::abs(x - mouseDownX)); mouseDragMaxY = std::max(mouseDragMaxY, std::abs(y - mouseDownY)); }
        void onMouseUp(int x, int y) { setJustReleased(); }
        double maxDrag() const { return std::hypot(mouseDragMaxX, mouseDragMaxY); }
    };

    FocusContext keyboardFocus;
    FocusContext mouseFocus;

    int minKeyStateIdx; // minimum idx of keyState that was changed this update cycle
    int maxKeyStateIdx;                  // max idx of keyState that was changed this update cycle
    std::vector<KeyTracker> keyState;

    int minMouseStateIdx; // minimum idx of keyState that was changed this update cycle
    int maxMouseStateIdx;                  // max idx of keyState that was changed this update cycle
    std::vector<MouseTracker> mouseState;

    Key pressedKey{Key::None}; // most recent key pressed, but one frame only
    MouseButton pressedButton{MouseButton::None};      // most recent mouse button pressed, but one frame only
    int wheelDelta{0};

    int currMouseX{0};
    int currMouseY{0};

    // Where the system last said that the mouse is. While it's captured, this has no limits.
    Vec2d systemMouse;
    bool  knowsSystemMouse{false};
    Vec2d movement; // during this frame
    bool  isCaptured{false};

    std::vector<Event> _events;
    Gamepads           gamepads;
public:
    EventManager();
    virtual ~EventManager() = default;

    bool   isKeyPressed(Key c) const override { return keyState[(int)c].isPressed(); }
    bool   onKeyPress(Key c) const override { return keyState[(int)c].isJustPressed(); }
    bool   onKeyRelease(Key c) const override { return keyState[(int)c].isJustReleased(); }

    bool   isMousePressed(MouseButton button) const override { return mouseState[(int)button].isPressed();; }
    bool   onMousePress(MouseButton button) const override { return mouseState[(int)button].isJustPressed(); }
    bool   onMouseRelease(MouseButton button) const override { return mouseState[(int)button].isJustReleased(); }

    double maxDragDistance(MouseButton button) const override { return mouseState[(int)button].maxDrag(); }

    int   mouseDragStartX(MouseButton button) const override { return mouseState[(int)button].mouseDownX; }
    int   mouseDragStartY(MouseButton button) const override { return mouseState[(int)button].mouseDownY; };

    Key    getKeyPressed() const override { return pressedKey; }
    MouseButton getMousePressed() const override { return pressedButton; }
    int    getWheelDelta() const override { return wheelDelta; }

    const std::vector<Event>& events() const override ;

    const Gamepad& gamepad(int number = 0) const override { return gamepads.get(number); }
protected:
    void postEvent(int x, int y, EvtType evtType, ModKey mods, int arg) override;
    void updateInputs();
    void setMouseCaptured(bool captured);
    void updateGamepads(const std::vector<GamepadState>& devices) { gamepads.update(devices); } // once per frame
private:
    void resetKeyChangeIdx();
    void updateKeyChangeIdx(int idx);

    void resetMouseChangeIdx();
    void updateMouseChangeIdx(int idx);

    // EventSource interface
public:
    constexpr int mousePosX() const override { return currMouseX; }
    constexpr int mousePosY() const override { return currMouseY; }
    Vec2d mouseMovement() const override { return movement; }
    bool  isMouseCaptured() const override { return isCaptured; }

    // WindowEventSink interface
public:
    void setMousePos(double x, double y) override;
    constexpr int currMousePosX() const override { return currMouseX; }
    constexpr int currMousePosY() const override { return currMouseY; }
};

}

#endif // EVENTMANAGER_H
