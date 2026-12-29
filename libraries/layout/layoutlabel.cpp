
#include "layoutlabel.h"
#include "rectdraw.h"

using namespace mssm;

LayoutLabel::LayoutLabel(Private privateTag, LayoutContext *context, std::string text, std::optional<int> fontSize)
    : LayoutBase{context}, text{text}, fontSize{fontSize}
{
    hAlign = HAlign::center;
    vAlign = VAlign::center;
    
    setParentsOfChildren();
}

LayoutLabel::~LayoutLabel()
{
}

FontInfo LayoutLabel::font() const
{
    const Theme& theme = context->getTheme();
    if (heading) {
        return theme.headingFont();
    }
    return {theme.font, fontSize ? scaled(*fontSize) : theme.textSize};
}

const std::string& LayoutLabel::currentText()
{
    if (textSource) {
        text = textSource();
    }
    return text;
}

void LayoutLabel::setText(std::string newText)
{
    text = std::move(newText);
    context->setNeedsResize();
}

void LayoutLabel::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    RectI contentRect = shrunk(thisRect(), scaled(padding));
    contentRect.pos.y += scaled(1); // most letters have nothing below the line, so they look too high without this
    const Vec2d tPos = textPos(contentRect, hAlign, vAlign);
    if (borderColor.a > 0 || backgroundColor.a > 0) {
        drawRect(g, thisRect(), borderColor, backgroundColor);
    }
    const Theme& theme = context->getTheme();
    Color color = theme.text;
    if (textColor) {
        color = *textColor;
    }
    else if (parentProps.hasProperty("TextColor")) {
        color = parentProps.getProperty<Color>("TextColor"); // on a button with the accent color
    }
    else if (valueSource || muted) {
        color = theme.mutedText;
    }
    g.text(tPos, font(), currentText(), color, hAlign, vAlign);
    if (valueSource) {
        g.text(textPos(contentRect, HAlign::right, vAlign), font(), valueSource(), theme.text, HAlign::right, vAlign);
    }
}

SizeBound2d LayoutLabel::getBound(const PropertyBag& parentProps)
{
    TextExtents extents;
    context->textExtents(font(), currentText(), extents);
    double textWidth = extents.textWidth;
    if (valueSource) {
        const int gap = scaled(12); // between the name and the value
        textWidth += gap + context->textWidth(font(), valueSource());
    }
    SizeBound2d bound{SizeBound(textWidth), SizeBound(extents.fontHeight, extents.fontHeight)};
    grow(bound, scaled(padding));
    return bound;
    
    //    return {SizeBound(extents.textWidth+padding.left+padding.right), SizeBound(extents.fontHeight + , extents.fontHeight + 4)};
}

void LayoutLabel::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
}

void LayoutLabel::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
}
