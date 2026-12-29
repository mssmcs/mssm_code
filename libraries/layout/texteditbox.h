#ifndef TEXTEDITBOX_H
#define TEXTEDITBOX_H

#include "texteditline.h"
#include "textgeometry.h"
#include "vec2d.h"
#include "recti.h"
#include "canvas2d.h"
#include "theme.h"

class TextEditBox : public TextEditLine
{
    TextGeometry tg;
    HAlign hAlign = HAlign::left;
    VAlign vAlign = VAlign::top;
    double scale{1};
    int paddingX() const { return mssm::scaledSize(8, scale); } // between the border and the text
    int paddingY() const { return mssm::scaledSize(5, scale); }
    RectI rect;
    RectI textRect() const;
    int textOffset{0}; // allow shifting text to keep cursor inside rect
    int selectionAnchor{0}; // click position; cursorPos tracks the active end while dragging
    FontInfo sizeAndFace;

    Vec2d textDrawOrigin() const;
    void syncTextGeometry();
    void adjustTextOffsetForCursor();
public:
    TextEditBox(TextMetrics& metrics, const FontInfo &sizeAndFace, std::string text = "");
    void draw(mssm::Canvas2d &g, const mssm::Theme& theme, bool hasFocus);
    bool onClick(Vec2d pos);
    void onDrag(Vec2d pos);
    void setRect(const RectI& location) { rect = location; }
    int boxHeight() const { return tg.textExtents().fontHeight + 2 * paddingY(); }
    void setFont(const FontInfo& font);
    void setScale(double newScale); // of what is around the text
};


#endif // TEXTEDITBOX_H
