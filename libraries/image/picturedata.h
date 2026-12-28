#ifndef PICTUREDATA_H
#define PICTUREDATA_H

#include "color.h"

#include <cstdint>
#include <cstdlib>
#include <memory>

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
};

// Sends a picture to the graphics card, one piece at a time
class PictureSender
{
    PictureData                    picture;
    std::shared_ptr<ImageInternal> image;
    int                            numRowsSent{0};
public:
    // The image needs the picture's size, and gets its pixels
    PictureSender(PictureData picture, std::shared_ptr<ImageInternal> image);

    // Subtracts what it sends, until bytesLeft isn't positive or the whole picture is sent.
    // Returns whether the whole picture is sent.
    bool send(int64_t& bytesLeft);
};

} // namespace mssm

#endif // PICTUREDATA_H
