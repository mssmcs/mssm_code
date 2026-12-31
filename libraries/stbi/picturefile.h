#ifndef PICTUREFILE_H
#define PICTUREFILE_H

#include "picturedata.h"

#include <cstddef>
#include <string>
#include <vector>

namespace mssm {

// These read and decode a PNG, JPEG or other picture. They throw an exception that says what is
// wrong if they can't. Several threads can do this at the same time.
PictureData readPictureFile(const std::string& path);
PictureData readPicture(const void* bytes, size_t numBytes); // of a file that's in memory

// The same, but a .hdr file keeps what is brighter than white, in PictureData::brightCopies. The
// colors up to white are the same as those of readPictureFile.
PictureData readBrightPictureFile(const std::string& path);

// How bright each pixel is, from 0 for black to 1 for white. A PNG file can have 16 bits for each
// pixel, and then this has much smaller steps than a PictureData.
struct GrayPicture {
    int                width{0};
    int                height{0};
    std::vector<float> values; // from left to right, and then down
};
GrayPicture readGrayPictureFile(const std::string& path);

} // namespace mssm

#endif // PICTUREFILE_H
