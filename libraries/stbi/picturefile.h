#ifndef PICTUREFILE_H
#define PICTUREFILE_H

#include "picturedata.h"

#include <cstddef>
#include <string>

namespace mssm {

// These read and decode a PNG, JPEG or other picture. They throw an exception that says what is
// wrong if they can't. Several threads can do this at the same time.
PictureData readPictureFile(const std::string& path);
PictureData readPicture(const void* bytes, size_t numBytes); // of a file that's in memory

// The same, but a .hdr file keeps what is brighter than white, in PictureData::brightCopies. The
// colors up to white are the same as those of readPictureFile.
PictureData readBrightPictureFile(const std::string& path);

} // namespace mssm

#endif // PICTUREFILE_H
