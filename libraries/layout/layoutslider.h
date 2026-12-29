#ifndef LAYOUTSLIDER_H
#define LAYOUTSLIDER_H

#include "layoutcore.h"

class LayoutSlider : public LayoutBase {
    RectI handle;
    bool isHorizontal{false};
    bool hovering = false;
public:
    int handleSize() const { return scaled(16); } // pixels
    int trackSize() const { return scaled(6); }   // how thick the line is that the handle is on
    // int sliderLength{}   // width of control for now
    
    // next three values describe the current and range of possible values
    double value{0};
    double minValue{0};
    double maxValue{100};
    
    double wheelStep{0.1};  // fraction of range to move on mouse wheel
    double clickStep{0.1};  // fraction of range to move on click
private:
    std::function<double()> getVariable;
    std::function<void(double)> setVariable;
    void readVariable();
    void changeValue(double newValue);

    // used during drag operation
    double dragStartValue{};
    double dragLength{1}; // of the whole range. It stays the same if the slider changes its own size.
public:
    LayoutSlider(Private privateTag, LayoutContext* context, bool isHorizontal, double minValue, double maxValue, double value);
    static std::shared_ptr<LayoutSlider> make(LayoutContext* context, bool isHorizontal, double minValue, double maxValue, double value) { return std::make_shared<LayoutSlider>(Private{}, context, isHorizontal, minValue, maxValue, value); }
    std::string getTypeStr() const override { return "Slider"; }
    EvtRes onMouse(const PropertyBag& parentProps, MouseEventReason reason, const MouseEvt &evt) override;
    void draw(const PropertyBag& parentProps, mssm::Canvas2d& g) override;
    SizeBound2d getBound(const PropertyBag& parentProps) override;
    void resize(const PropertyBag& parentProps, const RectI& rect) override;
    void foreachChildImpl(std::function<void(LayoutBase*)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed) override;
    // Ties the value to a variable. The variable can round what it is given.
    void bind(std::function<double()> get, std::function<void(double)> set);
    void stepValue(int count);
    void applyWheel(int count);
    double posMax() const { return isHorizontal ? (thisRect().width-handleSize()) : (thisRect().height-handleSize()); }
    constexpr double tFromValue(double value) const { return std::clamp((value - minValue)/(maxValue - minValue), 0., 1.); }
    double tFromPos(double pos) const { return std::clamp(pos/posMax(), 0., 1.); }
    double posFromT(double t) const { return std::clamp(posMax()*t, 0., posMax()); }
    double posFromValue(double value) const { return posFromT(tFromValue(value)); }
    constexpr double valueFromT(double t) const { return minValue + (maxValue-minValue)*t; }
    double valueFromPos(double pos) const { return valueFromT(tFromPos(pos)); }
    RectI calcHandleRect(int handlePos) const {
        if (isHorizontal) {
            return {pos.x+handlePos, pos.y+(height-handleSize())/2, handleSize(), handleSize()};
        }
        return {pos.x+(width-handleSize())/2, pos.y+handlePos, handleSize(), handleSize()};
    }
};

#endif // LAYOUTSLIDER_H
