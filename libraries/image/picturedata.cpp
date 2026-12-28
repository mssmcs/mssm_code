#include "picturedata.h"

#include "image.h"

#include <algorithm>
#include <utility>

namespace mssm {

PictureSender::PictureSender(PictureData picture, std::shared_ptr<ImageInternal> image)
    : picture{std::move(picture)}, image{std::move(image)}
{
}

bool PictureSender::send(int64_t& bytesLeft)
{
    const int64_t bytesPerRow = picture.width * static_cast<int64_t>(sizeof(Color));
    const int     rowsLeft = picture.height - numRowsSent;
    if (bytesLeft > 0 && rowsLeft > 0) {
        // The last row can be more than what's left, so that there's no second piece for a few bytes
        auto numRows = static_cast<int>(std::min<int64_t>((bytesLeft - 1) / bytesPerRow + 1, rowsLeft));
        image->fillRows(numRowsSent, numRows, picture.pixels.get() + static_cast<size_t>(numRowsSent) * picture.width);
        numRowsSent += numRows;
        bytesLeft -= numRows * bytesPerRow;
    }
    if (numRowsSent < picture.height) {
        return false;
    }
    picture.pixels.reset();
    return true;
}

} // namespace mssm
