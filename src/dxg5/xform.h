#pragma once

#include "dxg5/value.h"

namespace dx5 {

// Row major, applied to column vectors. The default is the identity.
struct Mat4 {
    double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

struct Trsl {
    Vec3 position;
    Rot rotation;
    Vec3 scale{1, 1, 1};
    Rot L;
    bool hasL = false;
    bool singularShear = false;
};

Mat4 Affine(Vec3 position, const Rot& r, Vec3 scale, Vec3 pivot);
Trsl Decompose(const Mat4& m);
Mat4 Compose(const Trsl& t);
Mat4 Mul(const Mat4& a, const Mat4& b);
Vec3 Apply(const Mat4& m, Vec3 point);
bool Invert(const Mat4& m, Mat4* out);
bool Pow(const Mat4& m, int64_t k, Mat4* out);

}  // namespace dx5
