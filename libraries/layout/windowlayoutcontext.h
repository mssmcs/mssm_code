#ifndef WINDOWLAYOUTCONTEXT_H
#define WINDOWLAYOUTCONTEXT_H

#include "canvas2d.h"
#include "layoutcontext.h"
#include "windowbase.h"

// The LayoutContext for a program's own window. It works with every graphics back end:
//     WindowLayoutContext context(*g.getWindow(), g);
class WindowLayoutContext : public LayoutContext
{
    mssm::CoreWindow& window;
    mssm::Canvas2d& canvas;
    FontInfo font;
    mssm::CoreWindowCursor cursor{mssm::CoreWindowCursor::arrow};
public:
    WindowLayoutContext(mssm::CoreWindow& window, mssm::Canvas2d& canvas, const FontInfo& font = FontInfo{20});

    const FontInfo& defaultFont() const override { return font; }
    void setDefaultFont(const FontInfo& newFont) { font = newFont; setNeedsResize(); }
    void textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents) override;
    double textWidth(const FontInfo& sizeAndFace, const std::string& str) override;
    std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text) override;

    std::vector<mssm::Event> events() override { return window.events(); }
    Vec2d mouseDragStart(mssm::MouseButton button) const override { return window.mouseDragStart<Vec2d>(button); }
    double maxDragDistance(mssm::MouseButton button) const override { return window.maxDragDistance(button); }
    Vec2d mousePos() const override { return window.mousePos<Vec2d>(); }

    // LayoutManager gives the cursor to the window
    void setCursor(mssm::CoreWindowCursor newCursor) override { cursor = newCursor; }
    mssm::CoreWindowCursor getCursor() const override { return cursor; }

    void debugMouse(const RectI&, MouseEventReason, const MouseEvt&) override {}
};

#endif // WINDOWLAYOUTCONTEXT_H
