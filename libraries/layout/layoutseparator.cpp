#include "layoutseparator.h"
#include "rectdraw.h"

using namespace mssm;

void LayoutSeparator::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    const RectI line = width >= height ? RectI{{pos.x, pos.y + height / 2}, width, 1}
                                       : RectI{{pos.x + width / 2, pos.y}, 1, height};
    drawRect(g, line, TRANS, context->getTheme().border);
}

SizeBound2d LayoutSeparator::getBound(const PropertyBag& parentProps)
{
    return SizeBound2d{SizeBound{3}, SizeBound{3}};
}

void LayoutSeparator::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
}

void LayoutSeparator::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
}
