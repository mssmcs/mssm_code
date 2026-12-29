#include "layouthelper.h"

#include <iomanip>
#include <sstream>

LayoutHelper::HStack::operator LayoutHelper::Builder() const
{
    auto tmp = children;
    auto config = this->config;
    return [tmp, config](LayoutContext* context) {
        std::vector<LayoutPtr> kids;
        for (auto& c : tmp) {
            kids.push_back(c(context));
        }
        auto widget = LayoutStacked::make(context, true, Justify::begin, CrossJustify::stretch, kids);
        config.applyTo(widget);
        return widget;
    };
}

LayoutHelper::VStack::operator LayoutHelper::Builder() const
{
    auto tmp = children;
    auto config = this->config;
    return [tmp, config](LayoutContext* context) {
        std::vector<LayoutPtr> kids;
        for (auto& c : tmp) {
            kids.push_back(c(context));
        }
        auto widget = LayoutStacked::make(context, false, Justify::begin, CrossJustify::stretch, kids);
        config.applyTo(widget);
        return widget;
    };
}

LayoutHelper::GridRowWrapper::operator LayoutHelper::GridRowBuilder() const
{
    auto tmp = children;  
    return [tmp](LayoutContext* context) {
        std::vector<LayoutPtr> kids;
        for (auto& c : tmp) {
            kids.push_back(c(context));
        }
        return LayoutGridRow::make(context, kids);
    };
}

LayoutHelper::Grid::operator LayoutHelper::Builder() const
{
    auto tmp = children;
    auto config = this->config;
    return [tmp, config](LayoutContext* context) {
        std::vector<LayoutGridRowPtr> kids;
        for (auto& c : tmp) {
            kids.push_back(c(context));
        }
        auto widget = LayoutGrid::make(context, kids);
        config.applyTo(widget);
        return widget;
    };
}

namespace LayoutHelper {


Builder operator|(Wrapper aw, Wrapper bw) {
    Builder a = aw;
    Builder b = bw;

    return [a, b](LayoutContext* context) {
        return LayoutSplitter::make(context, true, a(context), b(context));
    };
}

Builder operator/(Wrapper aw, Wrapper bw) {
    Builder a = aw;
    Builder b = bw;
    return [a, b](LayoutContext* context) {
        return LayoutSplitter::make(context, false, a(context), b(context));
    };
}

Tabs::operator Builder() const
{
    auto tmp = children;
    auto config = this->config;
    bool isHorizontal = this->isHorizontal;

    return [isHorizontal, tmp, config](LayoutContext* context) {
        std::vector<LayoutTabs::Tab> kids;
        for (auto& c : tmp) {
            kids.push_back({c.label, c.content(context)});
        }
        auto widget = LayoutTabs::make(context, isHorizontal, kids);
        config.applyTo(widget);
        return widget;
    };
}


HSplit::operator Builder() const
{
    Builder left = this->left;
    Builder right = this->right;
    auto config = this->config;
    return [left, right, config](LayoutContext *context) {
        auto widget = LayoutSplitter::make(context, true, left(context), right(context));
        config.applyTo(widget);
        return widget;
    };
}

VSplit::operator Builder() const
{
    Builder top = this->top;
    Builder bottom = this->bottom;
    auto config = this->config;
    return [top, bottom, config](LayoutContext *context) {
        auto widget = LayoutSplitter::make(context, false, top(context), bottom(context));
        config.applyTo(widget);
        return widget;
    };
}

Button::operator Builder() const
{
    std::string txt = label;
    auto config = this->config;
    auto callback = this->callback;

    return [txt, config, callback](LayoutContext *context) {
        auto widget = LayoutButton::make(context, LayoutLabel::make(context, txt));
        config.applyTo(widget);
        if (callback) {
            widget->setCallback(callback);
        }
        return widget;
    };
}


MainButton::operator Builder() const
{
    return [button = Button::operator Builder()](LayoutContext *context) {
        LayoutPtr widget = button(context);
        static_cast<LayoutButton&>(*widget).standsOut = true;
        return widget;
    };
}

CheckBox::operator Builder() const
{
    std::string txt = label;
    auto config = this->config;
    auto callback = this->callback;
    auto variable = this->variable;

    return [txt, config, callback, variable](LayoutContext *context) {
        auto label = LayoutLabel::make(context, txt);
        if (variable) {
            label->setHAlign(HAlign::left);
            label->setPadding(Padding{3, 3, LayoutButton::checkMarkWidth, 0});
        }
        auto widget = LayoutButton::make(context, label, 0, LayoutButton::ButtonType::checkbox);
        if (variable) {
            widget->showCheckMark = true;
            widget->bind(variable);
        }
        config.applyTo(widget);
        if (callback) {
            widget->setCallback(callback);
        }
        return widget;
    };
}

Slider::operator Builder() const
{
    return [slider = *this](LayoutContext *context) -> LayoutPtr {
        auto widget = LayoutSlider::make(context, slider.isHorizontal, slider.minValue, slider.maxValue, slider.value);
        if (slider.setVariable) {
            widget->bind(slider.getVariable, slider.setVariable);
        }
        if (slider.wholeNumbers && slider.maxValue > slider.minValue) {
            // the wheel moves by at least one
            widget->wheelStep = std::max(widget->wheelStep, 1 / (slider.maxValue - slider.minValue));
        }
        slider.config.applyTo(widget);
        if (!slider.label) {
            return widget;
        }
        auto stack = LayoutStacked::make(context, false, Justify::begin, CrossJustify::stretch, {slider.label(context), widget});
        stack->setInnerMargins(0, 0);
        return stack;
    };
}

std::string showNumber(double number)
{
    if (!std::isfinite(number)) {
        return std::to_string(number);
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << number;
    std::string text = out.str();
    text.erase(text.find_last_not_of('0') + 1);
    if (text.back() == '.') {
        text.pop_back();
    }
    return text == "-0" ? "0" : text;
}

Label::operator Builder() const
{
    return [text = text, value = value, config = config](LayoutContext *context) {
        auto widget = LayoutLabel::make(context, text);
        if (value) {
            widget->setValueSource(value);
        }
        widget->setHAlign(HAlign::left);
        widget->setPadding(Padding{2, 0});
        config.applyTo(widget);
        return widget;
    };
}

Heading::operator Builder() const
{
    return [text = text, config = config](LayoutContext *context) {
        auto widget = LayoutLabel::make(context, text);
        widget->setHeading(true);
        widget->setHAlign(HAlign::left);
        widget->setPadding(Padding{2, 0});
        config.applyTo(widget);
        return widget;
    };
}

Separator::operator Builder() const
{
    return [config = config](LayoutContext *context) {
        auto widget = LayoutSeparator::make(context);
        config.applyTo(widget);
        return widget;
    };
}

TextBox::operator Builder() const
{
    return [name = name, variable = variable, config = config](LayoutContext *context) {
        auto widget = LayoutText::make(context, *variable);
        widget->bind(variable);
        config.applyTo(widget);
        auto label = LayoutLabel::make(context, name);
        label->setHAlign(HAlign::left);
        label->setPadding(Padding{2, 0});
        label->setMuted(true);
        auto stack = LayoutStacked::make(context, false, Justify::begin, CrossJustify::stretch, {label, widget});
        stack->setInnerMargins(2, 2);
        return stack;
    };
}

Scroll::operator Builder() const
{
    Builder child = this->child;
    auto config = this->config;
    return [child, config](LayoutContext *context) {
        auto widget = LayoutScroll::make(context, child(context));
        config.applyTo(widget);
        return widget;
    };
}

Panel::operator Builder() const
{
    mssm::Color color = this->color;
    auto bound = this->bound;
    auto config = this->config;
    return [color, config, bound](LayoutContext *context) {
        auto widget = LayoutColor::make(context, color, bound);
        config.applyTo(widget);
        return widget;
    };
}

ImagePanel::operator Builder() const
{
    mssm::Image image = this->image;
    auto config = this->config;
    return [image, config](LayoutContext *context) {
        auto widget = LayoutImage::make(context, image);
        config.applyTo(widget);
        return widget;
    };
}

Menu::operator Builder() const
{
    auto tmp = children;
    auto config = this->config;
    bool isHorizontal = this->isHorizontal;

    return [isHorizontal, tmp, config](LayoutContext* context) {
        std::vector<LayoutMenu::Item> kids;
        for (auto& c : tmp) {
            if (c.callback) {
                kids.push_back({c.label, {}, c.callback});
            }
            else if (c.content) {
                kids.push_back({c.label, c.content(context), {}});
            }
            else {
                throw std::logic_error("Should have either callback or content!");
            }
        }
        auto widget = LayoutMenu::make(context, isHorizontal, kids);
        config.applyTo(widget);
        return widget;
    };
}

Flyout::operator Builder() const
{
    auto tmp = children;
    auto config = this->config;

    return [tmp, config](LayoutContext* context) {
        if (tmp.size() != 2) {
            throw std::logic_error("LayoutHelper::Flyout expects exactly 2 children");
        }
        auto widget = LayoutFlyout::make(context, tmp[0](context), tmp[1](context));
        config.applyTo(widget);
        return widget;
    };
}

Expander::operator Builder() const
{
    auto tmp = children;
    auto config = this->config;

    return [tmp, config](LayoutContext* context) {
        if (tmp.size() != 2) {
            throw std::logic_error("LayoutHelper::Expander expects exactly 2 children");
        }
        auto widget = LayoutExpander::make(context, tmp[0](context), tmp[1](context));
        config.applyTo(widget);
        return widget;
    };
}

Menu::Item::Item(std::string label, Builder content)
    : label{label}, content{content}
{
}

Menu::Item::Item(std::string label, std::function<void (std::string, int)> callback)
    : label{label}, callback{callback}
{
}

Menu::ItemWrapper::ItemWrapper(std::string label, Wrapper content)
    : label{label}, content{content}
{
}

Menu::ItemWrapper::ItemWrapper(std::string label, std::function<void (std::string, int)> callback)
    : label{label}, callback{callback}
{
}

Menu::ItemWrapper::operator Menu::Item() const
{
    if (content) {
        return Item{label, content};
    }
    else {
        return Item{label, callback};
    }
}

}
