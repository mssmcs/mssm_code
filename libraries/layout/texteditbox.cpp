#include "texteditbox.h"
#include "layoutcore.h"
#include "rectdraw.h"

using namespace std;
using namespace mssm;

#include <chrono>

// TODO: move to library
inline double getCurrentTimeSeconds() {
    using Clock = std::chrono::high_resolution_clock;
    auto now = Clock::now();
    auto duration = std::chrono::duration<double>(now.time_since_epoch());
    return duration.count();
}


TextEditBox::TextEditBox(TextMetrics &metrics, const FontInfo &sizeAndFace, std::string text)
    : TextEditLine{text}
    , tg{metrics}
    , sizeAndFace{sizeAndFace}
{
    // initial update so that boxHeight
    tg.update(0, 0, sizeAndFace, text, hAlign, vAlign);
}

void TextEditBox::setFont(const FontInfo& font)
{
    if (font.getSize() == sizeAndFace.getSize() && font.getFace() == sizeAndFace.getFace()) {
        return;
    }
    sizeAndFace = font;
    syncTextGeometry();
}

void TextEditBox::setScale(double newScale)
{
    if (newScale != scale) {
        scale = newScale;
        textOffset = 0; // drawing moves the text again if the cursor would be outside
    }
}

RectI TextEditBox::textRect() const
{
    return shrunk(rect, Padding{0, paddingX()});
}

Vec2d TextEditBox::textDrawOrigin() const
{
    return cast<Vec2d>(rect.upperLeft()) + Vec2d{paddingX(), paddingY() + scaledSize(1, scale)}; // like LayoutLabel
}

void TextEditBox::syncTextGeometry()
{
    const Vec2d origin = textDrawOrigin();
    tg.update(origin.x + textOffset, origin.y, sizeAndFace, getText(), hAlign, vAlign);
}

void TextEditBox::adjustTextOffsetForCursor()
{
    const RectI rect = textRect();
    double x1;
    double y1;
    double x2;
    double y2;
    tg.getCursorLine(cursorPos, x1, y1, x2, y2);

    if (x1 < rect.left()) {
        textOffset += rect.left() - x1;
    } else if (x1 > rect.right()) {
        textOffset -= x1 - rect.right();
    }
}

void TextEditBox::draw(Canvas2d &g, const Theme& theme, bool hasFocus)
{
    const Vec2d origin = textDrawOrigin();

    if (theme.textBoxSkin) {
        drawSkin(g, rect, theme.textBoxSkin, hasFocus ? HoverTrack::DrawMode::hover : HoverTrack::DrawMode::normal);
    }
    else {
        drawRoundedRect(g, rect, 0, theme.corners, hasFocus ? theme.accent : theme.controlBorder, theme.control);
    }

    const int cursorWidth = scaledSize(2, scale);
    const RectI visible = grown(textRect(), Padding{0, cursorWidth}); // the cursor can be at either end
    g.pushClip(visible.left(), visible.top(), visible.width, visible.height, false);

    syncTextGeometry();
    adjustTextOffsetForCursor();
    syncTextGeometry();

    double x1;
    double y1;
    double x2;
    double y2;
    tg.getCursorLine(cursorPos, x1, y1, x2, y2);

    const Vec2d drawPos{origin.x + textOffset, origin.y};

    if (hasFocus && hasSelection()) {
        auto start = selectionStart();
        auto end = selectionEnd();
        auto first = text.substr(0, start);
        auto second = text.substr(end);
        auto middle = text.substr(start, end - start);

        double rx;
        double ry;
        double rw;
        double rh;
        tg.getRectForRange(start, end-1, rx, ry, rw, rh);
        g.rect({rx, ry}, rw, rh, TRANS, theme.accent);

        g.text({tg.getCharX(0), drawPos.y}, sizeAndFace, first, theme.text, hAlign, vAlign);
        g.text({tg.getCharX(start), drawPos.y}, sizeAndFace, middle, theme.textOnAccent(), hAlign, vAlign);
        g.text({tg.getCharX(end), drawPos.y}, sizeAndFace, second, theme.text, hAlign, vAlign);
    } else {
        g.text(drawPos, sizeAndFace, text, theme.text, hAlign, vAlign);
    }

    if (hasFocus) {
        const int alpha = static_cast<int>(180 + 75 * (sin(getCurrentTimeSeconds() * 5) * 0.5 + 0.5));
        const Color cursorColor{theme.text.r, theme.text.g, theme.text.b, static_cast<uint8_t>(alpha)};
        for (int i = 0; i < cursorWidth; i++) {
            g.line({x1 + i, y1}, {x2 + i, y2}, cursorColor);
        }
    }

    g.popClip();
}

bool TextEditBox::onClick(Vec2d pos)
{
    if (rect.within(pos)) {
        syncTextGeometry();
        selectionAnchor = tg.getCursorIndex(pos.x);
        cursorPos = selectionAnchor;
        clearSelection();
        return true;
    }
    return false;
}

void TextEditBox::onDrag(Vec2d pos)
{
    syncTextGeometry();

    // Use raw x so dragging past the widget edge can reach the start/end of the string.
    const int endPos = tg.getCursorIndex(pos.x);

    // Match keyboard selection model: cursorPos is the active end, anchor stays fixed.
    cursorPos = endPos;
    selectionDelta = selectionAnchor - endPos;

    adjustTextOffsetForCursor();
    syncTextGeometry();
}
