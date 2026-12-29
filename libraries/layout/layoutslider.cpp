
#include "layoutslider.h"
#include "rectdraw.h"

using namespace mssm;

LayoutSlider::LayoutSlider(Private privateTag,
                           LayoutContext *context,
                           bool isHorizontal,
                           double minValue,
                           double maxValue,
                           double value)
    : LayoutBase{context}, isHorizontal{isHorizontal}, minValue{minValue}, maxValue{maxValue}, value{value}
{
    setParentsOfChildren();
}

LayoutBase::EvtRes LayoutSlider::onMouse(const PropertyBag& parentProps, MouseEventReason reason, const MouseEvt &evt)
{
    const int dragThreshold = 10;

    readVariable();

    switch (evt.action) {
    case MouseEvt::Action::exitOverlayParent:
        break;
    case MouseEvt::Action::none:
    case MouseEvt::Action::enter:
        break;
    case MouseEvt::Action::scroll:
        applyWheel(evt.dragDelta.y);
        context->setNeedsPaint();
        return EvtRes::consumed;
    case MouseEvt::Action::move:
        hovering = true;
        break;
    case MouseEvt::Action::drag:
        if (!hasDragFocus()) {
            break; // the drag started somewhere else
        }
        hovering = true;
        if (evt.dragMax > dragThreshold) {
            int dragDistPixels = isHorizontal ? evt.dragDelta.x : evt.dragDelta.y;
            const double t = tFromValue(dragStartValue) + dragDistPixels / dragLength;
            changeValue(valueFromT(std::clamp(t, 0., 1.)));
        }
        break;
    case MouseEvt::Action::press:
        hovering = true;
        dragStartValue = value;
        dragLength = std::max(1., posMax());
        grabMouse();
        break;
    case MouseEvt::Action::release:
        if (!evt.insideElement) {
            hovering = false;
        }
        if (hasDragFocus()) {
            releaseMouse();
        }
        break;
    case MouseEvt::Action::exit:
        if (!hasDragFocus()) {
            hovering = false;
        }
        break;
    }
    
    return EvtRes::propagate;
}

void LayoutSlider::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    readVariable();

    const Theme& theme = context->getTheme();
    const int handleSize = this->handleSize();
    const int trackSize = this->trackSize();
    const RectI handleRect = calcHandleRect(posFromValue(value));
    const Vec2i32 middle = handleRect.center();

    RectI track = isHorizontal ? RectI{{pos.x, middle.y - trackSize / 2}, width, trackSize}
                               : RectI{{middle.x - trackSize / 2, pos.y}, trackSize, height};
    if (theme.textBoxSkin) {
        // around the part that is filled
        drawSkin(g, isHorizontal ? grown(track, scaled(Padding{1, 0})) : grown(track, scaled(Padding{0, 1})), theme.textBoxSkin);
        track = shrunk(track, scaled(isHorizontal ? Padding{1, 2} : Padding{2, 1}));
    }
    else {
        drawRoundedRect(g, track, 0, std::min(theme.corners, trackSize / 3), theme.controlBorder, theme.control);
    }

    // from the smallest value to the handle
    (isHorizontal ? track.width : track.height) = isHorizontal ? middle.x - track.pos.x : middle.y - track.pos.y;
    drawRoundedRect(g, track, 0, std::min(theme.corners, trackSize / 3), theme.accent, theme.accent);

    if (theme.mainButtonSkin) {
        drawSkin(g, grown(handleRect, scaled(isHorizontal ? Padding{2, 0} : Padding{0, 2})), theme.mainButtonSkin,
                 hovering ? HoverTrack::DrawMode::hover : HoverTrack::DrawMode::normal);
        return;
    }

    const Color handleColor = hovering ? theme.hovered(theme.accent) : theme.accent;
    if (2 * theme.corners >= handleSize / 2) {
        g.ellipse(cast<Vec2d>(middle), handleSize, handleSize, handleColor, handleColor);
    }
    else {
        drawRoundedRect(g, handleRect, 0, 2 * theme.corners, handleColor, handleColor);
    }
}

SizeBound2d LayoutSlider::getBound(const PropertyBag& parentProps)
{
    const SizeBound length{scaled(50)};
    const SizeBound thickness{scaled(22)};
    return isHorizontal ? SizeBound2d{length, thickness} : SizeBound2d{thickness, length};
}

void LayoutSlider::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
}

void LayoutSlider::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
}

void LayoutSlider::bind(std::function<double()> get, std::function<void(double)> set)
{
    getVariable = std::move(get);
    setVariable = std::move(set);
    readVariable();
}

void LayoutSlider::readVariable()
{
    if (getVariable) {
        value = getVariable();
    }
}

void LayoutSlider::changeValue(double newValue)
{
    value = newValue;
    if (setVariable) {
        setVariable(value);
        readVariable();
    }
    context->setNeedsPaint();
}

void LayoutSlider::stepValue(int count)
{
    double t = tFromValue(value);
    t += count * clickStep;
    t = std::clamp(t, 0., 1.);
    changeValue(valueFromT(t));
}

void LayoutSlider::applyWheel(int count)
{
    double t = tFromValue(value);
    t -= count * wheelStep;
    t = std::clamp(t, 0., 1.);
    changeValue(valueFromT(t));
}
