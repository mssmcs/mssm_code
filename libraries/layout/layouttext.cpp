
#include "layouttext.h"

using namespace mssm;

LayoutText::LayoutText(Private privateTag, LayoutContext *context, std::string text)
    : LayoutBase{context}, editBox{*context, context->defaultFont(), text}
{
    setParentsOfChildren();
}

void LayoutText::bind(std::string* textVariable)
{
    variable = textVariable;
    readVariable();
}

void LayoutText::readVariable()
{
    if (variable && *variable != editBox.getText()) {
        editBox.setText(*variable);
    }
}

LayoutBase::EvtRes LayoutText::onMouse(const PropertyBag& parentProps, MouseEventReason reason, const MouseEvt &evt)
{
    switch (evt.action) {
    case MouseEvt::Action::exitOverlayParent:
        break;
    case MouseEvt::Action::none:
    case MouseEvt::Action::enter:
        break;
    case MouseEvt::Action::exit:
        break;
    case MouseEvt::Action::move:
        break;
    case MouseEvt::Action::drag:
        if (hasDragFocus()) {
            editBox.onDrag(evt.pos);
            context->setNeedsPaint();
        }
        break;
    case MouseEvt::Action::press:
        if (editBox.onClick(evt.pos)) {
            grabKeyboard();
            grabMouse();
        }
        break;
    case MouseEvt::Action::release:
        if (hasDragFocus()) {
            releaseMouse();
        }
        break;
    case MouseEvt::Action::scroll:
        break;
    }
    
    return EvtRes::propagate;
}

LayoutBase::EvtRes LayoutText::onKey(const PropertyBag &parentProps, const KeyEvt &key)
{
    switch (key.action) {
    case KeyEvt::Action::press:
    case KeyEvt::Action::repeat:
        if (hasKeyFocus()) {
            readVariable();
            if (key.key.isPrintableAscii()) {
                return EvtRes::consumed; // the character comes separately
            }
            else {
                switch (key.key) {
                case Key::Left:
                    editBox.onLeft(key.hasShift());
                    context->setNeedsPaint();
                    break;
                case Key::Right:
                    editBox.onRight(key.hasShift());
                    context->setNeedsPaint();
                    break;
                case Key::Delete:
                    editBox.onDelete();
                    context->setNeedsPaint();
                    break;
                case Key::Backspace:
                    editBox.onBackspace();
                    context->setNeedsPaint();
                    break;
                case Key::ENTER:
                case Key::ESC:
                    releaseKeyboard();
                    break;
                }
                if (variable) {
                    *variable = editBox.getText();
                }
            }
        }
        break;
    case KeyEvt::Action::type:
        // The text is one byte per character, so it can only hold ASCII
        if (hasKeyFocus() && key.character >= 32 && key.character <= 126) {
            readVariable();
            editBox.addChar(static_cast<char>(key.character));
            if (variable) {
                *variable = editBox.getText();
            }
            context->setNeedsPaint();
            return EvtRes::consumed;
        }
        break;
    case KeyEvt::Action::release:
        break;
    }
    return EvtRes::propagate;
}

void LayoutText::draw(const PropertyBag& parentProps, mssm::Canvas2d& g)
{
    readVariable();
    editBox.draw(g, context->getTheme(), hasKeyFocus());
}

SizeBound2d LayoutText::getBound(const PropertyBag& parentProps)
{
    editBox.setFont(context->defaultFont());
    editBox.setScale(context->getScale());
    return {SizeBound(editBox.boxHeight()*2), SizeBound(editBox.boxHeight(), editBox.boxHeight())};
}

void LayoutText::resize(const PropertyBag& parentProps, const RectI& rect)
{
    setRect(rect);
    auto bound = getBound(parentProps);
    RectI contentRect;
    contentRect.pos = rect.pos;
    contentRect.width = bound.xBound.constrain(rect.width);
    contentRect.height = bound.yBound.constrain(rect.height);
    editBox.setRect({{contentRect.pos.x, contentRect.pos.y}, contentRect.width, contentRect.height});
}

void LayoutText::foreachChildImpl(std::function<void(LayoutBase *)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed)
{
}
