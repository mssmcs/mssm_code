#ifndef TESTLOADER_H
#define TESTLOADER_H

#include "canvasimageloader.h"
#include "canvasmeshloader.h"

// Makes images and meshes, like Graphics3d does, but without a window
class TestLoader : public mssm::ImageLoader, public MeshLoader
{
    mssm::CanvasImageLoader images;
    mssm::CanvasMeshLoader  meshes;
    using ImagePtr = std::shared_ptr<mssm::ImageInternal>;
    using MeshPtr = std::shared_ptr<StaticMeshInternal>;
public:
    explicit TestLoader(mssm::CanvasBackend& backend) : images{backend}, meshes{backend} {}

    ImagePtr loadImg(std::string file, bool cachePixels, mssm::ImageStyle style) override { return images.loadImg(file, cachePixels, style); }
    ImagePtr createImg(int w, int h, mssm::Color c, bool cachePixels) override { return images.createImg(w, h, c, cachePixels); }
    ImagePtr initImg(int w, int h, mssm::Color* pixels, bool cachePixels) override { return images.initImg(w, h, pixels, cachePixels); }
    void saveImg(ImagePtr img, std::string file) override { images.saveImg(img, file); }

    std::shared_ptr<mssm::BackgroundLoader> background() override { return images.background(); }
    ImagePtr createEmptyImg(int w, int h, bool isOpaque, bool cachePixels, mssm::ImageStyle style) override { return images.createEmptyImg(w, h, isOpaque, cachePixels, style); }
    mssm::Loading<mssm::Image> startLoadingImg(const mssm::Image& image, std::string file, bool cachePixels, mssm::ImageStyle style) override { return images.startLoadingImg(image, file, cachePixels, style); }

    MeshPtr createMesh(const TriangularMesh<Vertex3dUV>& triangles) override { return meshes.createMesh(triangles); }
    MeshPtr createMesh(const TriangularMesh<Vertex3dUV>& triangles, const mssm::Image& texture, const mssm::SurfaceMaps& maps) override { return meshes.createMesh(triangles, texture, maps); }
    MeshPtr createMesh(const TriangularMesh<SkinnedVertex>& triangles, const mssm::Image& texture, const mssm::SurfaceMaps& maps) override { return meshes.createMesh(triangles, texture, maps); }
    void finishSimplifying() { meshes.finishSimplifying(); }
    MeshPtr loadMesh(const std::string& file) override { return meshes.loadMesh(file); }
};

#endif // TESTLOADER_H
