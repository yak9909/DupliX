// DupliX 2 (design v5, 20.3.1): affine matrices and entry transforms.
#include "dxg5/xform.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dx5 {
namespace {

constexpr double kRelative = 1e-9;

bool IsFinite(const Mat4& m)
{
    for (double v : m.m)
        if (!std::isfinite(v)) return false;
    return true;
}

double Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double Length(Vec3 a) { return std::hypot(a.x, a.y, a.z); }
Vec3 Axis(const Rot& m, int i) { return {m.m[i], m.m[i + 3], m.m[i + 6]}; }
void PutAxis(Rot& m, int i, Vec3 v)
{
    m.m[i] = v.x;
    m.m[i + 3] = v.y;
    m.m[i + 6] = v.z;
}

bool Polar(const Rot& m, Rot& q)
{
    q = m;
    for (int k = 0; k < 50; ++k) {
        const Vec3 x = Axis(q, 0), y = Axis(q, 1), z = Axis(q, 2);
        const Vec3 cofactors[] = {Cross(y, z), Cross(z, x), Cross(x, y)};
        const double det = Dot(x, cofactors[0]);
        if (det == 0 || !std::isfinite(det)) return false;
        Rot next;
        double change = 0, magnitude = 0;
        for (int i = 0; i < 3; ++i) {
            const Vec3 col = Axis(q, i);
            const Vec3 updated = col * 0.5 + cofactors[i] * (0.5 / det);
            const double length = Length(updated);
            if (!std::isfinite(length)) return false;
            PutAxis(next, i, updated);
            change = std::max(change, Length(updated - col));
            magnitude = std::max(magnitude, length);
        }
        q = next;
        if (change <= 1e-12 * magnitude) return true;
    }
    return false;
}

// Work on normalized columns. Keep independent axes in their original slots.
void SplitSingular(const Rot& m, double magnitude, Trsl& t)
{
    Vec3 axes[3];
    double scale[3] = {};
    int count = 0, known = 0;
    for (int i = 0; i < 3; ++i) {
        const Vec3 col = Axis(m, i);
        Vec3 residual = col;
        for (int pass = 0; pass < 2; ++pass)
            for (int j = 0; j < i; ++j)
                residual = residual - axes[j] * Dot(axes[j], residual);
        const double length = Length(residual);
        if (length > kRelative) {
            axes[i] = residual * (1 / length);
            scale[i] = length;
            known = i;
            ++count;
        }
        if (Length(col - axes[i] * scale[i]) > kRelative) t.singularShear = true;
    }
    if (count == 0) {
        t.scale = {};
        return;
    }
    if (count == 1) {
        const Vec3 a = axes[known];
        const Vec3 ref = std::abs(a.x) < 0.5 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 next = Cross(a, ref);
        axes[(known + 1) % 3] = next * (1 / Length(next));
    }
    for (int i = 0; i < 3; ++i)
        if (Length(axes[i]) == 0) axes[i] = Cross(axes[(i + 1) % 3], axes[(i + 2) % 3]);
    if (Dot(axes[0], Cross(axes[1], axes[2])) < 0) {
        axes[0] = axes[0] * -1;
        scale[0] = -scale[0];
    }
    for (int i = 0; i < 3; ++i) PutAxis(t.rotation, i, axes[i]);
    t.scale = Vec3{scale[0], scale[1], scale[2]} * magnitude;
}

}  // namespace

Value Value::X(const double* x)
{
    Value result;
    result.type = Type::Xform;
    std::copy_n(x, 16, result.x);
    return result;
}

Value Value::X(const Mat4& x) { return X(x.m); }

Mat4 AsXform(const Value& v)
{
    Mat4 result;
    if (v.type == Type::Xform) std::copy_n(v.x, 16, result.m);
    return result;
}

Mat4 Affine(Vec3 position, const Rot& r, Vec3 scale, Vec3 pivot)
{
    const Vec3 translation = position - r * (scale * pivot);
    return {{r.m[0] * scale.x, r.m[1] * scale.y, r.m[2] * scale.z, translation.x,
             r.m[3] * scale.x, r.m[4] * scale.y, r.m[5] * scale.z, translation.y,
             r.m[6] * scale.x, r.m[7] * scale.y, r.m[8] * scale.z, translation.z,
             0, 0, 0, 1}};
}

Trsl Decompose(const Mat4& m)
{
    Trsl t;
    t.position = {m.m[3], m.m[7], m.m[11]};
    Rot linear{{m.m[0], m.m[1], m.m[2], m.m[4], m.m[5], m.m[6], m.m[8], m.m[9], m.m[10]}};
    const double magnitude = std::max({Length(Axis(linear, 0)), Length(Axis(linear, 1)), Length(Axis(linear, 2))});
    if (magnitude == 0) {
        t.scale = {};
        return t;
    }
    for (double& v : linear.m) v /= magnitude;

    Rot q;
    if (Polar(linear, q)) {
        const Rot p = Inverse(q) * linear;
        const double largest = std::max({p.m[0], p.m[4], p.m[8]});
        const double tol = kRelative * largest;
        if (std::min({p.m[0], p.m[4], p.m[8]}) >= tol) {
            t.scale = Vec3{p.m[0], p.m[4], p.m[8]} * magnitude;
            if (Dot(Axis(q, 0), Cross(Axis(q, 1), Axis(q, 2))) < 0) {
                PutAxis(q, 0, Axis(q, 0) * -1);
                t.scale.x = -t.scale.x;
            }
            t.rotation = q;
            for (int i = 0; i < 9; ++i)
                if (i % 4 != 0 && std::abs(p.m[i]) > tol) t.hasL = true;
            if (t.hasL) {
                // A reflection flips both Q's first column and scale.x, so the signs cancel here.
                for (int i = 0; i < 9; ++i) t.L.m[i] = p.m[i] / p.m[(i / 3) * 4];
            }
            return t;
        }
    }
    SplitSingular(linear, magnitude, t);
    return t;
}

Mat4 Compose(const Trsl& t)
{
    const Mat4 trs = Affine(t.position, t.rotation, t.scale, {});
    if (!t.hasL) return trs;
    return Mul(trs, Affine({}, t.L, {1, 1, 1}, {}));
}

Mat4 Mul(const Mat4& a, const Mat4& b)
{
    Mat4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            double sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.m[4 * i + k] * b.m[4 * k + j];
            result.m[4 * i + j] = sum;
        }
    }
    return result;
}

Vec3 Apply(const Mat4& m, Vec3 p)
{
    return {m.m[0] * p.x + m.m[1] * p.y + m.m[2] * p.z + m.m[3],
            m.m[4] * p.x + m.m[5] * p.y + m.m[6] * p.z + m.m[7],
            m.m[8] * p.x + m.m[9] * p.y + m.m[10] * p.z + m.m[11]};
}

bool Invert(const Mat4& m, Mat4* out)
{
    double rows[4][8] = {};
    double scale[4] = {};
    const bool affine = m.m[12] == 0 && m.m[13] == 0 && m.m[14] == 0 && m.m[15] == 1;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            rows[i][j] = m.m[4 * i + j];
            // The translation column does not affect the conditioning of the linear block.
            if (!affine || j < 3 || i == 3) scale[i] = std::max(scale[i], std::abs(rows[i][j]));
        }
        if (scale[i] == 0 || !std::isfinite(scale[i])) return false;
        rows[i][4 + i] = 1;
    }
    for (int k = 0; k < 4; ++k) {
        int pivot = k;
        for (int i = k + 1; i < 4; ++i)
            if (std::abs(rows[i][k]) / scale[i] > std::abs(rows[pivot][k]) / scale[pivot]) pivot = i;
        std::swap(rows[k], rows[pivot]);
        std::swap(scale[k], scale[pivot]);
        const double divisor = rows[k][k];
        if (std::abs(divisor) / scale[k] <= 4 * std::numeric_limits<double>::epsilon()) return false;
        for (double& v : rows[k]) v /= divisor;
        for (int i = 0; i < 4; ++i) {
            if (i == k) continue;
            const double factor = rows[i][k];
            for (int j = 0; j < 8; ++j) rows[i][j] -= factor * rows[k][j];
        }
    }
    Mat4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const double v = rows[i][j + 4];
            if (!std::isfinite(v)) return false;
            result.m[4 * i + j] = v;
        }
    }
    *out = result;
    return true;
}

bool Pow(const Mat4& m, int64_t k, Mat4* out)
{
    Mat4 base = m, result;
    if (k < 0 && !Invert(m, &base)) return false;
    // Avoid signed overflow at INT64_MIN.
    for (uint64_t n = k < 0 ? uint64_t{0} - static_cast<uint64_t>(k) : static_cast<uint64_t>(k);
         n != 0; n >>= 1) {
        if (n & 1) {
            result = Mul(result, base);
            if (!IsFinite(result)) return false;
        }
        if (n > 1) {
            base = Mul(base, base);
            if (!IsFinite(base)) return false;
        }
    }
    *out = result;
    return true;
}

}  // namespace dx5
