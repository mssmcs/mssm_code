#include "windowlayoutcontext.h"

WindowLayoutContext::WindowLayoutContext(mssm::CoreWindow& window, mssm::Canvas2d& canvas, const FontInfo& font)
    : window{window}
    , canvas{canvas}
    , font{font}
{
}

void WindowLayoutContext::textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents)
{
    canvas.textExtents(sizeAndFace, str, extents);
}

double WindowLayoutContext::textWidth(const FontInfo& sizeAndFace, const std::string& str)
{
    return canvas.textWidth(sizeAndFace, str);
}

std::vector<double> WindowLayoutContext::getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text)
{
    return canvas.getCharacterXOffsets(sizeAndFace, startX, text);
}
