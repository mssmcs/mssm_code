#ifndef LAYOUTLABEL_H
#define LAYOUTLABEL_H

#include "layoutcore.h"

#include <optional>

class LayoutLabel : public LayoutBase {
    std::string text;
    std::function<std::string()> textSource;
    const std::string& currentText();
    std::function<std::string()> valueSource;
    std::optional<int> fontSize;
    FontInfo font() const;
    HAlign hAlign;
    VAlign vAlign;
    Padding padding{4};
    bool muted{false};
    bool heading{false};
public:
    mssm::Color borderColor{mssm::TRANS};
    mssm::Color backgroundColor{mssm::TRANS};
    std::optional<mssm::Color> textColor{}; // the theme's if this is empty
public:
    LayoutLabel(Private privateTag, LayoutContext* context, std::string text, std::optional<int> fontSize);
    virtual ~LayoutLabel();
    static std::shared_ptr<LayoutLabel> make(LayoutContext* context, std::string text, std::optional<int> fontSize = {}) { return std::make_shared<LayoutLabel>(Private{}, context, text, fontSize); }
    void setText(std::string newText);
    void setTextSource(std::function<std::string()> source) { textSource = std::move(source); } // asked for the text whenever it is needed
    // Shown on the right, with the text as its name on the left. Also asked for whenever it is needed.
    void setValueSource(std::function<std::string()> source) { valueSource = std::move(source); }
    void setHAlign(HAlign align) { hAlign = align; }
    void setMuted(bool muted) { this->muted = muted; } // for the name of something else
    void setHeading(bool heading) { this->heading = heading; } // with the theme's heading font
    void setPadding(Padding pad) { padding = pad; }
    std::string getTypeStr() const override { return "Label"; }
    void draw(const PropertyBag& parentProps, mssm::Canvas2d& g) override;
    SizeBound2d getBound(const PropertyBag& parentProps) override;
    void resize(const PropertyBag& parentProps, const RectI& rect) override;
    void foreachChildImpl(std::function<void(LayoutBase*)> f, ForeachContext context, bool includeOverlay, bool includeCollapsed) override;
};

#endif // LAYOUTLABEL_H
