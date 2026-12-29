#ifndef EFFECT_H
#define EFFECT_H

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "image.h"

namespace mssm {

class Canvas2d;

// What an effect does with what's already drawn
enum class EffectBlend {
    over, // its colors go on top, as opaque as their alpha says, like those of an image
    light // makes it darker or brighter. 0 is black, 1 changes nothing, and 2 is twice as bright. Alpha doesn't matter.
};

constexpr int MaxEffectImages = 8;
constexpr int MaxEffectNumbers = 256;

class EffectInternal
{
public:
    virtual ~EffectInternal() = default;
    virtual uint32_t effectIndex() const = 0;
    virtual int      numImages() const = 0; // how many the shader needs
};

// The numbers for an effect's shader: {0.5f, 2.0f}, a vector<float>, or a struct of floats that is
// laid out like the one in the shader. In WGSL, a vec2f starts at a multiple of 8 bytes, and a vec3f
// or vec4f at a multiple of 16. The shader gets 0 for numbers that are missing at the end.
//
// It doesn't copy them, so only use it as a parameter.
class EffectNumbers
{
    std::span<const std::byte> data;

public:
    EffectNumbers() = default;
    EffectNumbers(std::span<const float> numbers) : data{std::as_bytes(numbers)} {}
    EffectNumbers(const std::vector<float>& numbers) : EffectNumbers{std::span<const float>{numbers}} {}
    EffectNumbers(std::initializer_list<float> numbers) : EffectNumbers{std::span<const float>{numbers.begin(), numbers.size()}} {}

    template <typename T>
        requires(std::is_class_v<T> && std::is_trivially_copyable_v<T> && sizeof(T) % sizeof(float) == 0 && alignof(T) >= alignof(float))
    EffectNumbers(const T& numbers) : data{std::as_bytes(std::span<const T>{&numbers, 1})}
    {
    }

    std::span<const std::byte> bytes() const { return data; }
};

// A small shader that a program draws rectangles with, using Canvas2d::effect. Only some graphics back
// ends have them, so check g.hasEffects() first. For WebGPU, the shader is in WGSL, and needs this function:
//
//   // uv goes from 0, 0 at the rectangle's top left to 1, 1 at its bottom right
//   fn effect(uv: vec2f) -> vec4f { ... }
//
// It returns the pixel's color, from 0 to 1. It can use these, and give them any names:
//
//   @group(0) @binding(0) var smoothSampler: sampler;       // blends between pixels, and doesn't repeat
//   @group(0) @binding(1) var first: texture_2d<f32>;       // the images in the order that the program
//   @group(0) @binding(2) var second: texture_2d<f32>;      // lists them, up to MaxEffectImages
//   @group(1) @binding(0) var<uniform> settings: Settings;  // the numbers, up to MaxEffectNumbers
//
// A mistake in the shader throws a std::runtime_error that says which line it's in.
//
// Copies share the effect. It is freed after the last copy is gone, or together with the window.
class Effect
{
    std::shared_ptr<EffectInternal> effect;

    Effect() = default;

public:
    // Loads a file from the assets
    Effect(Canvas2d& g, const std::string& filename, EffectBlend blend = EffectBlend::over);

    static Effect fromText(Canvas2d& g, const std::string& code, EffectBlend blend = EffectBlend::over);

    const std::shared_ptr<EffectInternal>& internal() const { return effect; }
};

} // namespace mssm

#endif // EFFECT_H
