#include "gpulastingbackend.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <utility>

namespace mssm {

namespace {

int bytesPerPixel(TextureFormat format)
{
    return format == TextureFormat::Alpha ? 1 : 4;
}

} // namespace

GpuLastingBackend::GpuLastingBackend(std::unique_ptr<GpuCanvasBackend> backend)
    : backend{std::move(backend)}, canHaveEffects{this->backend->hasEffects()}
{
}

GpuCanvasBackend& GpuLastingBackend::connected() const
{
    if (!backend) {
        throw std::runtime_error("There is no connection to the GPU");
    }
    return *backend;
}

void GpuLastingBackend::measureDrawing()
{
    isMeasuring = true;
    if (backend) {
        backend->measureDrawing();
    }
}

void GpuLastingBackend::disconnect()
{
    if (backend) {
        nextIds = backend->nextIds();
        backend.reset();
    }
}

void GpuLastingBackend::reconnect(std::unique_ptr<GpuCanvasBackend> restored)
{
    disconnect();
    if (isMeasuring) {
        restored->measureDrawing();
    }

    for (const auto& [id, texture] : textures) {
        restored->setNextIds({.texture = id, .mesh = nextIds.mesh, .effect = nextIds.effect});
        restored->createTexture(texture.width, texture.height, texture.format, texture.filter);
        for (size_t copy = 0; copy < texture.copies.size(); copy++) {
            if (texture.copies[copy].empty()) {
                continue;
            }
            const CanvasRect all{0, 0, std::max(texture.width >> copy, 1), std::max(texture.height >> copy, 1)};
            const int        bytesPerRow = all.width * bytesPerPixel(texture.format);
            if (copy == 0) {
                restored->updateTexture(id, all, texture.copies[copy].data(), bytesPerRow);
            }
            else {
                restored->updateSmallerCopy(id, static_cast<int>(copy), all, texture.copies[copy].data(), bytesPerRow);
            }
        }
    }

    std::map<const void*, MeshId> withVertices; // the first mesh that has them
    for (const auto& [id, mesh] : meshes) {
        restored->setNextIds({.texture = nextIds.texture, .mesh = id, .effect = nextIds.effect});
        const void* vertices = mesh.vertices ? static_cast<const void*>(mesh.vertices.get()) : mesh.skinnedVertices.get();
        if (auto [first, isNew] = withVertices.emplace(vertices, id); !isNew) {
            restored->createSimplerMesh(first->second, mesh.indices);
        }
        else if (mesh.vertices) {
            restored->createMesh(*mesh.vertices, mesh.indices);
        }
        else {
            restored->createMesh(*mesh.skinnedVertices, mesh.indices);
        }
        if (!mesh.nextShape.empty()) {
            restored->setNextShape(id, mesh.nextShape);
        }
    }

    for (const auto& [id, effect] : effects) {
        restored->setNextIds({.texture = nextIds.texture, .mesh = nextIds.mesh, .effect = id});
        restored->createEffect(effect.code, effect.name, effect.blend);
    }

    restored->setNextIds(nextIds);
    backend = std::move(restored);
}

TextureId GpuLastingBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    TextureId id = connected().createTexture(width, height, format, filter);
    textures.emplace(id, Texture{width, height, format, filter, {}});
    return id;
}

void GpuLastingBackend::updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    updateSmallerCopy(texture, 0, rect, pixels, bytesPerRow);
}

void GpuLastingBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    if (copy == 0) {
        connected().updateTexture(id, rect, pixels, bytesPerRow);
    }
    else {
        connected().updateSmallerCopy(id, copy, rect, pixels, bytesPerRow);
    }

    auto&        texture = textures.at(id);
    const size_t pixelSize = bytesPerPixel(texture.format);
    const size_t width = std::max(texture.width >> copy, 1);
    const size_t height = std::max(texture.height >> copy, 1);
    if (texture.copies.size() <= static_cast<size_t>(copy)) {
        texture.copies.resize(copy + 1);
    }
    auto& kept = texture.copies[copy];
    kept.resize(width * height * pixelSize); // only the first time
    for (int row = 0; row < rect.height; row++) {
        std::memcpy(kept.data() + ((rect.y + row) * width + rect.x) * pixelSize,
                    static_cast<const uint8_t*>(pixels) + static_cast<size_t>(row) * bytesPerRow,
                    rect.width * pixelSize);
    }
}

void GpuLastingBackend::destroyTexture(TextureId texture)
{
    textures.erase(texture);
    if (backend) {
        backend->destroyTexture(texture);
    }
}

MeshId GpuLastingBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    MeshId id = connected().createMesh(vertices, indices);
    meshes.emplace(id, Mesh{std::make_shared<const std::vector<Vertex3dUV>>(vertices), nullptr, indices, {}});
    return id;
}

MeshId GpuLastingBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    MeshId id = connected().createMesh(vertices, indices);
    meshes.emplace(id, Mesh{nullptr, std::make_shared<const std::vector<SkinnedVertex>>(vertices), indices, {}});
    return id;
}

MeshId GpuLastingBackend::createSimplerMesh(MeshId mesh, const std::vector<uint32_t>& indices)
{
    MeshId      id = connected().createSimplerMesh(mesh, indices);
    const auto& original = meshes.at(mesh);
    meshes.emplace(id, Mesh{original.vertices, original.skinnedVertices, indices, {}});
    return id;
}

void GpuLastingBackend::setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices)
{
    connected().setNextShape(mesh, vertices);
    meshes.at(mesh).nextShape = vertices;
}

void GpuLastingBackend::destroyMesh(MeshId mesh)
{
    meshes.erase(mesh);
    if (backend) {
        backend->destroyMesh(mesh);
    }
}

CanvasEffect GpuLastingBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    CanvasEffect effect = connected().createEffect(code, name, blend);
    effects.emplace(effect.id, Effect{code, name, blend});
    return effect;
}

void GpuLastingBackend::destroyEffect(EffectId effect)
{
    effects.erase(effect);
    if (backend) {
        backend->destroyEffect(effect);
    }
}

void connectAgain(const std::function<bool(bool isLate)>& connect, const std::function<void()>& disconnect)
{
    using namespace std::chrono_literals;

    const auto start = std::chrono::steady_clock::now();
    while (true) {
        const auto waited = std::chrono::steady_clock::now() - start;
        try {
            if (connect(waited > 5s)) {
                return;
            }
        }
        catch (const std::runtime_error&) {
            if (waited > 30s) {
                throw;
            }
        }
        disconnect();
        std::this_thread::sleep_for(250ms);
    }
}

} // namespace mssm
