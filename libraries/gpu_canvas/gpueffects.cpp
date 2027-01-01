#include "gpueffects.h"

#include <algorithm>
#include <cstddef>
#include <regex>
#include <stdexcept>
#include <utility>

#include "gpushaders.h"

namespace mssm {

namespace {

// Each comment becomes a space
std::string withoutComments(const std::string& code)
{
    std::string result;
    for (size_t i = 0; i < code.size();) {
        if (code.compare(i, 2, "//") == 0) {
            i = std::min(code.find('\n', i), code.size());
            result += ' ';
        }
        else if (code.compare(i, 2, "/*") == 0) {
            int depth = 0; // these can be inside of each other
            do {
                bool starts = code.compare(i, 2, "/*") == 0;
                bool ends = code.compare(i, 2, "*/") == 0;
                depth += (starts ? 1 : 0) - (ends ? 1 : 0);
                i += starts || ends ? 2 : 1;
            } while (depth > 0 && i < code.size());
            result += ' ';
        }
        else {
            result += code[i++];
        }
    }
    return result;
}

// The highest binding of an image in an effect's code, which has no comments
int numImagesIn(const std::string& code)
{
    static const std::regex binding(R"(@group\s*\(\s*0[iu]?\s*\)\s*@binding\s*\(\s*(\d)[iu]?\s*\)|@binding\s*\(\s*(\d)[iu]?\s*\)\s*@group\s*\(\s*0[iu]?\s*\))");
    int highest = 0;
    for (std::sregex_iterator found(code.begin(), code.end(), binding), end; found != end; ++found) {
        highest = std::max(highest, std::stoi((*found)[1].matched ? (*found)[1].str() : (*found)[2].str()));
    }
    return highest;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

// Makes the message about a shader shorter, and plain enough for a command window
std::string shaderMistake(const std::string& name, std::string message)
{
    // It starts with the function that failed, and then "Shader '' parsing error: "
    if (size_t start = message.find("Shader "); start != std::string::npos) {
        message.erase(0, start);
        for (const std::string kind : {" parsing error: ", " validation error: "}) {
            if (size_t end = message.find(kind); end != std::string::npos && end < message.find('\n')) {
                message.erase(0, end + kind.size());
            }
        }
    }
    replaceAll(message, "\u250c\u2500 wgsl:", "--> line ");
    replaceAll(message, "\u250c\u2500 :", "--> line ");
    replaceAll(message, "\u250c\u2500", "-->");
    replaceAll(message, "\u2502", "|");
    message.erase(message.find_last_not_of(" \n") + 1);
    return "There is a mistake in the shader " + name + ": " + message;
}

} // namespace

GpuEffects::GpuEffects(GpuDevice& gpu, const GpuTextures& textures, const GpuCanvas2d& canvas2d)
    : gpu{gpu}, textures{textures}, canvas2d{canvas2d}
{
}

void GpuEffects::setNumSamples(int number)
{
    if (numSamples != number) {
        numSamples = number;
        for (auto& [id, effect] : effects) {
            effect.pipelines = {};
        }
    }
}

void GpuEffects::prepare()
{
    if (imagesLayout) {
        return;
    }
    using Kind = GpuBindKind::Kind;
    smoothSampler = gpu.createSampler(GpuSamplerKind::Smooth);

    std::array<GpuBindKind, 1 + MaxEffectImages> imageKinds{};
    imageKinds.fill({.kind = Kind::Texture});
    imageKinds[0].kind = Kind::Sampler;
    imagesLayout = gpu.createBindLayout(imageKinds);

    static_assert(sizeof(CanvasEffectNumbers) % GpuOffsetStep == 0);
    const GpuBindKind numbersKinds[] = {{.kind = Kind::UniformsWithOffset, .minBytes = sizeof(CanvasEffectNumbers)}};
    numbersLayout = gpu.createBindLayout(numbersKinds);
}

std::unique_ptr<GpuPipeline> GpuEffects::createPipeline(const Effect& effect, TargetKind kind) const
{
    using Type = GpuVertexValue::Type;
    const bool isLight = effect.blend == EffectBlend::light;
    GpuPipelineInfo info{
        .shader = effect.shader.get(),
        .vertexFunction = "mssm_vertexMain",
        .fragmentFunction = isLight ? "mssm_lightMain" : "mssm_overMain",
        .layouts = {imagesLayout.get(), numbersLayout.get(), &canvas2d.getFrameLayout()},
        .vertexBuffers = {{.vertexSize = sizeof(CanvasVertex),
                           .values = {{Type::Float2, offsetof(CanvasVertex, x)}, {Type::Float2, offsetof(CanvasVertex, u)}}}},
        .colors = {{.format = GpuFormat::Window, .blend = isLight ? GpuBlend::Light : GpuBlend::Over}},
        .numSamples = numSamples,
    };
    if (kind != TargetKind::OnlyColor) {
        info.depth = GpuDepthUse{}; // draws over everything before it, and doesn't hide anything after it
    }
    if (kind == TargetKind::WithBright) {
        info.colors.push_back({.format = GpuFormat::RGBA16F, .written = GpuColorTarget::Written::Nothing});
    }
    return gpu.createPipeline(info);
}

CanvasEffect GpuEffects::create(const std::string& code, const std::string& name, EffectBlend blend)
{
    prepare();

    // First the program's code alone, so what's wrong after that is how it fits together with ours
    const std::string plainCode = withoutComments(code);
    if (auto error = gpu.findMistake([&] { gpu.createShader({code.c_str()}); })) {
        throw std::runtime_error(shaderMistake(name, *error));
    }
    if (!std::regex_search(plainCode, std::regex(R"(\bfn\s+effect\s*\()"))) {
        throw std::runtime_error("The shader " + name + " needs a function that starts with\n    fn effect(uv: vec2f) -> vec4f");
    }

    Effect effect;
    effect.blend = blend;
    if (gpu.findMistake([&] { effect.shader = gpu.createShader({(code + shaders::effect).c_str()}); })) {
        throw std::runtime_error("In the shader " + name + ", effect has to take a vec2f and return a vec4f:\n    fn effect(uv: vec2f) -> vec4f");
    }

    constexpr TargetKind FirstKind = TargetKind::OnlyColor;
    auto& firstPipeline = effect.pipelines[static_cast<size_t>(FirstKind)];
    if (auto error = gpu.findMistake([&] { firstPipeline = createPipeline(effect, FirstKind); })) {
        if (error->find("pipeline layout") == std::string::npos) {
            throw std::runtime_error("The graphics card's driver can't use the shader " + name + ". It says:\n" + *error);
        }
        throw std::runtime_error("The shader " + name + " uses something that an effect doesn't have. It can have\n"
                                 "    @group(0) @binding(0)  a sampler\n"
                                 "    @group(0) @binding(1)  to (" + std::to_string(MaxEffectImages) + "): the images, each a texture_2d<f32>\n"
                                 "    @group(1) @binding(0)  a var<uniform> with up to " + std::to_string(MaxEffectNumbers) + " numbers\n"
                                 "The message about it is:\n" + *error);
    }

    effects.emplace(nextId, std::move(effect));
    return {nextId++, numImagesIn(plainCode)};
}

const GpuBindings& GpuEffects::bindingsOf(const CanvasTextures& ids)
{
    auto& group = imageBindings[ids];
    group.isInUse = true;
    if (!group.bindings) {
        std::array<GpuBindValue, 1 + MaxEffectImages> values{};
        values[0].sampler = smoothSampler.get();
        for (size_t i = 0; i < MaxEffectImages; i++) {
            values[i + 1].texture = textures.orWhite(ids[i]).texture.get(); // the shader doesn't have the white ones
        }
        group.bindings = gpu.createBindings(*imagesLayout, values);
    }
    return *group.bindings;
}

void GpuEffects::upload(const CanvasFrame& frame)
{
    if (numbers.write(gpu, GpuBufferKind::Uniforms, frame.effectNumbers.data(), frame.effectNumbers.size() * sizeof(CanvasEffectNumbers))) {
        const GpuBindValue values[] = {{.buffer = &numbers.get()}};
        numbersBindings = gpu.createBindings(*numbersLayout, values);
    }
}

void GpuEffects::draw(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight)
{
    auto& effect = effects.at(draw.effect);
    auto& pipeline = effect.pipelines[static_cast<size_t>(kind)];
    if (!pipeline) {
        pipeline = createPipeline(effect, kind);
    }
    pass.setPipeline(*pipeline);
    pass.setBindings(0, bindingsOf(draw.textures));
    pass.setBindings(1, *numbersBindings, draw.effectNumbers * sizeof(CanvasEffectNumbers));
    pass.setBindings(2, canvas2d.getFrameBindings());
    pass.setClip(toPixels(draw.clip, frame, targetWidth, targetHeight));
    pass.setVertices(0, canvas2d.getVertices());
    pass.draw({draw.firstVertex, draw.vertexCount});
}

void GpuEffects::finishFrame()
{
    std::erase_if(imageBindings, [](auto& group) { return !std::exchange(group.second.isInUse, false); });
}

void GpuEffects::textureIsGone(TextureId texture)
{
    std::erase_if(imageBindings, [texture](auto& group) { return std::ranges::find(group.first, texture) != group.first.end(); });
}

} // namespace mssm
