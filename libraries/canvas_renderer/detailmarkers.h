#ifndef DETAILMARKERS_H
#define DETAILMARKERS_H

#include <array>
#include <map>
#include <vector>

#include "canvas2d.h"
#include "canvasmeshloader.h"
#include "linmath.h"

namespace mssm {

// Small squares above models in 3D, which show how much detail each is drawn with. It's for finding out
// which change is visible when the camera moves. Each mesh of a model has its own square, next to the
// others, because its trunk and its leaves can change at different distances.
class DetailMarkers {
public:
    // 0 is the full mesh, and then there are its simpler versions
    static constexpr int MostVersions = 6;
    static constexpr int FarPicture = MostVersions + 1;
    static constexpr int NumLevels = FarPicture + 1;
    static Color       colorOf(int level);
    static const char* nameOf(int level);

    // The model matrix says which model the mesh is a part of
    void add(const MeshBox& box, const mat4x4& model, int level);
    bool isEmpty() const { return models.empty(); }

    // Squares that face the camera. Their size is in pixels, and something 1 unit large has pixelsPerUnit
    // of them 1 unit away. Nothing is left afterwards.
    std::vector<Vertex3dUV> takeTriangles(Vec3d eye, Vec3d target, Vec3d up, double pixelsPerUnit);

private:
    struct Model {
        Vec3d            top;
        double           width{0};
        std::vector<int> levels;
    };
    std::map<std::array<float, 3>, Model> models; // by where they are
};

// What the colors mean, at the left
void drawDetailLegend(Canvas2d& canvas);

} // namespace mssm

#endif // DETAILMARKERS_H
