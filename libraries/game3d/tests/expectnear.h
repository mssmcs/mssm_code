#ifndef EXPECTNEAR_H
#define EXPECTNEAR_H

#include "vec3d.h"

#include <gtest/gtest.h>

inline void expectNear(Vec3d actual, Vec3d expected, double tolerance = 1e-5)
{
    EXPECT_LE((actual - expected).magnitude(), tolerance)
        << "got " << actual.x << ", " << actual.y << ", " << actual.z
        << " instead of " << expected.x << ", " << expected.y << ", " << expected.z;
}

#endif // EXPECTNEAR_H
