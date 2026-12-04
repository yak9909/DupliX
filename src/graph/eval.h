// Shared renderer elements and helpers for the current graph core.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dxg {

// One element (one copy). Positions are in layer pixels, the origin at the layer's centre, x right, y down, z away
// from the viewer (After Effects' axes). `basis` is the copy's orientation (3x3, row major, columns = the copy's
// x, y, z axes); `scale` is relative to the copy's Source at Copy Scale 100%.
struct Element {
    uint64_t id = 0;       // fixed by the path it was made on (design v4 2.4): random values come from it
    uint32_t index = 0;    // its place in the list
    double pos[3] = {0, 0, 0};
    double basis[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    double scale[3] = {1, 1, 1};
    double opacity = 1;    // 0..1
    int source = -1;       // 0..7 = Layer 1..8, -1 = the effect's own layer
    double weight = 1;     // how much Modify acts on it (0..1)
    bool visible = true;
    double q = 0;          // the Order value (0..1): Index for now
    int s = 0;             // the step (the place in the list)
};

struct EvalResult {
    std::vector<Element> elements;
    double copyScale = 1;               // the Output's Copy Scale (1 = 100%)
    std::vector<std::string> warnings;  // e.g. "cut to 100000 elements"
    bool hasOutput = false;
};

// The elements as text (one line each), the same in the effect's dump (DUPLIX2_DUMP) and in dxg5_test's eval,
// so a test compares the two line by line.
std::string FormatElements(const EvalResult& r);

// hash(ID, seed) helpers (design v4 2.4).
uint64_t MixId(uint64_t a, uint64_t b);
double Rand01(uint64_t id, int seed, uint32_t salt);

// R = Rz * Ry * Rx (degrees), After Effects' order for X / Y / Z Rotation, row major.
void RotationXYZ(double rx, double ry, double rz, double out[9]);

}  // namespace dxg
