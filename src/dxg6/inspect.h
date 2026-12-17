// DupliX 2: what the evaluation hides, for the editor's debug window (docs/superpowers/specs/2026-12-17-debug-window-
// design.md): a node's input and output as the evaluation made them, the trees as text, the units' signatures.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/eval_internal.h"

namespace dx5 {

struct InspectAt {
    uint32_t node = 0;
    std::vector<int> copy;  // inside map / iterate, outermost first (a map's row, an iterate's round); missing ones are 0
};
struct InspectLane {
    GeoIn received, out;
    bool ignoresInput = false;    // starts from a source (layer, layer[k], a source group): takes nothing it is given
    size_t first = 0, count = 0;  // its copies' range in the merge's result
};
struct Inspection {
    bool found = false;
    std::string why;               // when not found: "not evaluated", "no copy 5 (0..2)"
    bool wholeLevel = false;       // an each-copy unit inside a map: applied to every copy at once
    std::vector<int> copyCount;    // per container on the way (outermost first): how many copies / rounds
    GeoIn in, out;                 // a geometry unit
    std::vector<InspectLane> lanes;  // a merge
    bool value = false;            // a value node
    Column values;                 // its values over the copies of the first unit that read it
    uint32_t readBy = 0;           // that unit
};
// Evaluates g as Evaluate does and copies what `at` received and made (the first time it is evaluated there).
// `drawn` (optional) gets Evaluate's result: the same elements as Evaluate gives.
bool Inspect(const Graph& g, const EvalContext& ctx, const InspectAt& at, Inspection* out, dxg::EvalResult* drawn = nullptr);

}  // namespace dx5
