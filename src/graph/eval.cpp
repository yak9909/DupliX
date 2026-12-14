// Shared element formatting, random IDs and rotation helpers for the current core.
#include "graph/eval.h"

#include <cmath>
#include <cstdio>

namespace dxg {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

void Mul3(const double a[9], const double b[9], double o[9])
{
    double r[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
    for (int i = 0; i < 9; i++) o[i] = r[i];
}
}  // namespace

uint64_t MixId(uint64_t a, uint64_t b)
{
    uint64_t z = a * 0x9E3779B97F4A7C15ull ^ (b + 0x632BE59BD9B4E019ull + (a << 6) + (a >> 2));
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

double Rand01(uint64_t id, int seed, uint32_t salt)
{
    const uint64_t h = MixId(MixId(id, (uint64_t)(uint32_t)seed), salt);
    return (double)(h >> 11) * (1.0 / 9007199254740992.0);
}

void RotationXYZ(double rx, double ry, double rz, double out[9])
{
    const double cx = std::cos(rx * kDeg), sx = std::sin(rx * kDeg);
    const double cy = std::cos(ry * kDeg), sy = std::sin(ry * kDeg);
    const double cz = std::cos(rz * kDeg), sz = std::sin(rz * kDeg);
    const double X[9] = {1, 0, 0, 0, cx, -sx, 0, sx, cx};
    const double Y[9] = {cy, 0, sy, 0, 1, 0, -sy, 0, cy};
    const double Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    // Z turns first, then Y, then X: After Effects' order (dxg6's RotXYZ; from 12/01)
    double t[9];
    Mul3(X, Y, t);
    Mul3(t, Z, out);
}

std::string FormatElements(const EvalResult& r)
{
    std::string s;
    char b[512];
    std::snprintf(b, sizeof(b), "elements %zu copyScale %.6f\n", r.elements.size(), r.copyScale);
    s += b;
    for (const Element& e : r.elements) {
        std::snprintf(b, sizeof(b),
                      "e %u %016llx pos %.4f %.4f %.4f basis %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f scale %.6f %.6f %.6f "
                      "op %.6f src %d\n",
                      e.index, (unsigned long long)e.id, e.pos[0], e.pos[1], e.pos[2], e.basis[0], e.basis[1], e.basis[2],
                      e.basis[3], e.basis[4], e.basis[5], e.basis[6], e.basis[7], e.basis[8], e.scale[0], e.scale[1],
                      e.scale[2], e.opacity, e.source);
        s += b;
    }
    return s;
}

}  // namespace dxg
