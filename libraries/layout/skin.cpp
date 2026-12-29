#include "skin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>

using namespace mssm;

struct Skin::Pictures
{
    Image normal;
    Image hovered; // lighter
    Image pressed; // darker
};

struct Skin::Source
{
    ImageLoader& g;
    Image file;
    int cornerSize;
    int pixelSize;
    std::map<int, std::shared_ptr<const Pictures>> pictures; // for each pixel size that was used

    std::shared_ptr<const Pictures> withPixelSize(int size);
};

namespace {

// Each pixel becomes a square, so that the skin can be drawn at the size that the image has. Then
// no pixel gets part of its color from a neighbor that belongs to another part of the skin.
Image enlarged(ImageLoader& g, Image& file, int pixelSize, Color towards, double amount)
{
    Image result(g, file.width() * pixelSize, file.height() * pixelSize, TRANSPARENT, true);
    auto mix = [amount](int from, int to) { return static_cast<int>(from + (to - from) * amount + 0.5); };
    for (int y = 0; y < result.height(); y++) {
        for (int x = 0; x < result.width(); x++) {
            const Color c = file.getPixel(x / pixelSize, y / pixelSize);
            result.setPixel(x, y, Color{mix(c.r, towards.r), mix(c.g, towards.g), mix(c.b, towards.b), static_cast<int>(c.a)});
        }
    }
    result.updatePixels();
    return result;
}

struct Piece
{
    int target; // where it is drawn
    int source; // where it is in the image
    int size;
};

// Both corners, and as many copies of what is between them as it takes
std::vector<Piece> split(int targetSize, int sourceSize, int corner)
{
    const int first = std::min(corner, targetSize / 2);
    const int last = std::min(corner, targetSize - first);
    std::vector<Piece> pieces;
    if (first > 0) {
        pieces.push_back({0, 0, first});
    }
    const int repeated = sourceSize - 2 * corner;
    const int end = targetSize - last;
    for (int pos = first; pos < end; pos += repeated) {
        pieces.push_back({pos, corner, std::min(repeated, end - pos)});
    }
    if (last > 0) {
        pieces.push_back({end, sourceSize - last, last});
    }
    return pieces;
}

} // namespace

Skin::Skin(ImageLoader& g, const std::string& file, int cornerSize, int pixelSize)
    : source{std::make_shared<Source>(Source{g, Image(g, file, true, ImageStyle::pixelArt), cornerSize, pixelSize, {}})}
    , corner{cornerSize * pixelSize}
{
    Image& image = source->file;
    if (cornerSize < 0 || pixelSize < 1) {
        throw std::invalid_argument("The skin " + file + " can't have a negative corner size, or pixels smaller than 1");
    }
    if (2 * cornerSize >= std::min(image.width(), image.height())) {
        throw std::invalid_argument("The corners of the skin " + file + " are " + std::to_string(cornerSize)
                                    + " pixels, which leaves nothing between them, because the picture is "
                                    + std::to_string(image.width()) + " x " + std::to_string(image.height()));
    }
    pictures = source->withPixelSize(pixelSize);
}

std::shared_ptr<const Skin::Pictures> Skin::Source::withPixelSize(int size)
{
    auto& result = pictures[size];
    if (!result) {
        result = std::make_shared<Pictures>(Pictures{enlarged(g, file, size, WHITE, 0),
                                                     enlarged(g, file, size, WHITE, 0.12),
                                                     enlarged(g, file, size, BLACK, 0.2)});
    }
    return result;
}

Skin Skin::scaled(double scale) const
{
    Skin skin = *this;
    if (source) {
        const int pixelSize = std::max(1, static_cast<int>(std::lround(source->pixelSize * scale)));
        skin.pictures = source->withPixelSize(pixelSize);
        skin.corner = source->cornerSize * pixelSize;
    }
    return skin;
}

void Skin::draw(Canvas2d& g, Vec2d topLeft, int width, int height, Look look) const
{
    if (!pictures || width <= 0 || height <= 0) {
        return;
    }
    const Image& image = look == Look::hovered ? pictures->hovered : look == Look::pressed ? pictures->pressed : pictures->normal;
    const auto columns = split(width, image.width(), corner);
    for (const Piece& row : split(height, image.height(), corner)) {
        for (const Piece& column : columns) {
            g.image(topLeft + Vec2d(column.target, row.target), column.size, row.size, image,
                    Vec2d(column.source, row.source), column.size, row.size);
        }
    }
}
