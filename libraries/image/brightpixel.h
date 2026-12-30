#ifndef BRIGHTPIXEL_H
#define BRIGHTPIXEL_H

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace mssm {

// A color that can be brighter than white, in 4 bytes: 1 is a Color's 255, and the most is 65408.
// Red, green and blue have 9 bits each, and share an exponent of 5 bits. Graphics cards can read it
// (E5B9G9R9 in Vulkan, and RGB9E5 in WebGPU), but not draw to it.
using BrightPixel = uint32_t;

constexpr float MaxBright = 65408;

inline BrightPixel toBrightPixel(float r, float g, float b)
{
    auto limit = [](float value) { return value > 0 ? std::min(value, MaxBright) : 0; }; // NaN is 0 too
    r = limit(r);
    g = limit(g);
    b = limit(b);

    // The brightest part has to be less than 2 to the power of the exponent. This is faster than
    // std::frexp and std::ldexp, and a sky has millions of pixels.
    auto powerOf2 = [](int exponent) { return std::bit_cast<float>(static_cast<uint32_t>(exponent + 127) << 23); };
    float brightest = std::max({r, g, b});
    int   exponent = std::max(static_cast<int>(std::bit_cast<uint32_t>(brightest) >> 23) - 126, -15);
    float scale = powerOf2(9 - exponent);
    if (brightest * scale >= 511.5f) { // it would be rounded up to 512
        exponent++;
        scale /= 2;
    }
    auto bits = [scale](float value) { return static_cast<uint32_t>(value * scale + 0.5f); };
    return bits(r) | bits(g) << 9 | bits(b) << 18 | static_cast<uint32_t>(exponent + 15) << 27;
}

inline std::array<float, 3> fromBrightPixel(BrightPixel pixel)
{
    int  exponent = static_cast<int>(pixel >> 27) - 15 - 9;
    auto part = [&](int firstBit) { return std::ldexp(static_cast<float>(pixel >> firstBit & 511), exponent); };
    return {part(0), part(9), part(18)};
}

} // namespace mssm

#endif // BRIGHTPIXEL_H
