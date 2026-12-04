// DupliX 2 (design v5, 3): the value types. Portable C++17, no After Effects or Win32 includes.
#pragma once

#include <cstdint>
#include <string>

namespace dx5 {

// Any: a math node's input or output, whose type follows its inputs (Int + Int = Int, a Float makes it Float,
// a Vector makes it Vector, a comparison is Bool).
enum class Type { Geometry, Float, Int, Bool, Vector, Rotation, Color, Any, Xform, Int3 };
const char* TypeName(Type t);
inline bool IsXYZ(Type t) { return t == Type::Vector || t == Type::Int3; }
inline Type XYZComponentType(Type t) { return t == Type::Int3 ? Type::Int : Type::Float; }

struct Vec3 {
    double x = 0, y = 0, z = 0;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline Vec3 operator/(Vec3 a, Vec3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }

// A rotation as a 3x3 matrix, row major, its columns the copy's x, y, z axes (the layout of dxg::Element::basis).
struct Rot {
    double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};
// R = Rx * Ry * Rz in degrees (column vectors: Z turns first; After Effects' X / Y / Z Rotation, DupliX's copy matrix
// S Rz Ry Rx in row vectors; the same as dxg::RotationXYZ).
Rot RotXYZ(double rx, double ry, double rz);
Rot operator*(const Rot& a, const Rot& b);
Vec3 operator*(const Rot& r, Vec3 v);
Rot Inverse(const Rot& r);  // the transpose (a rotation)

// A unit quaternion representing a Rotation value.
struct Quat { double w = 1, x = 0, y = 0, z = 0; };

Quat QuatXYZ(double rx, double ry, double rz);
Rot ToRot(const Quat& q);
Quat ToQuat(const Rot& r);  // an orthonormal rotation matrix
bool NormalizeQuat(Quat* q);  // accepts any finite nonzero quaternion
Quat operator*(const Quat& a, const Quat& b);
Vec3 operator*(const Quat& q, Vec3 v);
Quat Inverse(const Quat& q);
Quat Slerp(const Quat& a, const Quat& b, double t);
bool SameRotation(const Quat& a, const Quat& b, double eps);
std::string QuatText(const Quat& q);

struct Mat4;

struct Value {
    Type type = Type::Float;
    double f = 0;
    int64_t i = 0;  // Int, and Bool as 0 / 1
    Vec3 v;
    Quat q;
    double x[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static Value F(double x) { Value a; a.type = Type::Float, a.f = x; return a; }
    static Value I(int64_t x) { Value a; a.type = Type::Int, a.i = x; return a; }
    static Value B(bool x) { Value a; a.type = Type::Bool, a.i = x ? 1 : 0; return a; }
    static Value V(Vec3 x) { Value a; a.type = Type::Vector, a.v = x; return a; }
    static Value I3(int64_t x, int64_t y, int64_t z)
    {
        Value a;
        a.type = Type::Int3;
        a.v = {static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)};
        return a;
    }
    static Value R(const Quat& x) { Value a; a.type = Type::Rotation, a.q = x; return a; }
    static Value X(const double* x);
    static Value X(const Mat4& x);
    bool b() const { return i != 0; }
};

// Components of a value in an input row. For Rotation they are AE-order Euler angles in degrees.
Vec3 XYZComponents(const Value& v);
Value XYZComponent(const Value& v, int axis);
void SetXYZComponent(Value& v, int axis, double component);
// Pass zero for any wired axis when testing the stored Euler angles of an adapter.
bool FitsRotationAdapter(double y, double z);
Mat4 AsXform(const Value& v);

// Structural inputs round halves away from zero (design v4 8.1).
int64_t RoundHalfAway(double v);
double AsFloat(const Value& v);   // Float, Int, Bool (a Vector or a Rotation: 0)
int64_t AsInt(const Value& v);    // rounded (half away from zero)
// Implicit value conversions, including scalar broadcast and component rounding for Int3.
bool Convert(const Value& in, Type to, Value* out);

// The shortest text that reads back to the same double, never locale dependent, and never with an exponent
// (0.00001, not 1e-05: the user, 11/30) unless the number is huge (1e+15 and over).
std::string Num(double v);
// A number an edit made (a drag of 0.1 steps, a typed 0.1 + 0.2) as the decimal it stands for: 12 significant digits,
// so 0.30000000000000004 is 0.3 and 0.09999999999999995 is 0.1; nearly zero (under 1e-9) is 0, and -0 is 0.
double CleanFloat(double v);
// Hash of a string (FNV-1a, 64 bit): element ids from node keys (design v5 11).
uint64_t HashStr(const std::string& s);

}  // namespace dx5
