#ifndef MODELSHAPES_H
#define MODELSHAPES_H

#include "triangularmesh.h"
#include "vec3d.h"
#include "vertex3duv.h"

#include <functional>

namespace mssm {

// The triangles of Model's ready-made shapes, centered on {0, 0, 0}. Every triangle's corners
// are counterclockwise from outside. Pictures aren't mirrored from there, and are the right way up.
// With fewer sides, a round shape is faster to draw, which matters when there are thousands of them.
using Triangles = TriangularMesh<Vertex3dUV>;

constexpr int DefaultSides = 64; // of a round shape. It needs at least 3.

Triangles boxTriangles(Vec3d size, Color color); // the picture is on all six sides
Triangles sphereTriangles(double radius, Color color, int sides = DefaultSides); // a map of the world has its middle in front
Triangles cylinderTriangles(double radius, double height, Color color, int sides = DefaultSides);
Triangles coneTriangles(double radius, double height, Color color, int sides = DefaultSides);
Triangles torusTriangles(double radius, double thickness, Color color, int sides = DefaultSides);
Triangles floorTriangles(double width, double depth, double pictureSize, Color color);

// See Model::landscape
using HeightFunction = std::function<double(double x, double z)>;
constexpr int DefaultSquares = 250; // along the longer side of a landscape. Each has two triangles.
Triangles landscapeTriangles(double width, double depth, const HeightFunction& height, Color color, double pictureSize = 1, int squares = DefaultSquares);

} // namespace mssm

#endif // MODELSHAPES_H
