#ifndef LAYOUTCONTEXT_H
#define LAYOUTCONTEXT_H

#include "windowbase.h"
#include "propertybag.h"
#include "recti.h"
#include "textgeometry.h"
#include "theme.h"
#include "vec2d.h"
#include "windowevents.h"
#include <memory>
#include <vector>

class LayoutBase;

using LayoutPtr = std::shared_ptr<LayoutBase>;

class MouseEvt {
public:
    enum class Action {
        none,
        enter,
        exit,
        move,
        drag,
        press,
        release,
        scroll,
        exitOverlayParent // mouse exited parent of this overlay
    };
    Action action{};
    mssm::MouseButton button{mssm::MouseButton::Left};
    Vec2d pos;
    mssm::ModKey  mods;
    Vec2d dragDelta;
    double dragMax;
    bool insideElement{false};

    std::string actionName() const;
};

class KeyEvt {
public:
    enum class Action {
        press,
        repeat,
        release,
        type // a character was typed. This comes after the press or repeat of its key
    };
    Action action{};
    mssm::Key key{mssm::Key::None};
    int character{0}; // only for type (Unicode)
    mssm::ModKey  mods;
    Vec2d pos;
    bool insideElement{false};
    bool hasCtrl() const { return static_cast<int>(mods) & static_cast<int>(mssm::ModKey::Ctrl);  }
    bool hasAlt() const { return static_cast<int>(mods) & static_cast<int>(mssm::ModKey::Alt);   }
    bool hasShift() const { return static_cast<int>(mods) & static_cast<int>(mssm::ModKey::Shift); }
};

enum class MouseEventReason {
    debug,
    exit,
    exitOverlay,
    within,
    containsGrab,
    isGrab,
    hoverOnly,  // mouse is grabbed elsewhere.  This is just to track mouse enter/exit
};

class HoverChain {
    std::vector<LayoutPtr> chain;
public:
    void onRemove(LayoutPtr ptr);
};

class LayoutContext : public TextMetrics {
    enum class OverlayMutationType {
        push,
        remove
    };

    struct OverlayMutation {
        OverlayMutationType type{};
        LayoutPtr overlay;
    };

    class HoverItem {
    public:
        LayoutPtr element;
        double hoverTime{};
    };

    LayoutPtr keyFocus{};
    LayoutPtr dragFocus{};
    bool needsResize{true};
    RectI windowRect;
    mssm::Theme theme;       // as the program chose it
    mssm::Theme scaledTheme;
    double scale{1};
    bool debug{false};
    std::vector<HoverItem> hoverChain;
    int eventDispatchDepth{0};
    std::vector<OverlayMutation> pendingOverlayMutations;
public: // TODO: make private later
    std::vector<LayoutPtr> overlays;
public:
    void updateWindowRect(const RectI& windowRect);
    const RectI& getWindowRect() const { return windowRect; }

    // How the widgets look. A new theme can change their size too.
    void setTheme(const mssm::Theme& newTheme) { theme = newTheme; updateScaledTheme(); }
    const mssm::Theme& getTheme() const { return scaledTheme; } // its sizes are already scaled
    const mssm::Theme& getUnscaledTheme() const { return theme; }

    // How large everything is, compared to the sizes in the theme and in the widgets' code
    void setScale(double newScale);
    double getScale() const { return scale; }
    int scaled(int size) const { return mssm::scaledSize(size, scale); }

 //   virtual mssm::CoreWindow* getWindow() = 0;
    // focus handling
    void setKeyboardFocus(LayoutPtr focusElement);
    void setDragFocus(LayoutPtr focusElement);
    bool hasDragFocus(LayoutPtr focusElement) const { return dragFocus == focusElement; }
    bool isAnyKeyboardFocus() const { return static_cast<bool>(keyFocus); }
    bool isAnyDragFocus() const { return static_cast<bool>(dragFocus); }

    void setDebug(bool debug) { this->debug = debug; }
    bool getDebug() const { return debug; }

    // TextMetrics
    virtual const FontInfo &defaultFont() const = 0;
    virtual void   textExtents(const FontInfo &sizeAndFace, const std::string& str, TextExtents& extents) = 0;
    virtual double textWidth(const FontInfo &sizeAndFace, const std::string& str) = 0;
    virtual std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text) = 0;

    virtual std::vector<mssm::Event> events() = 0;
    virtual Vec2d mouseDragStart(mssm::MouseButton button) const = 0;
    virtual double maxDragDistance(mssm::MouseButton button) const = 0;

    // cursor
    virtual void setCursor(mssm::CoreWindowCursor cursor) = 0;
    virtual mssm::CoreWindowCursor getCursor() const = 0;

    virtual Vec2d mousePos() const = 0;

    virtual void debugMouse(const RectI& rect, MouseEventReason reason, const MouseEvt& evt) = 0;

    void setNeedsResize() { needsResize = true; }
    bool getNeedsResize() const { return needsResize; }
    void clearNeedsResize() { needsResize = false; }

    // For changes that only affect drawing. Every frame is drawn, so this does nothing for now.
    void setNeedsPaint() {}

    void pushOverlay(LayoutPtr overlay);
    void removeOverlay(LayoutPtr overlay);
    // Remove element and descendants from hover chain (e.g. before collapse or deferred overlay close).
    void detachHoverChainFromElement(LayoutPtr element);
    void beginEventDispatch();
    void endEventDispatch();

    void updateHoverChain(const PropertyBag &parentProps, LayoutPtr hoverElement, bool isInside, Vec2d pos);
    void iterateHoverChain(std::function<void(LayoutBase*)> f);
    void iterateHoverChain(std::function<void(LayoutBase*,double)> f); // passes hoverTime as second parameter
    void updateHoverTimes(double elapsedTimeS);
    double getHoverTime(const LayoutBase *element) const;
    bool hasHoverEntries() const { return !hoverChain.empty(); }

    virtual void resizeOverlays(const PropertyBag& parentProps, const RectI& rect);

private:
    void updateScaledTheme();
    [[noreturn]] void failValidation(const char* stage, const std::string& message) const;
    std::string buildDebugStateSummary() const;
    void validateHoverChain(const char* stage) const;
    void validateOverlayStack(const char* stage) const;
    void pushOverlayNow(LayoutPtr overlay);
    void removeOverlayNow(LayoutPtr overlay);
    void applyPendingOverlayMutations();
    void sendEnter(const PropertyBag &parentProps, LayoutPtr element, Vec2d pos);
    void sendExit(const PropertyBag& parentProps, LayoutPtr element, Vec2d pos);
    void truncateHoverChain(const PropertyBag &parentProps, int depth, Vec2d pos);


};

#endif // LAYOUTCONTEXT_H
