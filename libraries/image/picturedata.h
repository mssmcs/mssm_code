#ifndef PICTUREDATA_H
#define PICTUREDATA_H

#include "brightpixel.h"
#include "color.h"

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

namespace mssm {

class ImageInternal;

// The pixels of a picture that isn't on the graphics card
struct PictureData {
    struct FreePixels {
        void operator()(Color* pixels) const { std::free(pixels); }
    };

    int  width{0};
    int  height{0};
    bool isOpaque{false}; // whether no pixel is see-through
    std::unique_ptr<Color[], FreePixels> pixels; // row by row. They have to come from malloc.

    // For a picture that can be brighter than white, instead of pixels. The first is the whole picture, and
    // each next one is half as wide and high, down to a single pixel. Graphics cards can't make
    // these smaller copies themselves.
    struct BrightCopy {
        int width{0};
        int height{0};
        std::vector<BrightPixel> pixels;
    };
    std::vector<BrightCopy> brightCopies;
};

// Sends a picture to the graphics card, one piece at a time
class PictureSender
{
    PictureData                    picture;
    std::shared_ptr<ImageInternal> image;
    size_t                         numCopiesSent{0}; // of the brightCopies
    int                            numRowsSent{0};
public:
    // The image needs the picture's size, and gets its pixels
    PictureSender(PictureData picture, std::shared_ptr<ImageInternal> image);

    // Subtracts what it sends, until bytesLeft isn't positive or the whole picture is sent.
    // Returns whether the whole picture is sent.
    bool send(int64_t& bytesLeft);
private:
    template <typename SEND>
    bool sendRows(int width, int height, int64_t& bytesLeft, SEND sendPiece);
};

} // namespace mssm

#endif // PICTUREDATA_H
