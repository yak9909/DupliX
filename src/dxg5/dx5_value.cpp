// DupliX 2 (design v5, 3): values and rotations.
#include "dxg5/value.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace dx5 {

namespace {
constexpr double kDeg = 3.14159265358979323846 / 180.0;

double Dot(const Quat& a, const Quat& b)
{
    return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
}

Quat Scale(const Quat& q, double s)
{
    return {q.w * s, q.x * s, q.y * s, q.z * s};
}

Quat Normalized(const Quat& q)
{
    return Scale(q, 1 / std::sqrt(Dot(q, q)));
}

Vec3 Cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
}  // namespace

const char* TypeName(Type t)
{
    switch (t) {
    case Type::Geometry: return "Geometry";
    case Type::Float: return "Float";
    case Type::Int: return "Int";
    case Type::Bool: return "Bool";
    case Type::Vector: return "float3";
    case Type::Int3: return "int3";
    case Type::Rotation: return "Rotation";
    case Type::Color: return "Color";
    case Type::Xform: return "Xform";
    case Type::Any: return "Any";
    }
    return "?";
}

Rot operator*(const Rot& a, const Rot& b)
{
    Rot o;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            o.m[i * 3 + j] = a.m[i * 3] * b.m[j] + a.m[i * 3 + 1] * b.m[3 + j] + a.m[i * 3 + 2] * b.m[6 + j];
    return o;
}

Vec3 operator*(const Rot& r, Vec3 v)
{
    return {r.m[0] * v.x + r.m[1] * v.y + r.m[2] * v.z, r.m[3] * v.x + r.m[4] * v.y + r.m[5] * v.z,
            r.m[6] * v.x + r.m[7] * v.y + r.m[8] * v.z};
}

Rot Inverse(const Rot& r)
{
    Rot o;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) o.m[i * 3 + j] = r.m[j * 3 + i];
    return o;
}

Rot RotXYZ(double rx, double ry, double rz)
{
    const double cx = std::cos(rx * kDeg), sx = std::sin(rx * kDeg);
    const double cy = std::cos(ry * kDeg), sy = std::sin(ry * kDeg);
    const double cz = std::cos(rz * kDeg), sz = std::sin(rz * kDeg);
    const Rot X{{1, 0, 0, 0, cx, -sx, 0, sx, cx}};
    const Rot Y{{cy, 0, sy, 0, 1, 0, -sy, 0, cy}};
    const Rot Z{{cz, -sz, 0, sz, cz, 0, 0, 0, 1}};
    // Z turns first, then Y, then X: After Effects' order (DupliX's copy matrix S Rz Ry Rx in row vectors, which
    // matches AE's 3D layers pixel for pixel; 12/01: Z Y X here differed from DupliX's Fast when two axes turned)
    return (X * Y) * Z;
}

Quat QuatXYZ(double rx, double ry, double rz)
{
    const double x = rx * (kDeg / 2), y = ry * (kDeg / 2), z = rz * (kDeg / 2);
    const Quat X{std::cos(x), std::sin(x), 0, 0};
    const Quat Y{std::cos(y), 0, std::sin(y), 0};
    const Quat Z{std::cos(z), 0, 0, std::sin(z)};
    return (X * Y) * Z;  // the same column-vector order as RotXYZ
}

Rot ToRot(const Quat& q)
{
    const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const double xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const double wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    return {{1 - 2 * (yy + zz), 2 * (xy - wz), 2 * (xz + wy),
             2 * (xy + wz), 1 - 2 * (xx + zz), 2 * (yz - wx),
             2 * (xz - wy), 2 * (yz + wx), 1 - 2 * (xx + yy)}};
}

Quat ToQuat(const Rot& r)
{
    const double* m = r.m;
    const double trace = m[0] + m[4] + m[8];
    if (trace > 0) {
        const double s = 2 * std::sqrt(1 + trace);
        return Normalized({s / 4, (m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s});
    }

    // Near a half turn, use the largest diagonal term to recover the largest vector component.
    int i = m[0] < m[4] ? 1 : 0;
    if (m[4 * i] < m[8]) i = 2;
    const int j = (i + 1) % 3, k = (i + 2) % 3;
    const double s = 2 * std::sqrt(1 + m[4 * i] - m[4 * j] - m[4 * k]);
    double v[3];
    v[i] = s / 4;
    v[j] = (m[3 * i + j] + m[3 * j + i]) / s;
    v[k] = (m[3 * i + k] + m[3 * k + i]) / s;
    return Normalized({(m[3 * k + j] - m[3 * j + k]) / s, v[0], v[1], v[2]});
}

bool NormalizeQuat(Quat* q)
{
    const double largest = std::max({std::abs(q->w), std::abs(q->x), std::abs(q->y), std::abs(q->z)});
    if (largest == 0 || !std::isfinite(largest)) return false;

    // Scale first so the norm stays representable even for subnormal or very large components.
    const Quat scaled{q->w / largest, q->x / largest, q->y / largest, q->z / largest};
    const double norm = std::sqrt(Dot(scaled, scaled));
    if (!std::isfinite(norm)) return false;

    // Preserve the exact serialized components of a quaternion already unit to rounding precision.
    const double unitLargest = 1 / norm;
    if (std::abs(largest - unitLargest) > 2 * std::numeric_limits<double>::epsilon() * unitLargest)
        *q = Scale(scaled, unitLargest);
    return true;
}

Quat operator*(const Quat& a, const Quat& b)
{
    return Normalized({a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
                       a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                       a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                       a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w});
}

Vec3 operator*(const Quat& q, Vec3 v)
{
    const Vec3 axis{q.x, q.y, q.z};
    const Vec3 t = Cross(axis, v) * 2;
    return v + t * q.w + Cross(axis, t);
}

Quat Inverse(const Quat& q)
{
    return {q.w, -q.x, -q.y, -q.z};
}

Quat Slerp(const Quat& a, const Quat& b, double t)
{
    if (t == 0) return a;
    if (t == 1) return b;
    const double dot = Dot(a, b);
    const Quat end = dot < 0 ? Scale(b, -1) : b;
    const double cosAngle = std::min(1.0, std::abs(dot));
    double u = 1 - t, v = t;
    if (cosAngle < 0.9995) {
        const double angle = std::acos(cosAngle);
        const double sinAngle = std::sin(angle);
        u = std::sin(u * angle) / sinAngle;
        v = std::sin(v * angle) / sinAngle;
    }
    return Normalized({u * a.w + v * end.w, u * a.x + v * end.x, u * a.y + v * end.y, u * a.z + v * end.z});
}

bool SameRotation(const Quat& a, const Quat& b, double eps)
{
    const Quat sameSign = Dot(a, b) < 0 ? Scale(b, -1) : b;
    return std::abs(a.w - sameSign.w) <= eps && std::abs(a.x - sameSign.x) <= eps &&
           std::abs(a.y - sameSign.y) <= eps && std::abs(a.z - sameSign.z) <= eps;
}

std::string QuatText(const Quat& q)
{
    return "quat(" + Num(q.w) + "," + Num(q.x) + "," + Num(q.y) + "," + Num(q.z) + ")";
}

int64_t RoundHalfAway(double v)
{
    if (!(v == v)) return 0;
    if (v >= 0x1p63) return INT64_MAX;
    if (v <= -0x1p63) return INT64_MIN;
    return (int64_t)std::llround(v);
}

double AsFloat(const Value& v)
{
    switch (v.type) {
    case Type::Float: return v.f;
    case Type::Int:
    case Type::Bool: return (double)v.i;
    default: return 0;
    }
}

int64_t AsInt(const Value& v)
{
    switch (v.type) {
    case Type::Float: return RoundHalfAway(v.f);
    case Type::Int:
    case Type::Bool: return v.i;
    default: return 0;
    }
}

Value XYZComponent(const Value& v, int axis)
{
    const Vec3 xyz = XYZComponents(v);
    const double x = axis == 0 ? xyz.x : axis == 1 ? xyz.y : xyz.z;
    return v.type == Type::Int3 ? Value::I(RoundHalfAway(x)) : Value::F(x);
}

Vec3 XYZComponents(const Value& v)
{
    if (IsXYZ(v.type)) return v.v;
    if (v.type == Type::Rotation) {
        const Rot r = ToRot(v.q);
        const double cy = std::hypot(r.m[0], r.m[1]);
        const double y = CleanFloat(std::atan2(r.m[2], cy) / kDeg);
        // R = Rx * Ry * Rz. At gimbal lock, fold Z into X and display Z as zero.
        if (cy <= 16 * std::numeric_limits<double>::epsilon())
            return {CleanFloat(std::atan2(r.m[7], r.m[4]) / kDeg), y, 0};
        return {CleanFloat(std::atan2(-r.m[5], r.m[8]) / kDeg), y, CleanFloat(std::atan2(-r.m[1], r.m[0]) / kDeg)};
    }
    Value vector;
    return Convert(v, Type::Vector, &vector) ? vector.v : Vec3{};
}

void SetXYZComponent(Value& v, int axis, double component)
{
    Vec3 xyz = XYZComponents(v);
    (axis == 0 ? xyz.x : axis == 1 ? xyz.y : xyz.z) = component;
    const Type type = v.type == Type::Rotation || v.type == Type::Int3 ? v.type : Type::Vector;
    Convert(Value::V(xyz), type, &v);
}

bool FitsRotationAdapter(double y, double z)
{
    return std::abs(y) <= 90 && (std::abs(y) < 90 - 1e-12 || z == 0);
}

bool Convert(const Value& in, Type to, Value* out)
{
    if (in.type == to || to == Type::Any) {
        *out = in;
        return true;
    }
    const bool scalar = in.type == Type::Float || in.type == Type::Int || in.type == Type::Bool;
    switch (to) {
    case Type::Float:
        if (in.type != Type::Int && in.type != Type::Bool) return false;
        *out = Value::F(AsFloat(in));
        return true;
    case Type::Int:
        if (in.type != Type::Float && in.type != Type::Bool) return false;
        *out = Value::I(AsInt(in));
        return true;
    case Type::Rotation:
        if (in.type != Type::Vector) return false;
        *out = Value::R(QuatXYZ(in.v.x, in.v.y, in.v.z));
        return true;
    case Type::Int3:
        if (in.type == Type::Vector) {
            *out = Value::I3(RoundHalfAway(in.v.x), RoundHalfAway(in.v.y), RoundHalfAway(in.v.z));
            return true;
        }
        if (!scalar) return false;
        {
            const int64_t x = AsInt(in);
            *out = Value::I3(x, x, x);
        }
        return true;
    case Type::Vector:
        if (in.type == Type::Int3) {
            *out = Value::V(in.v);
            return true;
        }
        if (!scalar) return false;
        {
            const double x = AsFloat(in);
            *out = Value::V({x, x, x});
        }
        return true;
    default: return false;
    }
}

std::string Num(double v)
{
    char buf[400];
    if (v == 0) return "0";  // -0 too
    const bool fixed = std::isfinite(v) && std::fabs(v) < 1e15;
    auto r = fixed ? std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed) : std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

double CleanFloat(double v)
{
    if (!std::isfinite(v)) return v;
    if (std::fabs(v) < 1e-9) return 0;
    char buf[64];
    snprintf(buf, sizeof(buf), "%.12g", v);
    double r = 0;
    std::from_chars(buf, buf + strlen(buf), r);
    return r == 0 ? 0 : r;
}

uint64_t HashStr(const std::string& s)
{
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}

}  // namespace dx5
