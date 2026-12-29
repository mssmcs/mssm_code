#include "layoutseparator.h"
#include "rectdraw.h"

using namespace mssm;

void LayoutSeparator::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    const int thickness = scaled(1);
    const RectI line = width >= height ? RectI{{pos.x, pos.y + (height - thickness) / 2}, width, thickness}
                                       : RectI{{pos.x + (width - thickness) / 2, pos.y}, thickness, height};
    drawRect(g, line, TRANS, context->getTheme().border);
}

SizeBound2d LayoutSeparator::getBound(const PropertyBag& parentProps)
{
    return SizeBound2d{SizeBound{scaled(3)}, SizeBound{scaled(3)}};
}

void LayoutSeparator::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
}

void LayoutSeparator::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
}
