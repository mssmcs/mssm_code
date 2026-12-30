#include "picturedata.h"

#include "image.h"

#include <algorithm>
#include <utility>

namespace mssm {

PictureSender::PictureSender(PictureData picture, std::shared_ptr<ImageInternal> image)
    : picture{std::move(picture)}, image{std::move(image)}
{
}

// Both kinds of pixels have 4 bytes
template <typename SEND>
bool PictureSender::sendRows(int width, int height, int64_t& bytesLeft, SEND sendPiece)
{
    const int64_t bytesPerRow = width * static_cast<int64_t>(sizeof(Color));
    const int     rowsLeft = height - numRowsSent;
    if (bytesLeft > 0 && rowsLeft > 0) {
        // The last row can be more than what's left, so that there's no second piece for a few bytes
        auto numRows = static_cast<int>(std::min<int64_t>((bytesLeft - 1) / bytesPerRow + 1, rowsLeft));
        sendPiece(numRows, static_cast<size_t>(numRowsSent) * width);
        numRowsSent += numRows;
        bytesLeft -= numRows * bytesPerRow;
    }
    return numRowsSent >= height;
}

bool PictureSender::send(int64_t& bytesLeft)
{
    for (; numCopiesSent < picture.brightCopies.size(); numCopiesSent++) {
        auto& copy = picture.brightCopies[numCopiesSent];
        bool  isSent = sendRows(copy.width, copy.height, bytesLeft, [&](int numRows, size_t firstPixel) {
            image->fillBrightRows(static_cast<int>(numCopiesSent), numRowsSent, numRows, copy.pixels.data() + firstPixel);
        });
        if (!isSent) {
            return false;
        }
        copy.pixels = {};
        numRowsSent = 0;
    }
    if (picture.brightCopies.empty()) {
        bool isSent = sendRows(picture.width, picture.height, bytesLeft, [&](int numRows, size_t firstPixel) {
            image->fillRows(numRowsSent, numRows, picture.pixels.get() + firstPixel);
        });
        if (!isSent) {
            return false;
        }
    }
    picture.pixels.reset();
    return true;
}

} // namespace mssm
