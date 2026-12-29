#include "widgets.h"

#include "layoutadapter.h"
#include "rectdraw.h"

using namespace mssm;

// Fills the window, and puts its child in a corner with a background behind it
class Widgets::Panel : public LayoutAdapter
{
    static constexpr int gap = 10;       // between the panel and the edge of the window
    static constexpr int minWidth = 200; // so the panel doesn't change size with every number

    Corner corner;
    RectI background;
public:
    Panel(Private privateTag, LayoutContext* context, Corner corner, LayoutPtr child)
        : LayoutAdapter{privateTag, context, child}, corner{corner}
    {
    }
    static std::shared_ptr<Panel> make(LayoutContext* context, Corner corner, LayoutPtr child)
    {
        return std::make_shared<Panel>(Private{}, context, corner, child);
    }

    std::string getTypeStr() const override { return "Panel"; }

    bool contains(Vec2d pos) const { return background.within(pos); }

    void resize(const PropertyBag& parentProps, const RectI& rect) override
    {
        setRect(rect);
        const int gap = scaled(Panel::gap);
        const int padding = context->getTheme().panelInset();
        const auto bound = child->getBound(parentProps);
        const int w = std::min(std::max(bound.xBound.minSize + 2 * padding, scaled(minWidth)), std::max(0, rect.width - 2 * gap));
        const int h = std::min(bound.yBound.minSize + 2 * padding, std::max(0, rect.height - 2 * gap));
        const bool left = corner == Corner::topLeft || corner == Corner::bottomLeft;
        const bool top = corner == Corner::topLeft || corner == Corner::topRight;
        const int x = left ? rect.pos.x + gap : rect.pos.x + rect.width - gap - w;
        const int y = top ? rect.pos.y + gap : rect.pos.y + rect.height - gap - h;
        background = RectI{{x, y}, w, h};
        child->resize(parentProps, shrunk(background, Padding{padding}));
    }

    void draw(const PropertyBag& parentProps, Canvas2d& g) override
    {
        const Theme& theme = context->getTheme();
        if (theme.panelSkin) {
            drawSkin(g, background, theme.panelSkin);
        }
        else {
            drawRoundedRect(g, background, 0, theme.corners, theme.border, theme.background);
        }
        child->draw(parentProps, g);
    }
};

Widgets::Widgets(CoreWindow& window, Canvas2d& canvas, Corner corner, const Theme& theme, LayoutHelper::Builder widgets)
    : window{window}
    , canvas{canvas}
    , context{window, canvas, theme.fontInfo()}
    , panel{Panel::make(&context, corner, widgets(&context))}
    , manager{&context, panel}
{
    context.setTheme(theme);
    manager.showStatsOnAlt = false; // a game may use Alt
}

Widgets::~Widgets() = default;

void Widgets::setTheme(const Theme& theme)
{
    context.setTheme(theme);
    context.setDefaultFont(context.getTheme().fontInfo());
}

void Widgets::setScale(double newScale)
{
    applyScale(newScale * window.settings().uiSize); // throws if it isn't more than 0
    scale = newScale;
}

void Widgets::applyScale(double newScale)
{
    if (newScale != context.getScale()) {
        context.setScale(newScale);
        context.setDefaultFont(context.getTheme().fontInfo());
    }
}

void Widgets::draw()
{
    if (prepareCanvas) {
        prepareCanvas();
    }
    if (window.getMousePressed() != MouseButton::None) {
        context.setKeyboardFocus({}); // a text box takes it back if the click was on it
    }
    applyScale(scale * window.settings().uiSize);
    context.setNeedsResize(); // the program may have changed a variable that is shown
    manager.draw(window, canvas);
}

bool Widgets::usesMouse() const
{
    for (MouseButton button : {MouseButton{MouseButton::Left}, MouseButton{MouseButton::Middle}, MouseButton{MouseButton::Right}}) {
        if (window.isMousePressed(button) || window.onMouseRelease(button)) {
            return panel->contains(window.mouseDragStart<Vec2d>(button));
        }
    }
    return panel->contains(window.mousePos<Vec2d>());
}
