
#include "layoutbutton.h"
#include "rectdraw.h"

using namespace mssm;


LayoutButtonBase::LayoutButtonBase(Private privateTag, LayoutContext *context, ButtonType buttonType, ButtonSet2 *buttonSet, double autoPressHoverTime)
    : LayoutBase{context}, type{buttonType}, buttonSet2{buttonSet}
{
    if (buttonSet) {
        buttonSet->add(this, autoPressHoverTime);
    }
}

LayoutButtonBase::~LayoutButtonBase()
{
    if (buttonSet2) {
        buttonSet2->remove(this);
    }
}

void LayoutButtonBase::onButtonPress(const PropertyBag& parentProps, bool pressValue)
{
    if (buttonSet2) {
        buttonSet2->onButtonPress(parentProps, this, pressValue);
    }
}

void LayoutButtonBase::setChecked(bool newChecked)
{
    if (checked == newChecked) {
        return;
    }
    checked = newChecked;
}

LayoutBase::EvtRes LayoutButtonBase::onMouse(const PropertyBag& parentProps, MouseEventReason reason, const MouseEvt &evt)
{
    mode = hoverTrack.preProcMouse(this, evt, true);

    // switch (evt.action) {
    // case MouseEvt::Action::none:
    // case MouseEvt::Action::scroll:
    // case MouseEvt::Action::enter:
    // case MouseEvt::Action::move:
    // case MouseEvt::Action::drag:
    //     break;
    // case MouseEvt::Action::press:
    //     mode = DrawMode::pressing;
    //     grabMouse();
    //     if (type == ButtonType::checkbox) {
    //         checked = !checked;
    //         onButtonPress(parentProps, checked);
    //     }
    //     else if (type == ButtonType::radio) {
    //         checked = true;
    //         onButtonPress(parentProps, checked);
    //     }
    //     break;
    // case MouseEvt::Action::release:
    //     if (evt.insideElement) {
    //         if (hasDragFocus() && type == ButtonType::normal) {
    //             onButtonPress(parentProps, true);
    //         }
    //         mode = DrawMode::hover;
    //     }
    //     else {
    //         mode = DrawMode::normal;
    //     }
    //     if (hasDragFocus()) {
    //         releaseMouse();
    //     }
    //     break;
    // case MouseEvt::Action::exit:
    //     mode = DrawMode::normal;
    //     break;
    // case MouseEvt::Action::exitOverlayParent:
    //     break;
    // }

    switch (evt.action) {
    case MouseEvt::Action::none:
    case MouseEvt::Action::scroll:
    case MouseEvt::Action::enter:
    case MouseEvt::Action::move:
    case MouseEvt::Action::drag:
    case MouseEvt::Action::exit:
    case MouseEvt::Action::exitOverlayParent:
        break;
    case MouseEvt::Action::press:
        if (type == ButtonType::checkbox) {
            checked = !checked;
            onButtonPress(parentProps, checked);
        }
        else if (type == ButtonType::radio) {
            checked = true;
            onButtonPress(parentProps, checked);
        }
        break;
    case MouseEvt::Action::release:
        if (evt.insideElement) {
            if (hasDragFocus() && type == ButtonType::normal) {
                onButtonPress(parentProps, true);
            }
        }
        break;
    }

    mode = hoverTrack.postProcMouse(this, evt, true);

    return EvtRes::propagate;
}

// void ButtonSet::onButtonPress(const PropertyBag &parentProps, LayoutButtonPtr button, int buttonIndex, bool checked)
// {
//     if (isRadio) {
//         for (int i = 0; i < buttons.size(); ++i) {
//             if (i != buttonIndex) {
//                 buttons[i]->setChecked(false);
//             }
//         }
//     }
// }



LayoutButton::LayoutButton(Private privateTag,
                           LayoutContext *context,
                           LayoutPtr child,
                           LayoutButton::ButtonType buttonType,
                           ButtonCallback callback,
                           int buttonId)
    : LayoutButtonBase{privateTag, context, buttonType, {}},
    child{child},
    callback{callback},
    buttonId{buttonId}
{
    setParentsOfChildren();
}

LayoutButton::LayoutButton(Private privateTag, LayoutContext *context, LayoutPtr child, ButtonType buttonType, ButtonSet2 *buttonSet, double autoPressHoverTime)
    : LayoutButtonBase{privateTag, context, buttonType, buttonSet, autoPressHoverTime},
    child{child},
    callback{},
    buttonId{0}
{
     setCallback(buttonSet->createCallback());
     setParentsOfChildren();
}

void LayoutButton::bind(bool* variable)
{
    checkedVariable = variable;
    checked = *variable;
}

void LayoutButton::onButtonPress(const PropertyBag& parentProps, bool pressValue)
{
    if (checkedVariable && type == ButtonType::checkbox) {
        // the program may have changed the variable since this was last drawn
        checked = !*checkedVariable;
        *checkedVariable = checked;
        pressValue = checked;
    }
    if (callback) {
        callback(parentProps, std::static_pointer_cast<LayoutButton>(shared_from_this()), buttonId, pressValue);
    }
}



void LayoutButton::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    if (checkedVariable) {
        checked = *checkedVariable;
    }
    if (showCheckMark) {
        drawCheckMark(g);
        child->draw(parentProps, g);
        return;
    }

    const Theme& theme = context->getTheme();
    const bool isTab = style != DrawStyle::button && style != DrawStyle::menu;
    const bool isOn = checked && type != ButtonType::normal;
    const bool isAccent = (isOn || standsOut) && style == DrawStyle::button;

    const Skin& skin = isAccent ? theme.mainButtonSkin : theme.buttonSkin;
    if (skin && style == DrawStyle::button) {
        drawSkin(g, thisRect(), skin, mode);
        if (child) {
            child->draw(parentProps, g);
        }
        return;
    }

    Color fill = theme.control;
    if (isAccent) {
        fill = theme.accent;
    }
    else if (isOn && style == DrawStyle::menu) {
        fill = theme.pressed(fill);
    }
    else if (isTab && !isOn) {
        fill = theme.background;
    }
    if (mode == DrawMode::hover && !(isTab && isOn)) {
        fill = theme.hovered(fill);
    }
    else if (mode == DrawMode::pressing && !isTab) {
        fill = theme.pressed(fill);
    }
    drawFrame(g, isAccent ? fill : theme.controlBorder, fill);

    if (child) {
        if (isAccent) {
            child->draw(parentProps.withModification("TextColor", theme.textOnAccent()), g);
        }
        else {
            child->draw(parentProps, g);
        }
    }
}

void LayoutButton::drawFrame(mssm::Canvas2d &g, mssm::Color border, mssm::Color fill)
{
    const int corners = context->getTheme().corners;
    RectI rect = thisRect();
    switch (style) {
    case DrawStyle::button:
        break;
    case DrawStyle::tabTop: // a tab's other side is under what it belongs to
        rect.growDown(corners);
        break;
    case DrawStyle::tabBottom:
        rect.growUp(corners);
        break;
    case DrawStyle::tabLeft:
        rect.growRight(corners);
        break;
    case DrawStyle::tabRight:
        rect.growLeft(corners);
        break;
    case DrawStyle::menu:
        drawRect(g, rect, border, fill);
        return;
    }
    drawRoundedRect(g, rect, 0, corners, border, fill);
}

void LayoutButton::drawCheckMark(mssm::Canvas2d &g)
{
    const int size = scaled(18);
    const Theme& theme = context->getTheme();
    const RectI box{{pos.x, pos.y + (height - size) / 2}, size, size};
    Color fill = checked ? theme.accent : theme.control;
    if (mode != DrawMode::normal) {
        fill = theme.hovered(fill);
    }
    const Skin& skin = checked ? theme.mainButtonSkin : theme.textBoxSkin;
    if (skin) {
        drawSkin(g, box, skin, mode);
    }
    else {
        drawRoundedRect(g, box, 0, std::min(theme.corners, scaled(5)), checked ? fill : theme.controlBorder, fill);
    }
    if (checked) {
        const Vec2d corner = cast<Vec2d>(box.upperLeft());
        const double scale = size / 18.0;
        for (double down = 0; down <= scale; down += 0.5) { // lines below each other make a thick one
            const Vec2d start = corner + Vec2d{0, down};
            g.polyline({start + Vec2d{4, 8.5} * scale, start + Vec2d{7.5, 12} * scale, start + Vec2d{14, 5} * scale}, skin ? theme.text : theme.textOnAccent());
        }
    }
}

SizeBound2d LayoutButton::getBound(const PropertyBag& parentProps)
{
    auto bound = child->getBound(parentProps);
    bound.grow(contentInset(), contentInset());
    return bound;
}

void LayoutButton::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
    if (child) {
        child->resize(parentProps, rect.makeInset(contentInset()));
    }
}

void LayoutButton::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
    if (child) {
        f(child.get());
    }
}



ButtonSet2::ButtonSet2(bool isRadio, std::function<void (int, bool)> onPress)
    : isRadio{isRadio}, onPress{onPress}
{

}

ButtonSet2::~ButtonSet2()
{
    for (auto& b : buttons) {
        if (b.button->buttonSet2 == this) {
            b.button->buttonSet2 = nullptr;
        }
    }
}

void ButtonSet2::setCallback(std::function<void (int, bool)> onPress)
{
    this->onPress = onPress;
}

LayoutButtonBase *ButtonSet2::add(LayoutButtonBase *button, double autoClickTime)
{
    buttons.push_back({ button, autoClickTime });
    return buttons.back().button;
}

void ButtonSet2::remove(LayoutButtonBase *button)
{
    buttons.erase(std::remove_if(buttons.begin(), buttons.end(), [button](auto& b) { return button == b.button; }), buttons.end());
}

std::function<void (const PropertyBag &, LayoutButtonPtr, int, bool)> ButtonSet2::createCallback()
{
    return [this] (const PropertyBag &parentProps, LayoutButtonPtr button, int id, bool pressValue) {
        onButtonPress(parentProps, button.get(), pressValue);
    };
}

void ButtonSet2::onButtonPress(const PropertyBag &parentProps, LayoutButtonBase *button, bool pressValue)
{
    for (int i = 0; i < buttons.size(); ++i) {
        if (buttons[i].button == button) {
            onButtonPress(parentProps, button, i, pressValue);
        }
        else {
            // other button
            if (isRadio && pressValue) {
                buttons[i].button->setChecked(false);
            }
        }
    }
}

void ButtonSet2::onButtonPress(const PropertyBag &parentProps, LayoutButtonBase *button, int buttonIndex, bool pressValue)
{
    if (onPress) {
        onPress(buttonIndex, pressValue);
    }
}

void ButtonSet2::checkClickOnHover(const PropertyBag &parentProps)
{
    for (int i = 0; i < buttons.size(); ++i) {
        auto& b = *buttons[i].button;
        double hoverTime = buttons[i].autoClickTime;
        if (hoverTime != 0 && !b.isChecked() && b.getHoverTime() > hoverTime) {
            b.onButtonPress(parentProps, true);
            b.setChecked(true);
        }
    }
}
