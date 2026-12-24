#ifndef MODELSHAPES_H
#define MODELSHAPES_H

#include "triangularmesh.h"
#include "vec3d.h"
#include "vertex3duv.h"

namespace mssm {

// The triangles of Model's ready-made shapes, centered on {0, 0, 0}. Every triangle's corners
// are counterclockwise from outside. Pictures aren't mirrored from there, and are the right way up.
using Triangles = TriangularMesh<Vertex3dUV>;

Triangles boxTriangles(Vec3d size, Color color); // the picture is on all six sides
Triangles sphereTriangles(double radius, Color color); // a map of the world has its middle in front
Triangles cylinderTriangles(double radius, double height, Color color);
Triangles coneTriangles(double radius, double height, Color color);
Triangles torusTriangles(double radius, double thickness, Color color);
Triangles floorTriangles(double width, double depth, double pictureSize, Color color);

} // namespace mssm

#endif // MODELSHAPES_H
