// DupliX 2 (design 08; plan F4): the rack made from the code. One rack: the drawn body's expression set upright, a unit
// per call, `|>` between units; the lanes of a Merge and the chains of a Map or an Iterate are racks nested in their
// unit. A chain is named by its container and lane (owner 0: the drawn body). The names are the old core's
// (src/dxg5/rack2.h) where they mean the same; its list of chains and its Merge rack are gone (D40).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dxg6/eval.h"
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
// 08 "Seed": the nodes of a group call's body (ids as RackGroupBody's body gives them) that its Seed changes: Random and
// Weighted Random nodes, nodes whose formulas or text call random(…) / weighted_random(…), and calls of groups with a
// Seed that reach one themselves; containers' insides too. Empty: the Seed reaches nothing (or the node is not a call of
// a group with a Seed). A placement's copy ids also take the Seed but are not counted (08: it "works" when a random
// value changes). Plan G3b1.
std::vector<uint32_t> GroupSeedReaders(const Graph& g, uint32_t groupNode);
// 08 "この Seed はどこにも効きません": false when changing the call's Seed does not change what `g` draws at `ctx`
// (evaluated with two Seeds; copy ids are not compared, what reads them is). False for a node that is not a call of a
// group with a Seed. G3b1 final review M3.
bool GroupSeedChangesDraw(const Graph& g, uint32_t groupNode, const EvalContext& ctx);
// 08 "掛け方が変わったとき": the units of a Map's chain whose way of applying (RackUnit::eachCopy: 「各コピーに」 or
// 「各コピーの中に」) differs between `before` and `after` (a group edited in between: SetGroupBody keeps the ids), in the
// drawn body and in the user's groups' bodies found in both. Units in only one of them are not returned.
struct MapApplyChange {
    std::string group;      // the user's group whose body holds the map ("" the drawn body)
    uint32_t node = 0;      // the unit (that body's id)
    bool eachCopy = false;  // how it applies after
};
std::vector<MapApplyChange> MapApplyChanged(const Graph& before, const Graph& after);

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

// ---- Pick Layer (08 "Pick Layer"; D46): pick(<value>) over the nearest Layers upstream ----
struct PickLayerSpec {
    bool random = false;
    int start = 1;          // In sequence: Start at copy (from 1: offset + 1)
    int seed = 0;           // Random
    std::vector<double> n;  // per Layers row: x count (In sequence) or Chance (Random); 0 allowed
    std::vector<int> keys;  // Random, per row: its key; empty: the rows' places * 16
};
// Its value's fixed shape over the candidates (a row of c layers is c of them): In sequence
// index_table("<candidate numbers, x count each>", offset: start - 1); Random weighted_random("<Chance per candidate>",
// seed: s, rows: "<per row: k, k-(k+c-1), -1 for This Layer or a group>", keys: "<per row, when not the default>").
// Read from the formula the code writes for it (a wire of nodes too). False: no Layers upstream, or not that shape.
bool ReadPickLayer(const Graph& g, uint32_t pickNode, PickLayerSpec* out);
// The rows of the Layers it picks from (the nearest candidate merge upstream, PickCandidates).
bool ReadPickLayerCandidates(const Graph& g, uint32_t pickNode, LayersSpec* out);
// Its value written as that formula. False (graph untouched): no Layers upstream, n (keys) not one per row, a count
// that is not a whole number >= 0, or a Chance < 0.
bool WritePickLayer(Graph& g, uint32_t pickNode, const PickLayerSpec& spec);
// A Pick Layer (In sequence, x 1 per row) right below `after` in its chain. 0 (graph untouched): no Layers upstream.
uint32_t AddPickLayer(Graph& g, uint32_t after);
// The note on a Pick Layer's Order (08 "上書きの見せ方"): "Pick Layer below re-picks every copy" (a Pick Layer
// downstream over the same Layers with no Selection), "Set Layer below sets every copy" (a Set Layer downstream with no
// Selection), else "". target: the unit it points to.
std::string PickLayerOverride(const Graph& g, uint32_t pickNode, uint32_t* target = nullptr);
// The sample line of an In sequence Pick Layer or Set Layer (08 "見本の 1 行"): the first round and the start of the next, by layer
// number from 1, then "(row by row →)" after a Grid or "(copy by copy →)". "" for anything else.
std::string RackLayerSequence(const Graph& g, uint32_t node);
// The Layers of the chain in owner's lane written; origin[i] is the old row new row i was (-1: new). The Pick Layers
// over it follow (08): a new row is x 1 (Random: the others' mean Chance) on the topmost one with no Selection, x 0
// (Chance 0) on the others, with the next free key; when it no longer has two rows they go (the chain joined where they
// were). A second row with no Pick Layer adds one right below the chain's first placement. False (graph untouched,
// why) for a chain with no Layers, origins not one per row, or rows WriteLayers refuses.
bool RackSetLayers(Graph& g, uint32_t owner, int lane, const LayersSpec& spec, const std::vector<int>& origin, std::string* why);

// ---- Set Layer (08 "Set Layer"; plan F4d): set_layer(<value>), the leaves' Layer values (-1 This Layer, 0..7) ----
struct SetLayerRow {
    int layer = 1;  // 1..8, -1 This Layer
    double n = 1;   // x count (In sequence) or Chance (Random)
};
struct SetLayerSpec {
    bool random = false;
    int start = 1;  // In sequence
    int seed = 0;   // Random
    std::vector<SetLayerRow> rows;
};
// The value's fixed shape: In sequence index_table("<layer - 1 per row, x count each>", offset: start - 1); Random
// index_table("<layer - 1 per row>", index: weighted_random("<Chance per row>", seed: s, rows: "<layer - 1 per row>")).
// Read from the formula the code writes for it. False: not a set_layer, or not that shape.
bool ReadSetLayer(const Graph& g, uint32_t node, SetLayerSpec* out);
// False (graph untouched): not a set_layer, no rows, a layer out of range, x count not a whole number >= 1, Chance < 0,
// or (In sequence) two rows of one layer side by side.
bool WriteSetLayer(Graph& g, uint32_t node, const SetLayerSpec& spec);

// ---- edits (08 "操作"; plan F4d): a chain is (owner, lane), a unit its place in RackChainUnits ----
// The kinds "+" offers before unit `at` of the chain: placements (Generate), "set_attr", "orbit", "align_outward",
// "rotate", "scale", "move", "fade", "flatten", "merge", "map", "iterate", "pick_layer" (a Layers upstream),
// "set_layer" (a Merge unit above in the chain), "layers" (the top of a lane or group body with no Layers), and the
// user's groups. Empty where nothing can go (above the drawn body's Layers).
std::vector<std::string> RackAddKinds(const Graph& g, uint32_t owner, int lane, int at);
// A new unit before unit `at` (units.size(): the bottom) in its starting shape: arguments at their defaults; Merge
// merge(ident, ident); Map map(rotate()); Iterate iterate(count: 2, move()); Pick Layer In sequence x 1; Set Layer
// Layer 1 x 1; Layers This Layer. 0: refused (graph untouched, why).
uint32_t RackAddUnit(Graph& g, uint32_t owner, int lane, int at, const std::string& kind, std::string* why);
// The unit goes, and the value nodes only it was wired from (not a named value); what read it reads what it read. A
// lane's Layers goes (the lane takes what comes from above). Refused (graph untouched, why): the drawn body's Layers, a
// text unit, the last unit of a Map, an Iterate or a Merge lane.
bool RackRemoveUnit(Graph& g, uint32_t owner, int lane, int unit, std::string* why);
// Can unit `from` of chain (owner, lane) go to the gap before unit `to` of chain (toOwner, toLane) (units.size(): the
// bottom)? Not the Layers or a text unit, not where it is, not above a drawn body's Layers, not into its own inside, not
// the last unit of a container's chain, not where a wire would cross containers (LinkAllowed), not a Set Layer where no
// Merge unit is above.
bool RackCanDrop(const Graph& g, uint32_t owner, int lane, int from, uint32_t toOwner, int toLane, int to);
// No unit's arguments change. False (graph untouched, why) when RackCanDrop is false.
bool RackMoveUnit(Graph& g, uint32_t owner, int lane, int from, uint32_t toOwner, int toLane, int to, std::string* why);
// A Merge unit's lanes (not a Layers merge: its rows are RackSetLayers'). Add: a new lane `ident` at the bottom.
// Remove: two lanes stay at least. Duplicate: the lane's nodes (their insides too) copied with their arguments and seeds
// right after it, so the copy draws the same (D45-23). False (graph untouched, why) otherwise.
bool RackAddLane(Graph& g, uint32_t mergeNode, std::string* why);
bool RackRemoveLane(Graph& g, uint32_t mergeNode, int lane, std::string* why);
bool RackDuplicateLane(Graph& g, uint32_t mergeNode, int lane, std::string* why);
// 「ここまでをグループにする」: the chain's units from the top down to `unit` (their Layers and insides too) become a
// call of a new group (GroupSelection; an empty name gives group1, group2, ...). False (graph untouched, why) where
// GroupSelection refuses.
bool RackGroupUpTo(Graph& g, uint32_t owner, int lane, int unit, const std::string& name, uint32_t* groupNode, std::string* why);
// The user's group this call uses, copied as <name>_copy (_copy2, ...) for this call alone (05 "グループ").
bool MakeLocalCopy(Graph& g, uint32_t groupNode, std::string* newName);
// How many calls of the user's group there are: in the drawn body and in the other groups' bodies (08 "ほかに N か所で
// 使用中" is this minus 1).
int RackGroupUses(const Graph& g, const std::string& name);

// ---- the values' fields (08 "値の欄"; plan F4e) ----
struct RackValue {
    std::string text;      // "5", "0.5", "On", "ƒ @index * 15", "ƒ tilt"
    int macro = 0;         // MacroColourCode of the macro that colours it; 0 none
    std::string name;      // that macro's name, shown faint ("Spread"; "M3" when it has none)
    bool formula = false, field = false;
    bool editable = true;  // false for a formula (a click opens it)
};
// Input `input` of `node` (axis 0..2: a vector's row; -1 the whole input; "#level": a Map's level) as the rack shows it,
// at ctx's time: a constant; one macro (its value, colour and name); a formula (its value, ƒ, the colour of its one
// macro); a field (ƒ and its formula); a named value (ƒ and its name).
RackValue RackValueOf(const Graph& g, uint32_t node, const std::string& input, int axis, const EvalContext& ctx);
// The field's (row's) formula with its macros written as their names ("Spread / 100"; "M3" without a name).
std::string RackFormulaShown(const Graph& g, uint32_t node, const std::string& input, int axis = -1);
// A formula as typed in a field ("Spread / 100", "M3 / 100") with the macros as the code names them ("m3 / 100"): the
// macros' names (longest first) and their M3 / I2 / F3M1 tags.
std::string RackFormulaTyped(const Graph& g, const std::string& text);
// Text typed into a field (a vector's row "rotation.z"; a Map's "#level"): a number or a formula of numbers is the value;
// any other formula is the input's formula (a row: the whole input as vec(x, y, z) with the other rows as they are).
// "#level" takes a whole number from 1 or "leaves". Refused (graph untouched, why) for a formula that does not read,
// an unknown name, or a field into a single value.
bool RackSetValueText(Graph& g, uint32_t node, const std::string& input, const std::string& text, std::string* why);

// ---- Selection (08 "Selection"; plan F4c): a unit's `selection` formula in a fixed shape, as rows ----
enum class SelKind { Index, Every, Random, Position };
enum class SelMode { Add, Intersect, Subtract };  // OR, AND, AND NOT with the rows above (the first row's is unused)
struct SelRow {
    SelKind kind = SelKind::Index;
    SelMode mode = SelMode::Intersect;
    bool invert = false;
    std::string indices = "1";  // Index: copy numbers from 1, "1, 3, 5", "10-20"
    int every = 2, start = 1;   // Every: @index % every == start - 1
    double percent = 50;        // Random: random(seed:) < percent / 100
    int seed = 0;               // Random (D47: 0 or more)
    int axis = 0;               // Position: 0 x, 1 y, 2 z; lo <= @position.<axis> <= hi
    double lo = 0, hi = 0;
};
struct SelectionSpec {
    std::vector<SelRow> rows;  // empty: all
    bool broken = false;       // not the fixed shape: shown as its formula
    std::string formula;
};
// The fixed shape (code numbers from 0): Index items `@index == k` or `@index >= a && @index <= b` joined by ||; Every
// `@index % e == s`; Random `random(seed: s) < p` (`random()` for seed 0); Position `@position.x >= lo && @position.x
// <= hi`; Invert `!(…)`; the rows folded from the left by ||, && and `&& !(…)`. Read from the formula the code writes
// for the input (a wire of nodes too).
SelectionSpec ReadSelection(const Graph& g, uint32_t node);
// Its formula written (empty rows: the default, all). False (graph untouched): no selection input, or a row it cannot
// write (indices that do not read, every < 1, start < 1, seed < 0, an axis out of range).
bool WriteSelection(Graph& g, uint32_t node, const SelectionSpec& spec);
// "All", "Index of circle = 1, 3 and Random 50%", "... and 2 more"; broken: "ƒ <formula>"
std::string SelectionSummary(const Graph& g, uint32_t node);
// The name of the placement that made the level the unit writes ("circle", "grid"); "copy" when none is known.
std::string SelectionNoun(const Graph& g, uint32_t node);
// A Selection that is a named value's name (`sel = …;`, a wire from its Expression node too) is read and written
// through that value: writing one changes every unit that reads it. 0: no other unit's Selection reads the same value;
// else 1, 2, ...: the shared values numbered by their nodes' ids.
int SelectionShared(const Graph& g, uint32_t node);
// The shared value's formula copied into this unit's own Selection (the others keep reading the value). False (graph
// untouched) when it is not shared.
bool MakeSeparate(Graph& g, uint32_t node);

}  // namespace dx5
