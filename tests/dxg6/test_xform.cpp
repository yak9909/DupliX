#include "dxg6/xform.h"
#include "test.h"

#include <cmath>
#include <limits>

using namespace dx5;

namespace {

void CheckMatrix(const Mat4& actual, const Mat4& expected)
{
    for (int k = 0; k < 16; ++k) CHECK_NEAR(actual.m[k], expected.m[k], 1e-9);
}

}  // namespace

TEST(xform_affine_pivot)
{
    const Mat4 m = Affine({10, 0, 0}, RotXYZ(0, 0, 90), {2, 2, 2}, {1, 0, 0});
    const Vec3 p = Apply(m, {1, 0, 0});
    CHECK_NEAR(p.x, 10, 1e-9);
    CHECK_NEAR(p.y, 0, 1e-9);
    CHECK_NEAR(p.z, 0, 1e-9);
}

TEST(xform_decompose_round_trip)
{
    const Mat4 m = Affine({1, 2, 3}, RotXYZ(10, 20, 30), {2, -3, 0.5}, {});
    const Trsl t = Decompose(m);
    CHECK_NEAR(t.scale.x, -2, 1e-9);
    CHECK_NEAR(t.scale.y, 3, 1e-9);
    CHECK_NEAR(t.scale.z, 0.5, 1e-9);
    CHECK(!t.hasL && !t.singularShear);
    CheckMatrix(Compose(t), m);
}

TEST(xform_decompose_shear)
{
    const Mat4 m = Mul(Affine({}, RotXYZ(0, 0, 30), {2, 1, 1}, {}),
                      Affine({}, RotXYZ(0, 0, -30), {1, 1, 1}, {}));
    const Trsl t = Decompose(m);
    CHECK(t.hasL && !t.singularShear);
    CheckMatrix(Compose(t), m);
}

TEST(xform_decompose_singular)
{
    const Mat4 m = Affine({}, Rot{}, {1, 0, 1}, {});
    const Trsl t = Decompose(m);
    CHECK(!t.hasL && !t.singularShear);
    CHECK(t.scale.x == 1 && t.scale.y == 0 && t.scale.z == 1);
    CheckMatrix(Compose(t), m);
    CheckMatrix(Compose({{}, t.rotation, {1, 1, 1}}), Mat4{});

    const Mat4 sheared = Mul(m, Affine({}, RotXYZ(0, 0, 45), {1, 1, 1}, {}));
    const Trsl singular = Decompose(sheared);
    CHECK(singular.singularShear && !singular.hasL);
    CHECK(singular.scale.y == 0);
}

TEST(xform_pow_negative_singular)
{
    Mat4 out;
    CHECK(!Pow(Affine({}, Rot{}, {1, 0, 1}, {}), -1, &out));
    const Mat4 step = Affine({5, 0, 0}, Rot{}, {1, 1, 1}, {});
    CHECK(Pow(step, 3, &out));
    CHECK_NEAR(out.m[3], 15, 1e-9);
    CHECK(Pow(step, -3, &out));
    CHECK_NEAR(out.m[3], -15, 1e-9);
    CHECK(Pow(Mat4{}, INT64_MIN, &out));
    CheckMatrix(out, Mat4{});
}

TEST(xform_pow_rejects_overflow)
{
    const double large = std::numeric_limits<double>::max();
    const Mat4 m = Affine({}, Rot{}, {large, 1, 1}, {});
    Mat4 out = Affine({5, 0, 0}, Rot{}, {1, 1, 1}, {});
    const Mat4 original = out;
    CHECK(!Pow(m, 2, &out));
    CheckMatrix(out, original);

    const Mat4 half = Affine({}, Rot{}, {0.5, 1, 1}, {});
    CHECK(!Pow(half, -1024, &out));
    CheckMatrix(out, original);

    const Mat4 growing = Affine({}, Rot{}, {1e105, 1, 1}, {});
    CHECK(!Pow(growing, 3, &out));
    CheckMatrix(out, original);

    CHECK(Pow(m, 1, &out));
    CHECK(out.m[0] == large);
}
