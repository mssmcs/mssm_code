#ifndef LAYOUTHELPER_H
#define LAYOUTHELPER_H

//#include "layoutcore.h"
#include "layoutcontainers.h"
#include "layoutwidgets.h"
#include "layouttabs.h"
#include "layoutmenu.h"
#include "layoutflyout.h"
#include "layoutexpander.h"
#include <cmath>
#include <concepts>
#include <functional>
#include <string>
#include <type_traits>

namespace LayoutHelper {

using Builder = std::function<LayoutPtr(LayoutContext*)>;
using GridRowBuilder = std::function<LayoutGridRowPtr(LayoutContext*)>;

template<typename T>
using Configurator = std::function<void(T*)>;

template<typename T>
class LayoutConfig {
public:
    Configurator<T> configFunc{};
    std::string  name;
public:
    LayoutConfig() {}

    LayoutConfig(std::string name) : name{name} {}
    LayoutConfig(Configurator<T> configFunc) : configFunc{configFunc} {}

    LayoutConfig(std::string name, Configurator<T> configFunc) : configFunc{configFunc}, name{name} {}

    void applyTo(std::shared_ptr<T>& ptr) const
    {
        ptr->setName(name);
        if (configFunc) {
            configFunc(ptr.get());
        }
    }
};

class Wrapper {
private:
    Builder layout{};
    bool initialized{true};
public:
    // Wrapper provides convenient implicit conversions for the layout DSL.
    // Each constructor stores a builder that materializes a widget in a context.
    Wrapper() : initialized{false} { layout = [](LayoutContext*) { return LayoutPtr{}; }; }
    Wrapper(Builder layout) : layout{layout}
    {
    }
    Wrapper(mssm::Color color)
    {
        layout = [color](LayoutContext* context) { return LayoutColor::make(context, color); } ;
    }
    Wrapper(std::string text)
    {
        layout = [text](LayoutContext* context) { return LayoutText::make(context, text); } ;
    }
    Wrapper(const char* text)
    {
        layout = [text](LayoutContext* context) { return LayoutLabel::make(context, text); } ;
    }
    Wrapper(LayoutPtr child)
    {
        layout = [child](LayoutContext* context) { return child; } ;
    }

    operator Builder() const { return layout; }
    operator bool() const { return initialized; }
};

template <typename T>
class BuilderBase {
protected:
    LayoutConfig<T> config{};
    using ConfigFunc = Configurator<T>;
public:
    BuilderBase(LayoutConfig<T> config = {}) : config{config} {}
    virtual operator Builder() const = 0;
    operator Wrapper() const { return static_cast<Builder>(*this); }
};

class HSplit : public BuilderBase<LayoutSplitter> {
private:
    Builder left;
    Builder right;
public:
    HSplit(LayoutConfig<LayoutSplitter> config, Wrapper a, Wrapper b) : BuilderBase{config}, left{a}, right{b} {}
    HSplit(Wrapper a, Wrapper b) : left{a}, right{b} {}
    operator Builder() const override;
};

class VSplit : public BuilderBase<LayoutSplitter>  {
private:
    Builder top;
    Builder bottom;
public:
    VSplit(LayoutConfig<LayoutSplitter> config, Wrapper a, Wrapper b) : BuilderBase{config}, top{a}, bottom{b} {}
    VSplit(Wrapper a, Wrapper b) : top{a}, bottom{b} {}
    operator Builder() const override;
};

class HStack : public BuilderBase<LayoutStacked>  {
private:
    std::vector<Builder> children;
public:
    HStack(LayoutConfig<LayoutStacked> config, std::initializer_list<Wrapper> kids) : BuilderBase{config} {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    HStack(std::initializer_list<Wrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    operator Builder() const override;
};

class VStack : public BuilderBase<LayoutStacked>  {
private:
    std::vector<Builder> children;
public:
    VStack(LayoutConfig<LayoutStacked> config, std::initializer_list<Wrapper> kids) : BuilderBase{config} {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    VStack(std::initializer_list<Wrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    explicit VStack(const std::vector<Wrapper>& kids) { // for widgets that aren't always there
        for (auto& c : kids) {
            children.push_back(c);
        }
    }
    operator Builder() const override;
};

class GridRowWrapper {
private:
    std::vector<Builder> children;
public:
    GridRowWrapper(std::initializer_list<Wrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    operator GridRowBuilder() const;
};

class Grid : public BuilderBase<LayoutGrid>  {
private:
    std::vector<GridRowBuilder> children;
public:
    Grid(LayoutConfig<LayoutGrid> config, std::initializer_list<GridRowWrapper> kids) : BuilderBase{config} {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    Grid(std::initializer_list<GridRowWrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    operator Builder() const override;
};

class Button : public BuilderBase<LayoutButton>  {
private:
    std::string label;
    LayoutButton::SimpleButtonCallback callback{};
public:
    Button(LayoutConfig<LayoutButton> config, std::string label) : BuilderBase{config}, label{label} {}
    Button(std::string label) : label{label} {}
    Button(std::string label, LayoutButton::SimpleButtonCallback callback) : label{label}, callback{callback} {}

    template <std::invocable Callback>
    Button(std::string label, Callback callback) : label{label}, callback{[callback](int, bool) mutable { callback(); }} {}

    operator Builder() const override;
};

// The button that a user most likely wants. It stands out with the theme's accent color.
class MainButton : public Button {
public:
    using Button::Button;
    operator Builder() const override;
};

class CheckBox : public BuilderBase<LayoutButton>  {
private:
    std::string label;
    LayoutButton::SimpleButtonCallback callback{};
    bool* variable{};
public:
    CheckBox(LayoutConfig<LayoutButton> config, std::string label) : BuilderBase{config}, label{label} {}
    CheckBox(std::string label) : label{label} {}
    CheckBox(std::string label, bool* variable) : label{label}, variable{variable} {}
    CheckBox(std::string label, LayoutButton::SimpleButtonCallback callback) : label{label}, callback{callback} {}

    operator Builder() const override;
};

class Panel : public BuilderBase<LayoutColor>  {
private:
    mssm::Color color;
    SizeBound2d bound;
public:
    Panel(LayoutConfig<LayoutColor> config, mssm::Color color, SizeBound2d bound = {200,200,50,50}) : BuilderBase{config}, color{color}, bound{bound} {}
    Panel(mssm::Color color, SizeBound2d bound = {200,200,50,50}) : color{color}, bound{bound} {}
    operator Builder() const override;
};

class ImagePanel : public BuilderBase<LayoutImage> {
private:
    mssm::Image image;
public:
    ImagePanel(LayoutConfig<LayoutImage> config, mssm::Image image) : BuilderBase{config}, image{image} {}
    ImagePanel(mssm::Image image) : image{image} {}
    operator Builder() const override;
};

// Numbers with at most two decimals, without zeros at the end
std::string showNumber(double number);

template <typename T>
std::string showValue(const T& value)
{
    if constexpr (std::is_same_v<T, bool>) {
        return value ? "yes" : "no";
    }
    else if constexpr (std::is_floating_point_v<T>) {
        return showNumber(value);
    }
    else if constexpr (std::is_same_v<T, char>) {
        return std::string(1, value);
    }
    else if constexpr (std::is_arithmetic_v<T>) {
        return std::to_string(value);
    }
    else {
        return value;
    }
}

template <typename T>
concept Showable = std::is_arithmetic_v<T> || std::same_as<T, std::string>;

template <typename T>
concept Number = std::is_arithmetic_v<T> && !std::same_as<T, bool> && !std::same_as<T, char>;

// Text on the left. With a variable, its value is on the right. The variable has to outlive the widget.
class Label : public BuilderBase<LayoutLabel>  {
private:
    std::string text;
    std::function<std::string()> value{};
public:
    Label(std::string text) : text{std::move(text)} {}
    template <Showable T>
    Label(std::string name, const T* variable) : text{std::move(name)}, value{[variable] { return showValue(*variable); }} {}
    operator Builder() const override;
};

// The title of a group of widgets
class Heading : public BuilderBase<LayoutLabel>  {
private:
    std::string text;
public:
    Heading(std::string text) : text{std::move(text)} {}
    operator Builder() const override;
};

// A line between widgets
class Separator : public BuilderBase<LayoutSeparator>  {
public:
    Separator() {}
    operator Builder() const override;
};

// A line of text that the user can edit, with its name above it
class TextBox : public BuilderBase<LayoutText>  {
private:
    std::string name;
    std::string* variable;
public:
    TextBox(std::string name, std::string* variable) : name{name}, variable{variable} {}
    operator Builder() const override;
};

class Slider : public BuilderBase<LayoutSlider>  {
private:
    Builder label{}; // shown above the slider
    std::function<double()> getVariable{};
    std::function<void(double)> setVariable{};
    bool wholeNumbers{false};
    bool isHorizontal{true};
    double minValue{0};
    double maxValue{100};
    double value{20};
public:
    Slider(LayoutConfig<LayoutSlider> config, bool isHorizontal) : BuilderBase{config}, isHorizontal{isHorizontal}  {}
    Slider(bool isHorizontal) : isHorizontal{isHorizontal}  {}
    // Shows the name and value above the slider. The variable has to outlive the widget.
    template <Number T, Number Min, Number Max>
    Slider(std::string name, T* variable, Min minValue, Max maxValue)
        : label{Label{name, variable}}
        , getVariable{[variable] { return static_cast<double>(*variable); }}
        , setVariable{[variable](double value) { *variable = static_cast<T>(std::is_integral_v<T> ? std::round(value) : value); }}
        , wholeNumbers{std::is_integral_v<T>}
        , minValue{static_cast<double>(minValue)}
        , maxValue{static_cast<double>(maxValue)}
        , value{static_cast<double>(*variable)}
    {}
    operator Builder() const override;
};

class Scroll : public BuilderBase<LayoutScroll>  {
private:
    Builder child;
public:
    Scroll(LayoutConfig<LayoutScroll> config, Wrapper child) : BuilderBase{config}, child{child} {}
    Scroll(Wrapper child) : child{child} {}
    operator Builder() const override;
};

// `a | b` creates a horizontal split, `a / b` creates a vertical split.
Builder operator|(Wrapper aw, Wrapper bw);
Builder operator/(Wrapper aw, Wrapper bw);

class Tabs : public BuilderBase<LayoutTabs>  {
protected:
    class Tab {
    public:
        std::string label;
        Builder content;
    };

public:
    class TabWrapper {
    public:
        std::string label;
        Wrapper content;
        TabWrapper(std::string label, Wrapper content) : label{std::move(label)}, content{content} {}
        operator Tab() const { return { label, content }; }
    };

protected:

    std::vector<Tab> children;
    bool isHorizontal;
public:
    Tabs(LayoutConfig<LayoutTabs> config, bool isHorizontal, std::initializer_list<TabWrapper> kids)
        : BuilderBase{config}, isHorizontal{isHorizontal}
    {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }

    Tabs(bool isHorizontal, std::initializer_list<TabWrapper> kids)
        : isHorizontal{isHorizontal}
    {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }

    operator Builder() const override;
};


class HTabs : public Tabs  {
public:
    HTabs(LayoutConfig<LayoutTabs> config, std::initializer_list<TabWrapper> kids)
        : Tabs(config, true, kids)
    {
    }

    HTabs(std::initializer_list<TabWrapper> kids)
        : Tabs(true, kids)
    {
    }
};

class VTabs : public Tabs  {
public:
    VTabs(LayoutConfig<LayoutTabs> config, std::initializer_list<TabWrapper> kids)
        : Tabs(config, false, kids)
    {
    }

    VTabs(std::initializer_list<TabWrapper> kids)
        : Tabs(false, kids)
    {
    }
};




class Menu : public BuilderBase<LayoutMenu>  {
protected:
    class Item {
    public:
        std::string label;
        Builder content;
        std::function<void(std::string label, int idx)> callback;
    public:
        Item(std::string label, Builder content);
        Item(std::string label, std::function<void(std::string label, int idx)> callback);
    };

public:
    class ItemWrapper {
    public:
        std::string label;
        Wrapper content;
        std::function<void(std::string label, int idx)> callback;
        ItemWrapper(std::string label, Wrapper content);
        ItemWrapper(std::string label, std::function<void(std::string label, int idx)> callback);
        operator Item() const;
    };

protected:

    std::vector<Item> children;

    bool isHorizontal;
public:
    Menu(LayoutConfig<LayoutMenu> config, bool isHorizontal, std::initializer_list<ItemWrapper> kids)
        : BuilderBase{config}, isHorizontal{isHorizontal}
    {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }

    Menu(bool isHorizontal, std::initializer_list<ItemWrapper> kids)
        : isHorizontal{isHorizontal}
    {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }

    Menu(bool isHorizontal, std::initializer_list<Wrapper> kids)
        : isHorizontal{isHorizontal}
    {
        for (const auto& kid : kids) {
            children.push_back(Item{"", kid});
        }
    }

    operator Builder() const override;
};



class HMenu : public Menu  {
public:
    HMenu(LayoutConfig<LayoutMenu> config, std::initializer_list<ItemWrapper> kids)
        : Menu(config, true, kids)
    {
    }

    HMenu(std::initializer_list<ItemWrapper> kids)
        : Menu(true, kids)
    {
    }

    HMenu(std::initializer_list<Wrapper> kids)
        : Menu(true, kids)
    {
    }
};

class VMenu : public Menu  {
public:
    VMenu(LayoutConfig<LayoutMenu> config, std::initializer_list<ItemWrapper> kids)
        : Menu(config, false, kids)
    {
    }

    VMenu(std::initializer_list<ItemWrapper> kids)
        : Menu(false, kids)
    {
    }

    VMenu(std::initializer_list<Wrapper> kids)
        : Menu(false, kids)
    {
    }
};

class Flyout : public BuilderBase<LayoutFlyout>  {
private:
    std::vector<Builder> children;
public:
    Flyout(LayoutConfig<LayoutFlyout> config, std::initializer_list<Wrapper> kids) : BuilderBase{config} {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    Flyout(std::initializer_list<Wrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    operator Builder() const override;
};

class Expander : public BuilderBase<LayoutExpander>  {
private:
    std::vector<Builder> children;
public:
    Expander(LayoutConfig<LayoutExpander> config, std::initializer_list<Wrapper> kids) : BuilderBase{config} {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    Expander(std::initializer_list<Wrapper> kids) {
        for(auto& c : kids) {
            children.push_back(c);
        }
    }
    operator Builder() const override;
};

// DSL helpers for labeled menu items and tabs (prefer over long ItemWrapper/TabWrapper types).
inline Menu::ItemWrapper item(std::string label, Wrapper content)
{
    return Menu::ItemWrapper{std::move(label), content};
}

inline Menu::ItemWrapper item(std::string label, mssm::Color color)
{
    return Menu::ItemWrapper{std::move(label), color};
}

inline Tabs::TabWrapper tab(std::string label, Wrapper content)
{
    return Tabs::TabWrapper{std::move(label), content};
}

} // namespace LayoutHelper

#endif // LAYOUTHELPER_H
