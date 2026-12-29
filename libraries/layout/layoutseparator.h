#ifndef LAYOUTSEPARATOR_H
#define LAYOUTSEPARATOR_H

#include "layoutcore.h"

// A line between other widgets. It goes across a vertical stack, and down a horizontal one.
class LayoutSeparator : public LayoutBase {
public:
    LayoutSeparator(Private privateTag, LayoutContext* context) : LayoutBase{context} {}
    static std::shared_ptr<LayoutSeparator> make(LayoutContext* context) { return std::make_shared<LayoutSeparator>(Private{}, context); }
    std::string getTypeStr() const override { return "Separator"; }
    void draw(const PropertyBag& parentProps, mssm::Canvas2d& g) override;
    SizeBound2d getBound(const PropertyBag& parentProps) override;
    void resize(const PropertyBag& parentProps, const RectI& rect) override;
    void foreachChildImpl(std::function<void(LayoutBase*)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed) override;
};

#endif // LAYOUTSEPARATOR_H
