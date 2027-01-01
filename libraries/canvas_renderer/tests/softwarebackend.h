#ifndef SOFTWAREBACKEND_H
#define SOFTWAREBACKEND_H

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "canvasbackend.h"

// A back end that draws to memory without a GPU, so tests can look at the pixels.
// It only remembers what there is to draw in 3D.
// It is simple and slow. It draws a pixel if the pixel's center is inside a triangle or ellipse.
class SoftwareBackend : public mssm::CanvasBackend
{
public:
    struct Texture {
        int width;
        int height;
        int bytesPerPixel;
        std::vector<unsigned char> pixels;
        mssm::TextureFilter filter; // only remembered. This draws every texture sharp.
        mssm::TextureFormat format;
        std::vector<std::vector<unsigned char>> smallerCopies; // only of bright ones
    };

    struct Mesh {
        std::vector<Vertex3dUV> vertices;
        std::vector<uint32_t> indices;
    };

    bool allowsCutOuts{false}; // it doesn't draw them, but remembers which draws are
    bool allowsLayers{false};  // also

    std::map<mssm::TextureId, Texture> textures;
    std::map<mssm::MeshId, Mesh> meshes;
    std::map<mssm::MeshId, std::vector<SkinnedVertex>> skinnedMeshes; // the vertices of those with bones
    mssm::CanvasFrame frame; // the last one drawn
    std::vector<mssm::Color> pixels;

    mssm::Color at(int x, int y) const { return pixels.at(y * frame.width + x); }

    // How many pixels aren't the background color
    int numDrawn() const
    {
        return static_cast<int>(std::count_if(pixels.begin(), pixels.end(), [this](auto& c) { return !(c == frame.background); }));
    }

    mssm::TextureId createTexture(int width, int height, mssm::TextureFormat format, mssm::TextureFilter filter) override
    {
        int bytesPerPixel = format == mssm::TextureFormat::Alpha ? 1 : 4;
        textures[nextId] = {width, height, bytesPerPixel, std::vector<unsigned char>(width * height * bytesPerPixel), filter, format, {}};
        return nextId++;
    }

    void updateTexture(mssm::TextureId id, const mssm::CanvasRect& rect, const void* data, int bytesPerRow) override
    {
        auto& texture = textures.at(id);
        for (int row = 0; row < rect.height; row++) {
            std::copy_n(static_cast<const unsigned char*>(data) + row * bytesPerRow, rect.width * texture.bytesPerPixel,
                        texture.pixels.begin() + ((rect.y + row) * texture.width + rect.x) * texture.bytesPerPixel);
        }
    }

    void updateSmallerCopy(mssm::TextureId id, int copy, const mssm::CanvasRect& rect, const void* data, int bytesPerRow) override
    {
        auto& copies = textures.at(id).smallerCopies;
        copies.resize(std::max<size_t>(copies.size(), copy));
        auto* bytes = static_cast<const unsigned char*>(data);
        copies[copy - 1].insert(copies[copy - 1].end(), bytes, bytes + rect.height * bytesPerRow); // the tests send them from the top
    }

    void destroyTexture(mssm::TextureId id) override { textures.erase(id); }

    mssm::MeshId createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) override
    {
        meshes[nextMeshId] = {vertices, indices};
        return nextMeshId++;
    }

    mssm::MeshId createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>&) override
    {
        skinnedMeshes[nextMeshId] = vertices;
        return nextMeshId++;
    }

    mssm::MeshId createSimplerMesh(mssm::MeshId original, const std::vector<uint32_t>& indices) override
    {
        if (auto found = meshes.find(original); found != meshes.end()) {
            meshes[nextMeshId] = {found->second.vertices, indices};
        }
        else {
            skinnedMeshes[nextMeshId] = skinnedMeshes.at(original);
        }
        return nextMeshId++;
    }

    bool hasCutOuts() const override { return allowsCutOuts; }
    bool hasLayers() const override { return allowsLayers; }

    void destroyMesh(mssm::MeshId id) override
    {
        meshes.erase(id);
        skinnedMeshes.erase(id);
    }

    void draw(const mssm::CanvasFrame& newFrame) override
    {
        frame = newFrame;
        pixels.assign(frame.width * frame.height, frame.background);
        for (auto& draw : frame.draws) {
            for (uint32_t i = 0; i < draw.vertexCount; i += 3) {
                const auto* triangle = &frame.vertices[draw.firstVertex + i];
                const auto kind = static_cast<mssm::CanvasKind>(triangle->kind % 4);
                const uint32_t index = triangle->kind / 4;
                if (kind == mssm::CanvasKind::Ellipse) {
                    drawEllipse(triangle, frame.ellipses.at(index), draw.clip);
                    i += 3; // it has two triangles
                }
                else {
                    drawTriangle(triangle, draw.clip, kind == mssm::CanvasKind::Plain ? nullptr : &textures.at(draw.textures.at(index)));
                }
            }
        }
    }

private:
    mssm::TextureId nextId{1};
    mssm::MeshId nextMeshId{1};

    void drawTriangle(const mssm::CanvasVertex* v, const mssm::CanvasRect& clip, const Texture* texture)
    {
        // Twice the area of the triangle a, b, p. The sign says which side of a-b p is on.
        auto area = [](auto& a, auto& b, double x, double y) {
            return (double{b.x} - a.x) * (y - a.y) - (double{b.y} - a.y) * (x - a.x);
        };
        // A center exactly on an edge belongs to only one of the two triangles that share it
        auto ownsEdge = [](auto& a, auto& b) { return b.y < a.y || (b.y == a.y && b.x > a.x); };

        mssm::CanvasVertex a = v[0], b = v[1], c = v[2];
        double total = area(a, b, c.x, c.y);
        if (total == 0) {
            return;
        }
        if (total < 0) {
            std::swap(b, c);
            total = -total;
        }

        int left = std::max(clip.x, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
        int right = std::min(clip.x + clip.width, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        int top = std::max(clip.y, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
        int bottom = std::min(clip.y + clip.height, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));

        for (int y = top; y < bottom; y++) {
            for (int x = left; x < right; x++) {
                double wa = area(b, c, x + 0.5, y + 0.5);
                double wb = area(c, a, x + 0.5, y + 0.5);
                double wc = area(a, b, x + 0.5, y + 0.5);
                if (wa < 0 || wb < 0 || wc < 0 || (wa == 0 && !ownsEdge(b, c)) || (wb == 0 && !ownsEdge(c, a))
                    || (wc == 0 && !ownsEdge(a, b))) {
                    continue;
                }
                mssm::Color color = a.color; // every shape has one color
                if (texture) {
                    color = sample(*texture, color, (wa * a.u + wb * b.u + wc * c.u) / total,
                                   (wa * a.v + wb * b.v + wc * c.v) / total);
                }
                blend(pixels[y * frame.width + x], color);
            }
        }
    }

    // v: the first triangle around it, which has two opposite corners in its first and last place
    void drawEllipse(const mssm::CanvasVertex* v, const mssm::CanvasEllipse& e, const mssm::CanvasRect& clip)
    {
        const double centerX = (double{v[0].x} + v[2].x) / 2;
        const double centerY = (double{v[0].y} + v[2].y) / 2;
        for (int y = clip.y; y < clip.y + clip.height; y++) {
            for (int x = clip.x; x < clip.x + clip.width; x++) {
                auto isInside = [&](double extra) {
                    return std::hypot((x + 0.5 - centerX) / (e.radiusX + extra), (y + 0.5 - centerY) / (e.radiusY + extra)) < 1;
                };
                if (isInside(0)) {
                    blend(pixels[y * frame.width + x], e.fill);
                }
                if (isInside(0.5) && !isInside(-0.5)) {
                    blend(pixels[y * frame.width + x], v->color);
                }
            }
        }
    }

    static mssm::Color sample(const Texture& texture, mssm::Color color, double u, double v)
    {
        int x = std::clamp(static_cast<int>(u * texture.width), 0, texture.width - 1);
        int y = std::clamp(static_cast<int>(v * texture.height), 0, texture.height - 1);
        auto* p = &texture.pixels[(y * texture.width + x) * texture.bytesPerPixel];
        if (texture.bytesPerPixel == 1) {
            return {color.r, color.g, color.b, static_cast<uint8_t>(color.a * p[0] / 255)};
        }
        return {color.r * p[0] / 255, color.g * p[1] / 255, color.b * p[2] / 255, color.a * p[3] / 255};
    }

    static void blend(mssm::Color& below, mssm::Color above)
    {
        auto mix = [&](int from, int to) { return static_cast<uint8_t>((to * above.a + from * (255 - above.a) + 127) / 255); };
        below = {mix(below.r, above.r), mix(below.g, above.g), mix(below.b, above.b), mix(below.a, 255)};
    }
};

#endif // SOFTWAREBACKEND_H
