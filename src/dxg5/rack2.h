// DupliX 2: the rack made from the code's chains (design 08). This part: the Layers unit (08 "Layers"; 04 "pick and
// Layers"; D28, D30). The Layers is only the candidates' merge feeding the chain's top placement; which copy draws
// which candidate is a Pick Layer's (pick(..., from: <the merge's key>)), not the Layers'.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg5/graph.h"

namespace dx5 {

// One candidate row: a layer row layer(k, count: c), or a left chain's row (`chain |> points(1)`).
struct LayersRow {
    int layer = -1;     // -1 This Layer, 1..8 (a chain's row: unused)
    int count = 1;      // a layer row of count 2 or more spreads over that many layers (design 04)
    std::string chain;  // a left chain's name (the key of the node that ends it), or ""
};
struct LayersSpec {
    std::vector<LayersRow> rows;  // empty, or one This Layer row: the geometry null
};

// The Layers of the chain whose top placement is topPlacement: the merge feeding its geometry, each input a
// layer(k, count: c) with constant arguments or a chain |> points(1); a lone layer(k) there reads as one row; nothing
// there is one This Layer row. False: not that shape (a text unit).
bool ReadLayers(const Graph& g, uint32_t topPlacement, LayersSpec* out);
// Writes the rows into the merge feeding topPlacement's geometry: the same merge node when there is one (its key
// stays, so a from: on it stays), else a new one keyed "layers" (UniqueKey). The old rows' layer and points nodes
// go; a left chain stays. No rows, or one This Layer row: the merge goes and the geometry is null. No pick is added
// or changed (a Pick Layer is its own unit). False when topPlacement is not a placement with a geometry input, or
// its geometry is something else than Layers (it is not overwritten).
bool WriteLayers(Graph& g, uint32_t topPlacement, const LayersSpec& spec);

// ---- Selection (08 "Selection"): a Set unit's list of conditions, counted on the copies of the level it writes ----
enum class SelKind { Index, Every, Random, Position };
enum class SelMode { Add, Intersect, Subtract };  // OR, AND, AND NOT with the rows above (the first row's is unused)
struct SelRow {
    SelKind kind = SelKind::Index;
    SelMode mode = SelMode::Intersect;
    bool invert = false;
    std::string indices = "1";  // Index: copy numbers from 1, e.g. "1, 3, 5", "10-20"
    int every = 2, start = 1;   // Every: index % every == start - 1
    double percent = 50;        // Random: random() < percent / 100
    int seed = 1;               // Random: the Random node's salt (1 or more)
    int axis = 0;               // Position: 0 x, 1 y, 2 z; lo <= position.axis <= hi
    double lo = 0, hi = 0;
};
struct SelectionSpec {
    std::vector<SelRow> rows;  // empty: all (the input unwired)
    bool broken = false;       // the nodes are not the fixed shape: shown as formula
    std::string formula;
};
// The fixed shape: per row "condition -> (Invert: NOT) -> Boolean Math with the rows above", folded from the left,
// constants on the right, in a Frame labelled Selection. Intersect with Invert is the same nodes as Subtract: it
// reads as Subtract.
SelectionSpec ReadSelection(const Graph& g, uint32_t setNode);
// Writes the block (made anew; when other Sets take the same block, they take the new one too). Rows empty: the
// input unwired and the block gone. False (graph untouched): no selection input, or a row it cannot write.
bool WriteSelection(Graph& g, uint32_t setNode, const SelectionSpec& spec);
// "All", "Index of circle = 1, 3, 5 and Random 50%", "... and 2 more"; broken: "ƒ <formula>"
std::string SelectionSummary(const Graph& g, uint32_t setNode);
// The name of the placement that made the level the Set writes ("circle", "grid"); "copy" for the leaves or none.
std::string SelectionNoun(const Graph& g, uint32_t setNode);
// 0: the block is this Set's alone; else a number (1, 2, ...) shared by every Set that takes the same block.
int SelectionShared(const Graph& g, uint32_t setNode);
// The block copied for this Set alone (the others keep the old one). False when it is not shared or broken.
bool MakeSeparate(Graph& g, uint32_t setNode);

// ---- Pick Layer (08 "Pick Layer"; D28): pick(<value>, from: <the Layers merge>), its rows the Layers' rows ----
struct PickLayerSpec {
    bool random = false;
    int start = 1;          // In sequence: Start at copy (1-based; the table's offset + 1)
    int seed = 0;           // Random
    std::vector<double> n;  // per Layers row: x count (In sequence) or Chance (Random); 0 is allowed
    std::vector<int> keys;  // Random, per Layers row: its key number (D24); empty: the rows' places (row * 16)
};
// The value's fixed shape over the Layers' candidates (a layer(k, count: c) row is c of them, spread alike):
// In sequence index_table("<candidate numbers, x count each>", offset: start - 1); Random
// weighted_random("<Chance per candidate>", seed:, rows: "<k, k-(k+c-1), 0 for a chain, per row>", keys: "<per row>").
// False: not a pick from a Layers merge, or not the shape (the unit shows its value as a formula).
bool ReadPickLayer(const Graph& g, uint32_t pickNode, PickLayerSpec* out);
bool ReadPickLayerCandidates(const Graph& g, uint32_t pickNode, LayersSpec* out);
// False (graph untouched) when it is not a pick from a Layers merge, or the rows are not the Layers' count.
bool WritePickLayer(Graph& g, uint32_t pickNode, const PickLayerSpec& spec);
// A new Pick Layer (In sequence, x 1 per row) right after `after` in its chain: what read `after` reads it.
// Its key is <the chain's head>_pick. 0: refused.
uint32_t AddPickLayer(Graph& g, uint32_t after, const std::string& layersKey);
// The note on a Pick Layer's Order (08): "Pick Layer below re-picks every copy" (a Pick Layer downstream, same
// from:, no Selection), "Set Layer in Merge sets every copy" (a Set Layer downstream, no Selection), else "".
std::string PickLayerOverride(const Graph& g, uint32_t pickNode, uint32_t* target = nullptr);
// The visible cycle and the start of its repeat for a sequential allocation.
std::string RackLayerSequence(const Graph& g, uint32_t node);

// ---- Set Layer (08 "Set Layer", 04 "Set Layer"): the Merge rack's unit, on the outermost level (D29) ----
struct SetLayerRow {
    int layer = 1;  // 1..8, -1 This Layer
    double n = 1;   // x count (In sequence) or Chance (Random)
};
struct SetLayerSpec {
    bool random = false;
    int start = 1;
    int seed = 0;
    std::vector<SetLayerRow> rows;
};
// set_source(index_table("<layer - 1, x count each>", offset: start - 1)) or
// set_source(index_table("<layer - 1 per row>", index: weighted_random("<Chance>", seed:, rows: "<layer per row>")))
bool ReadSetLayer(const Graph& g, uint32_t setSource, SetLayerSpec* out);
bool WriteSetLayer(Graph& g, uint32_t setSource, const SetLayerSpec& spec);

// ---- the model (08 "作り"): the |> chains into the Merge (or the Output), one unit per step, kinds by depth ----
struct RackField {
    std::string input;  // the input's name
    int axis = -1;      // a vector input: a row per axis
    std::string label;
    bool selection = false;
};
struct RackUnit {
    enum Kind { Layers, Placement, Call, Group, Merge, Text } kind = Call;
    uint32_t node = 0;   // the call's node; Layers: the top placement; Merge: the merge; Text: the step's node
    std::string name;    // "Grid", "Rotate", "Pick Layer", "Set Layer", "Set Block", a user group's name; Text: ""
    int depth = 0;       // DepthChange (+1.., 0, -1)
    std::string text;    // Text: the step's name; Set Block: its body's code; Flatten: its levels
    std::vector<RackField> fields;
    bool canOpen = false;                      // Group: its body can be shown
    std::vector<std::vector<RackUnit>> lanes;  // Merge: each lane's units (08 "並べてつなぐ")
};
struct RackChainV2 {
    std::string name;    // its Label, else "<the last placement> of <the source>"
    std::string usedIn;  // "used in <chain>" when another chain's Layers takes it
    std::vector<RackUnit> units;
    bool merge = false;  // the Merge rack (last, always): from the Merge to the Output
};
std::vector<RackChainV2> RackModel(const Graph& g);
// The units of a group's body when it is a chain (08 "ユニットの中身を見る").
std::vector<RackUnit> RackGroupBody(const Graph& g, uint32_t groupNode, Graph* body = nullptr);
// The statement the code view writes for a node's step (a chain's whole |> line when the step is inside one): what a
// text unit shows (08 "作り").
std::string RackStepCode(const Graph& g, uint32_t node);

// ---- edits (08 "操作"): chain is an index into RackModel (the last is the Merge rack) ----
// The kinds "+" offers: placements, Set units, "flatten", "merge" and "pick_layer" (chains),
// "set_layer" (the Merge rack), and the user's G -> G groups.
std::vector<std::string> RackAddKindsV2(const Graph& g, int chain);
int RackAddChainV2(Graph& g);
bool RackSetChainNameV2(Graph& g, int chain, const std::string& name);
// The chain leaves the Merge (its input unwired; the others keep their letters) or the Output, and its nodes go
// with the values only they read. Refused for the Merge rack and for a chain that is a row of another's Layers.
bool RackRemoveChainV2(Graph& g, int chain, std::string* why);
// A new unit before unit `at` (units.size(): the bottom). Layers stay at the top with a placement right below them.
// Its key is <the chain's head>_<kind>. A "merge" unit starts with two Points lanes.
// The Merge rack makes the Merge node first when the graph has none. 0: refused (why).
uint32_t RackAddUnit(Graph& g, int chain, int at, const std::string& kind, std::string* why);
// The unit's nodes go; what read it reads what it read. The Layers and text units are refused.
bool RackRemoveUnit(Graph& g, int chain, int unit, std::string* why);
// Drag: unit `from` to the gap before unit `to` (units.size(): the bottom). No argument of any unit changes.
bool RackCanDrop(const Graph& g, int chain, int from, int to);
bool RackMoveUnit(Graph& g, int chain, int from, int to, std::string* why);
// The Layers rows written; origin[i] is the old row new row i was (-1: new). The chain's Pick Layers follow (08):
// a new row is x 1 (Random: the others' mean Chance) on the topmost Pick Layer with no Selection, x 0 on the others;
// a second row added with no Pick Layer in the chain adds one right after the top placement.
bool RackSetLayers(Graph& g, int chain, const LayersSpec& spec, const std::vector<int>& origin, std::string* why);
// A Merge unit's lanes: a new one (Points, Count 1) at the bottom; one removed (two stay at least).
bool RackAddLane(Graph& g, int chain, int unit, std::string* why);
bool RackRemoveLane(Graph& g, int chain, int unit, int lane, std::string* why);
// A lane's nested Merge can be addressed by its node.
bool RackAddLane(Graph& g, uint32_t node, std::string* why);
bool RackRemoveLane(Graph& g, uint32_t node, int lane, std::string* why);
// The user's group this call uses, copied under a new name for this call alone (05 "group": Make Local Copy).
bool MakeLocalCopy(Graph& g, uint32_t groupNode, std::string* newName);

}  // namespace dx5
