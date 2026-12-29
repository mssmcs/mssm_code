#ifndef SHAREDGRAPHICS_H
#define SHAREDGRAPHICS_H

#include <functional>
#include <memory>
#include <string>

#include "graphicsbase.h"
#include "paths.h"
#include "staticmesh.h"

namespace mssm {

// The parts of an app's Graphics object that are the same for every back end: drawing goes
// to the back end's canvas, and images go to its image loader.
//
// A back end derives its Graphics class from this and passes in the function that creates it.
// WINDOW is the back end's window, CANVAS is what it draws with (Canvas2d or Canvas3d), and
// WRAPPER is what the app gets to use of it (Canvas2dWrapper or Canvas3dWrapper).
template <typename WINDOW, typename CANVAS, typename WRAPPER>
class SharedGraphics : public GraphicsBase<WINDOW, CANVAS>, public WRAPPER, public ImageLoader
{
protected:
    using LoadBackend = std::function<GraphicsBackendBase<WINDOW, CANVAS>*(std::string title, int width, int height)>;

    ImageLoader* imageLoader;

    SharedGraphics(std::string title, int width, int height, LoadBackend loadBackend)
        : GraphicsBase<WINDOW, CANVAS>(title, width, height, loadBackend),
          WRAPPER(this->backend->getCanvas1()),
          imageLoader{this->backend->getImageLoader()}
    {
    }

    // ImageLoader interface
public:
    std::shared_ptr<ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) override
    {
        return imageLoader->loadImg(Paths::findAsset(filename), cachePixels, style);
    }
    std::shared_ptr<ImageInternal> createImg(int width, int height, Color c, bool cachePixels) override
    {
        return imageLoader->createImg(width, height, c, cachePixels);
    }
    std::shared_ptr<ImageInternal> initImg(int width, int height, Color* pixels, bool cachePixels) override
    {
        return imageLoader->initImg(width, height, pixels, cachePixels);
    }
    std::shared_ptr<ImageInternal> copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style) override
    {
        return imageLoader->copyImg(width, height, pixels, cachePixels, style);
    }
    void saveImg(std::shared_ptr<ImageInternal> img, std::string filename) override
    {
        imageLoader->saveImg(img, filename);
    }

    std::shared_ptr<BackgroundLoader> background() override { return imageLoader->background(); }
    std::shared_ptr<ImageInternal> createEmptyImg(int width, int height, bool isOpaque, bool cachePixels, ImageStyle style) override
    {
        return imageLoader->createEmptyImg(width, height, isOpaque, cachePixels, style);
    }
    Loading<Image> startLoadingImg(const Image& image, std::string filename, bool cachePixels, ImageStyle style) override
    {
        return imageLoader->startLoadingImg(image, Paths::findAsset(filename), cachePixels, style);
    }

    // Shows what was drawn, and starts the next frame. Returns false when the window closes.
    bool draw()
    {
        if (auto loader = background()) {
            loader->sendSome();
        }
        return GraphicsBase<WINDOW, CANVAS>::draw();
    }
};

// The same for a back end's Graphics3d, which also loads meshes
template <typename WINDOW, typename CANVAS, typename WRAPPER>
class SharedGraphics3d : public SharedGraphics<WINDOW, CANVAS, WRAPPER>, public MeshLoader
{
protected:
    using Shared = SharedGraphics<WINDOW, CANVAS, WRAPPER>;

    MeshLoader* meshLoader;

    SharedGraphics3d(std::string title, int width, int height, typename Shared::LoadBackend loadBackend)
        : Shared(title, width, height, loadBackend), meshLoader{this->backend->getMeshLoader()}
    {
    }

public:
    // MeshLoader interface
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh) override
    {
        return meshLoader->createMesh(triMesh);
    }
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture, const SurfaceMaps& maps) override
    {
        return meshLoader->createMesh(triMesh, texture, maps);
    }
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture, const SurfaceMaps& maps) override
    {
        return meshLoader->createMesh(triMesh, texture, maps);
    }
    std::shared_ptr<StaticMeshInternal> loadMesh(const std::string& filepath) override
    {
        return meshLoader->loadMesh(Paths::findAsset(filepath));
    }
};

} // namespace mssm

#endif // SHAREDGRAPHICS_H
