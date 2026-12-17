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
    int output = 0;         // which of its outputs (an Expression with several)
    std::vector<int> copy;  // inside map / iterate, outermost first (a map's row, an iterate's round); missing ones are 0
};
struct InspectLane {
    GeoIn received, out;
    bool ignoresInput = false;    // starts from a source (layer, layer[k], a source group): takes nothing it is given
    size_t first = 0, count = 0;  // its copies' range in the merge's result
};
struct Inspection {
    bool found = false;
    std::string why;               // when not found: "not evaluated", "no copy 5 (0..2)", "no copies here (0)"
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

// "1 level, 4 copies" / "2 levels, 2 copies; level 1 holds 3 copies each" (or "1-3 copies") / "layer value: Layer 3" /
// "empty". Level 0 is the outermost; the visible contents (after a pick, the chosen one).
std::string DescribeSummary(const GeoIn& g);
// One line per copy, nested by two spaces per level, at most `cap` copies per level ("… and N more"), at most 5000
// lines in all ("… (cut)"):
//   "[k] id=<hex> -> <n> copies" | "[k] id=<hex> leaf: This Layer|Layer N", then " pick=<p> of <n> candidates" when
//   a pick was written there. A Layer value alone: "layer value: Layer N".
//   Under a picked copy, after its content: "candidates: <n> copies" (its content as placed, the candidates' rows
//   below it) and, when a leaf candidate was layered onto it, "before the pick: 1 copy" (the copy as it was).
std::string DescribeTree(const GeoIn& g, size_t cap = 200);
// The same lines as rows (DescribeTree joins their texts): the level and entry each one is, and its content when it
// holds copies (null: a leaf, or a "… and N more" / "… (cut)" row with level null).
struct TreeRow {
    int depth = 0;
    std::string text;  // without the indent
    const Geometry* level = nullptr;
    size_t entry = 0;
    const Geometry* child = nullptr;
    std::string tag;      // "candidates" / "before the pick" (level: that geometry, entry 0); "" a copy
    bool nested = false;  // rows of depth + 1 follow it (its content, its candidates)
};
std::vector<TreeRow> TreeRows(const GeoIn& g, size_t cap = 200);
// A level's columns in name order: "<name> : <type word>" (TypeWord), " (internal)" after a name that starts with '#'.
std::vector<std::string> DescribeColumns(const Geometry& level);
// "This Layer", "Layer 1".."Layer 8" (-1, 0..7)
std::string LayerLabel(int layer);

// A unit's type, in the adviser's notation where the original has one. T is what the unit receives: G, or Unit when
// nothing is given (the chain's head takes `layer`).
struct UnitSignature {
    std::string type;       // node type ("merge", "grid", "pick", "set_attr", ...)
    std::string signature;  // "merge<T>(fs...: (T -> G)) -> (T -> G)"
    std::string depth;      // "+1", "0", "-1", "lanes'", "chain's", "count x chain's", "source"
    std::string effect;     // what it does to the tree (design 02's tables, one line)
    std::string source;     // where the signature comes from: "original N-M", "design 02", "author"
};
const std::vector<UnitSignature>& Signatures();
const UnitSignature* SignatureOf(const std::string& type);

}  // namespace dx5
