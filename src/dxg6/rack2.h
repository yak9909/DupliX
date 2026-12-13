// DupliX 2 (design 08; plan F4): the rack made from the code. One rack: the drawn body's expression set upright, a unit
// per call, `|>` between units; the lanes of a Merge and the chains of a Map or an Iterate are racks nested in their
// unit. A chain is named by its container and lane (owner 0: the drawn body). The names are the old core's
// (src/dxg5/rack2.h) where they mean the same; its list of chains and its Merge rack are gone (D40).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg6/graph.h"

namespace dx5 {

struct RackField {
    std::string input;  // the input's name; "#level": a Map's level (Node::level)
    int axis = -1;      // a vector or rotation input: one row per axis
    std::string label;  // InputLabel ("Count X"); "Level"
    bool selection = false;
};

struct RackUnit {
    enum Kind { Layers, Placement, Call, Group, Merge, Map, Iterate, Text } kind = Call;
    uint32_t node = 0;  // the call's node; Layers: the candidate merge, the layer / layer_range node, or 0 (This Layer)
    std::string name;   // the title: NodeDef::label ("Grid", "Set Attributes"), a user's group's name; Layers "Layers"
    int depth = 0;      // +1, 0, -1 (02 "3 つの種類": the sign of the change); 0 for Layers, Merge, Map, Iterate, Text
    std::string text;   // Text: UnitCode; Set Attributes: its lines (Node::text); Flatten: Node::level
    std::vector<RackField> fields;  // the value inputs in the table's order, Selection last; Map: #level first
    bool canOpen = false;   // a group's call (a built-in group's body is read only)
    bool eachCopy = false;  // a unit of a Map's chain: true 「各コピーに」, false 「各コピーの中に」
    std::vector<std::vector<RackUnit>> lanes;  // Merge: per lane; Map, Iterate: the one chain inside
};

// The drawn body: its Layers first (node 0 when nothing is at its head), down to the unit feeding the Output. A step
// read in two places (drawn in the node view) is a text unit, and the walk up stops there.
std::vector<RackUnit> RackModel(const Graph& g);
// The chain in container `owner`'s `lane` (owner 0: the drawn body, as RackModel).
std::vector<RackUnit> RackChainUnits(const Graph& g, uint32_t owner, int lane);
// A group call's body (OpenGroup), from its head to its result, with no Layers added. Empty when it has none.
std::vector<RackUnit> RackGroupBody(const Graph& g, uint32_t groupNode, Graph* body = nullptr, bool* readOnly = nullptr);
// The call a text unit shows, as the code writes it (UnitCode).
std::string RackStepCode(const Graph& g, uint32_t node);
// The unit that made the level a Map works on (its level counted from the outside; none: the outermost): "Circle".
// "" when no placement upstream makes it (a Merge or a Flatten on the way, or past the top).
std::string RackLevelLabel(const Graph& g, uint32_t mapNode);

// ---- Layers (08 "Layers"; plan F4b): the candidates at a chain's head ----
struct LayersRow {
    int layer = -1;     // -1 This Layer, 1..8 (layer[0]..layer[7])
    int count = 1;      // 2 or more: layer_range(layer - 1, count: c)
    std::string group;  // a user's group whose body starts from a source, called as a row ("" none)
};
struct LayersSpec {
    std::vector<LayersRow> rows;
};
// The Layers at the head of the chain in owner's lane. The drawn body with nothing at its head: one This Layer row.
// False: the chain shows no Layers unit.
bool ReadLayers(const Graph& g, uint32_t owner, int lane, LayersSpec* out);
// The rows written at the chain's head: none (or one This Layer row in the drawn body) leaves nothing there; one row is
// its node (a lane's This Layer is `layer`); more rows are a candidate merge, one node per lane (the merge keeps its
// id). A chain with no Layers takes the rows on top of its head. False (graph untouched) for a row out of range, a group
// that is not a source, or a drawn body whose Layers is not shown.
bool WriteLayers(Graph& g, uint32_t owner, int lane, const LayersSpec& spec);

}  // namespace dx5
