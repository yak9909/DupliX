// DupliX 2 (design v5, 8.3, 14, 15): the editor's operations on a graph. The editor's views (nodes, rack, code)
// call only these, and so do the tests (RunScript), so what a test drives is what the user drives.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang_ast.h"

namespace dx5 {

// A macro whose value must be set in After Effects together with the graph (in the same undo step).
struct MacroWrite {
    MacroKind kind = MacroKind::Float;
    int k = -1;  // zero-based in its family
    double value = 0;
    Vec3 value3;
};

uint32_t AddNodeAt(Graph& g, const std::string& type, double x, double y);
// The selected nodes and their internal wires in the graph's saved format. Output and frame sockets stay behind.
std::string CopyNodes(const Graph& g, const std::vector<uint32_t>& ids);
// Adds fresh nodes and reconnects their internal wires, centring their positions at (cx, cy).
std::vector<uint32_t> PasteNodes(Graph& g, const std::string& text, double cx, double cy, std::string* why);
// Removes the node, the wires from it, and (an Each zone) the nodes inside it.
// A caller that reconnects wires can defer view-part cleanup until the reconnection is complete.
bool RemoveNode(Graph& g, uint32_t id, bool tidyViewParts = true);
// A Merge's next free input after its last wired one ("c" when a and b are wired; "" when z is taken: Rack design
// 6.5 1). Removing one unwires it: the others keep their letters, so their elements' ids.
std::string MergeAddInput(Graph& g, uint32_t merge);
bool MergeRemoveInput(Graph& g, uint32_t merge, const std::string& input);
// A Choose's next free input after its last wired one ("in2" when in0 and in1 are wired; "" when in15 is taken), and
// unwiring one (the others keep theirs: an input's number is its key, Rack design 4.4).
std::string ChooseAddInput(Graph& g, uint32_t choose);
bool ChooseRemoveInput(Graph& g, uint32_t choose, const std::string& input);
// A new Macro (or Int Macro) node for macro k+1 at (x, y), also when one exists (Rack design 6: Input > Macro > M3,
// a macro dragged from the Macros panel onto the canvas). Its key is m3, else m3_2, ... 0 for k out of range.
uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y);
uint32_t PlaceMacroNodeK(Graph& g, MacroKind kind, int k, double x, double y);
bool MoveNode(Graph& g, uint32_t id, double x, double y);
// The whole or component link at this input, including when it is unwired. Null if the input is missing.
Link* InputLink(Graph& g, uint32_t to, const std::string& input);
// Feeds `input` of `to` from `output` of `from` (replacing what fed it). Refused (with why) for a type that does
// not fit, a field into an input that takes single values, or a loop.
bool Connect(Graph& g, uint32_t from, int output, uint32_t to, const std::string& input, std::string* why);
// Whether the input can show vector component rows when it has no whole wire.
bool SupportsVectorRows(const Graph& g, const Node& n, int k);
// Whether the output is Float or Int, including scalar results inferred for Math.
bool IsScalarOutput(const Graph& g, uint32_t node, int output);
bool ShowsRows(const Graph& g, const Node& n, int k);
bool Disconnect(Graph& g, uint32_t to, const std::string& input);
// Replace the supplied Euler components and remove their wires. The input is untouched on refusal.
bool SetRotationParts(InputSlot& input, const std::array<std::optional<double>, 3>& constants);
// Sets an unwired value (the wire is taken off). Structural inputs are rounded, choices kept in range.
bool SetConst(Graph& g, uint32_t id, const std::string& input, double v);
// A value typed into an input field (design v5 8.3): a number or a formula of numbers only ("360 / 12") is set as
// the value; a formula with names is refused ("a formula goes in an Expression node").
bool SetConstText(Graph& g, uint32_t id, const std::string& input, const std::string& text, std::string* why);
// An Expression node's formula, applied on commit (design v5 8.3). Refused (graph untouched, why = "line L col C:
// ...") when it does not read. Inputs follow the formula's unknown names (kept by name with their wires and values,
// the others go); wires from its outputs follow the outputs' names (an output that goes takes its wires); a
// random() without a salt gets one written into the text.
bool SetFormula(Graph& g, uint32_t exprNode, const std::string& text, std::string* why);
// An Expression's macros (m3, i2 in its formula) that have no input yet: an input each, wired to a Macro node of its
// own (Rack design 5). Reuses the nearest unconnected matching Macro node in place, or adds one at its left.
// An input the user unwired is kept as it is. False when nothing changed.
bool WireExprMacros(Graph& g, uint32_t exprNode);
// WireExprMacros for every Expression of the graph and its groups' bodies (a graph read or lowered).
void WireAllExprMacros(Graph& g);
// "Connect Expression": a new Expression node (formula 0) to the input's left, wired into it.
bool ConnectExpression(Graph& g, uint32_t id, const std::string& input);
// A math node's operator (design v5 6.2). Its wires stay; those on inputs the operator does not use stop counting.
bool SetMathOp(Graph& g, uint32_t id, const std::string& op, std::string* why);
// Why a value of type `from` cannot go into this input ("" when it can): a math node's input takes what its operator
// takes ("a of rot_apply is a Rotation: an Int cannot go in").
std::string LinkRefusal(const Graph& g, uint32_t id, const std::string& input, Type from);
// Wires Macro k+1 (or Int Macro k+1) into the input (one Macro node per macro, shared).
bool LinkMacro(Graph& g, uint32_t id, const std::string& input, bool isInt, int k);
bool LinkMacroK(Graph& g, uint32_t id, const std::string& input, MacroKind kind, int k);
// "Expose" (design v4 3): a free macro of the input's kind takes the input's value now (returned in
// `write`), the input's name and its slider range, and is wired in. False for a choice, a wired input, or no free
// macro.
bool Expose(Graph& g, uint32_t id, const std::string& input, MacroWrite* write);
bool RenameMacro(Graph& g, bool isInt, int k, const std::string& name);
bool RenameMacroK(Graph& g, MacroKind kind, int k, const std::string& name);
bool SetMacroRange(Graph& g, bool isInt, int k, double lo, double hi);
bool SetMacroRangeK(Graph& g, MacroKind kind, int k, double lo, double hi);
// The lowest macro no node reads and that has no name, or -1.
int FreeMacro(const Graph& g, bool isInt);
// Bits of the macros / layers the graph reads.
uint32_t UsedMacros(const Graph& g);
uint32_t UsedIntMacros(const Graph& g);
uint32_t UsedMacrosK(const Graph& g, MacroKind kind);
uint32_t UsedLayers(const Graph& g);
// Bits of the macros that have a Macro / Int Macro node in this graph (wired or not): the panel lists them.
uint32_t MacroNodeBits(const Graph& g, bool isInt);
uint32_t MacroNodeBitsOf(const Graph& g, MacroKind kind);
// Is this output a field (a value per element)?
bool IsField(const Graph& g, uint32_t node, int output);

// The macros no node reads and no Macro node stands for that have a name (the Macros panel folds them under "unused": design v5 4.4).
std::vector<int> UnusedNamedMacros(const Graph& g, MacroKind kind);
inline std::vector<int> UnusedNamedMacros(const Graph& g, bool isInt) { return UnusedNamedMacros(g, ScalarMacroKind(isInt)); }
// Why Expose cannot pick a macro ("" when it can).
std::string ExposeRefusal(const Graph& g, MacroKind kind);
inline std::string ExposeRefusal(const Graph& g, bool isInt) { return ExposeRefusal(g, ScalarMacroKind(isInt)); }

// An Expression node made into one Math node per operation, and back (design v5 8.3).
bool ExpandExpression(Graph& g, uint32_t exprNode);
// The nodes (Math, Expression, attribute reads) become one Expression node; each of their outputs used outside them
// is one of its outputs (one line each).
bool CollapseToExpression(Graph& g, const std::vector<uint32_t>& nodes);

// ---- the user's groups (design v5 12, 12.1; dx5_edit_groups.cpp) ----
// "Copy for Myself": a built-in group's definition copied into the graph as grid_copy, grid_copy_2, ...; the node
// becomes that group (same key: the same elements and ids).
bool CopyGroupForSelf(Graph& g, uint32_t node, std::string* newName);
// Ctrl+G: the nodes become one group node (wires from outside are its inputs, wires to outside its outputs). An
// empty name gives group1, group2, ...
bool GroupSelection(Graph& g, const std::vector<uint32_t>& nodes, const std::string& name, uint32_t* groupNode);
// A user's group node back into its nodes (the definition goes when nothing else uses it).
bool UngroupNode(Graph& g, uint32_t node);
// "Make Group" on an Expression node: a group of its own holding it.
bool ExpressionToGroup(Graph& g, uint32_t exprNode, std::string* name);

// ---- editing inside (design v5 8.3, 12.1): Tab opens an Expression node or a group ----
// The inside of an Expression node: a param node per input, the formula's lines as math and input nodes, a
// group_output node whose inputs are its outputs (by name). Only formula nodes may be added inside.
bool OpenExpression(const Graph& g, uint32_t exprNode, Graph* inside);
// The inside written back as the node's formula (SetFormula: its wires kept by name). False (why) when the inside
// holds a node a formula cannot say.
bool CloseExpression(Graph& g, uint32_t exprNode, const Graph& inside, std::string* why);
// A user's group's body replaced (its inputs and outputs found again; its nodes' inputs follow by name). False for a
// built-in group or a body that has no group_output.
bool SetGroupBody(Graph& g, const std::string& name, const Graph& body, std::string* why);

// The code view's Apply: the graph read from `code` (keys kept from `g`). On failure `g` is untouched.
bool ApplyCode(Graph& g, const std::string& code, std::vector<Diag>* errors, std::vector<Diag>* notes);

// ---- presets ----
struct Preset {
    Graph graph;
    std::vector<MacroWrite> macros;  // the macro values that go with it
};
// The graph a new instance starts with: a 5 x 5 grid; Count (Int Macro 1), Spacing (Macro 2), Scale (Macro 3, a
// percent, into a Set Scale).
// The effect's defaults (Int Macro 1 = 5, Macro 2 = 100, Macro 3 = 100) are its values, so it draws as it is.
Preset DefaultPreset();
Preset CirclePreset();
struct PresetInfo {
    const char* name;
    Preset (*make)();
};
const std::vector<PresetInfo>& Presets();
// The effect's defaults: Macro 1..32 (5, 100, 100, then 0: Macro 1-3 keep P1's defaults) and Int Macro 1..32 (5, 0...).
double MacroDefault(int k);
int64_t IntMacroDefault(int k);
Vec3 Float3MacroDefault(int k);

// ---- scripts (tests, and the editor's test hook) ----
// One command per line:
//   clear | preset <name> | add <Type> <x> <y> [as <alias>] | remove <n> | move <n> <x> <y>
//   wire <from> <to> | unwire <to> | set <n> <input> <value> | expr <n> <input> <formula>
//   link <n> <input> <macro> | unlink <n> <input> | expose <n> <input>
//   name <macro> <name> | range <macro> <lo> <hi> | value m<k>|i<k> <v> | value f3m<k> <x> <y> <z>
//   code ... end (the lines between applied as code)
// <macro> is m<k>, i<k>, or f3m<k>.
// <n> is an alias, a key or a node id; inputs use current socket names. '#' starts a comment.
bool RunScript(Graph& g, const std::string& script, std::vector<MacroWrite>* writes, std::string* error);

// ---- the rack view (design v5 14; dx5_rack.cpp) ----
// A row is one G -> G function; top to bottom is the |> chain (the top row acts first). A node with more than one
// geometry input (Merge, Place) has its first input's chain above it and each further input's chain under it,
// indented (a branch).
struct RackRow {
    uint32_t node = 0;
    int depth = 0;               // indent (branches of a node with more than one geometry input)
    bool collapsedGraph = false; // the part from here up is not a tree (an output used twice): one row that opens the node view
    uint32_t branchOf = 0;       // the first row of a branch: the node it feeds, and its input
    std::string branchInput;
};
// From the Output up its geometry inputs, upstream first; the Output is the last row. Empty when there is no Output.
std::vector<RackRow> RackRows(const Graph& g);
// The types "+ Add" offers: a geometry in its first geometry input, one output, a geometry (Set nodes, Delete,
// Repeat, the built-in groups with an geometry input, the user's such groups).
std::vector<std::string> RackAddTypes(const Graph& g);
// A node of `type` put into `input` of `consumer` (it takes what fed that input; its first geometry input is fed with
// it). Its key follows the chain's head (design v5 14: <head>_<type>). Returns its id, or 0 (why).
uint32_t RackInsertInto(Graph& g, uint32_t consumer, const std::string& input, const std::string& type, std::string* why);
// The same, right after `node` (into the one input its output feeds).
uint32_t RackInsertAfter(Graph& g, uint32_t node, const std::string& type, std::string* why);
// The row taken out: what fed its first geometry input now feeds where its output went (the Output cannot go).
bool RackRemove(Graph& g, uint32_t node, std::string* why);
// The row swapped with the one above (dir -1) or below (dir +1) in its chain.
bool RackMove(Graph& g, uint32_t node, int dir, std::string* why);
// "On:" (design v5 20.4.1): does the node take a level (Set nodes, Store, Capture, Delete, Each)?
bool TakesLevel(const Graph& g, const Node& n);
struct RackLevel {
    std::string ref;    // "" (Auto: the outermost), "leaves", or a placement's key
    std::string label;  // "Auto (Grid)", "Grid", "Each copy"
};
// The node's choices: Auto, the placements upstream (outermost first), Each copy.
std::vector<RackLevel> RackLevels(const Graph& g, uint32_t node, bool pickFrom = false);
// What the node's "On:" shows ("Auto (Grid)", "Grid", "Each copy"; "? <ref>" when the ref is not upstream).
std::string RackLevelLabel(const Graph& g, uint32_t node, bool pickFrom = false);
bool SetLevel(Graph& g, uint32_t node, const std::string& ref, std::string* why);

// ---- the Rack (Rack design 2, 3): duplications in a list, each a column of parts built from existing nodes ----
// A duplication: a chain of geometry nodes ending in the Merge before the Output (one per Merge input, a..z), or the
// whole chain when there is no Merge. Its name: the label on its top node, else "<arrangement> of <source>".
struct RackChain {
    uint32_t last = 0;   // its bottom node
    uint32_t into = 0;   // what it feeds (the Merge, or the Output) ...
    std::string input;   // ... through this input
    std::string name;
    bool named = false;  // the user named it
};
std::vector<RackChain> RackChains(const Graph& g);
// A part: a fixed pattern of nodes (Rack design 3.2), found top to bottom; nodes that match no pattern are one
// "nodes" part. "layer" (the source) is first in a duplication: with nothing in the top arrangement's geometry, This Layer.
struct RackPart {
    std::string kind;            // layer, grid, circle, line, polar, sphere, fibonacci, point, rotate, scale, move, fade, assign, pick, nodes
    std::vector<uint32_t> nodes; // every node of the part (top to bottom; a Set part's Expression after it)
    uint32_t main = 0;           // the node the part shows: the arrangement, the Set node
    uint32_t expr = 0;           // a Set part's Expression (its inputs are the fields)
    int bracket = 0;             // inside a Pick's bracket: 1 first, 2 inside, 3 last, 4 the only one
    uint32_t pick = 0;           // a Set part in a bracket: the Pick's Expression (feeds its selection input); a "pick" part: 0
    uint32_t bottom = 0;         // the part's last node on the chain (an arrangement's folded orbit; 0: a pick or the layer)
};
// The parts of duplication `chain` (index into RackChains), or of the Merge (-1: what acts on them all).
std::vector<RackPart> RackParts(const Graph& g, int chain);
// What "+" offers (the parts' kinds, Rack design 2.2).
std::vector<std::string> RackAddKinds();
// A part of `kind` put before part `at` (-1: at the bottom). Its nodes' keys follow the chain (<head>_<kind>).
// Returns its main node, or 0 (why).
uint32_t RackAddPart(Graph& g, int chain, int at, const std::string& kind, std::string* why);
// The part taken out (its nodes go; what fed it feeds what it fed). The layer stays.
bool RackRemovePart(Graph& g, int chain, int part, std::string* why);
// The part swapped with the one above (dir -1) or below (+1). The layer stays first.
bool RackMovePart(Graph& g, int chain, int part, int dir, std::string* why);
// A new duplication (This Layer and a Grid) into the Merge (made when there is none). Returns its index.
int RackAddChain(Graph& g);
bool RackSetChainName(Graph& g, int chain, const std::string& name);

// ---- Orbit and Pick (Rack design 3, 2.5) ----
// The orbit folded into a placement (Rack design 3): right after it, no Selection, its level default or the
// placement's. 0: none. (Plan C's rack uses it too.)
uint32_t FoldedOrbit(const Graph& g, uint32_t placement);
// Sets one axis (0..2) of the folded orbit's rotation; adds the orbit right after the placement when there is none
// (key <head>_orbit). Never removes it here (plan C: on release, when all three are constant 0).
bool RackSetOrbit(Graph& g, uint32_t placement, int axis, double degrees);
// A Pick: an Index (level: the nearest arrangement above) into an Expression whose Bool feeds the selection input of the Set
// parts under it, up to the next arrangement, Pick or other part (the bracket). "+ Pick" with no Set part under it
// is refused; a Pick does not move; taking it out frees its parts. Moving a Set part across the Pick takes it in or
// out; a part's place decides its bracket.
struct RackPick {
    int mode = 0;       // 0 Every N (a = N, b = start), 1 Random % (a = percent, seed), 2 First N (a), 3 Range (a..b)
    double a = 2, b = 0;
    uint64_t seed = 0;
};
bool RackSetPick(Graph& g, int chain, int part, const RackPick& pick);
bool RackPickOf(const Graph& g, int chain, int part, RackPick* pick);
// The unit a Pick counts: "copy" when the nearest arrangement above holds the layer itself, else that arrangement's
// content ("ring" for a Circle's, "grid" for a Grid's ...).
std::string RackUnitNoun(const Graph& g, int chain, int part);

// ---- the Layer part (Rack design 4.5): the source at the top of a duplication ----
// Its nodes: Layer nodes (count 1) into a Choose (in0, in1, ... in order) in the top arrangement's geometry, whose index
// is an Index Table (index unwired: In sequence) or a Weighted Random (Random). Nothing in geometry: This Layer.
struct RackLayerRow {
    int layer = -1;  // -1 This Layer, 1..8
    double n = 1;    // In sequence: how many in a row (x); Random: Chance
    int key = -1;    // Random: the row's Choose input (in<key>), kept when other rows go or come, so only its own
                     // copies change (Rack design 4.4); -1: the next free one
};
struct RackLayerSpec {
    bool random = false;
    int start = 1;  // In sequence: the copy the order starts at (1-based; the table's offset + 1)
    int seed = 0;   // Random
    std::vector<RackLayerRow> rows;  // empty, or one This Layer x 1: no nodes (the geometry empty)
};
// False when the top is not a Layer part (other nodes there: a "nodes" part).
bool RackLayer(const Graph& g, int chain, RackLayerSpec* out);
// The Layer part made anew from the rows (its old nodes go). In sequence: the Choose takes each layer once, in the
// order they first show, and the table lists the rows' copies; Random: an input and a weight per row.
bool RackSetLayer(Graph& g, int chain, const RackLayerSpec& spec);
// The order's first round and the next one's start as 1-based layer numbers: "1 1 2 3 3 3 │ 1 1 2 …" ("" Random).
std::string RackLayerPreview(const RackLayerSpec& spec, int copies);
// A "nodes" top made an In sequence Layer part of the Layer nodes it reads (each x 1).
bool RackResetToSimple(Graph& g, int chain);
// The Assign Layers part (Rack design 4.5.1, kind "assign"): a Set Source on the leaves under an arrangement, from an
// Index Table of layer numbers (In sequence: the copy's number; Random: its index from a Weighted Random). It picks
// the layer of every copy made so far: its place in the rack decides the unit. The same rows as the Layer part.
bool RackAssign(const Graph& g, int chain, int part, RackLayerSpec* out);
bool RackSetAssign(Graph& g, int chain, int part, const RackLayerSpec& spec);

// ---- the values' fields (Rack design 2.3) ----
struct RackValue {
    std::string text;   // "5", "0.5", "ƒ index * 15" (a value that differs per copy)
    int macro = 0;      // the macro that colours it: 1..32 (Macro), 101..132 (Int Macro); 0 none
    std::string name;   // that macro's name, shown faint ("Spread"; "M3" when it has none)
    bool formula = false, field = false;
    bool editable = true;  // false for a formula (a click opens it)
};
// Input `input` of `node` (axis 0..2: a vector's row; -1 the whole input) as the rack shows it, at ctx's time.
RackValue RackValueOf(const Graph& g, uint32_t node, const std::string& input, int axis, const EvalContext& ctx);
// An Expression's formula with its macro inputs written as the macros' names ("Spread / 100").
std::string RackFormulaShown(const Graph& g, uint32_t exprNode);
// A formula as typed in a rack field ("Spread / 100", "M3 / 100") with the macros as the code names them ("m3 / 100").
std::string RackFormulaTyped(const Graph& g, const std::string& text);
// Text typed into a rack field (Rack design 2.6): a number (or a formula of numbers) is the value; a formula of macros
// is an Expression node wired into the input (or the vector's row, "count.x"), its macros wired too. A name that is no
// macro is refused (the graph untouched).
bool RackSetValueText(Graph& g, uint32_t node, const std::string& input, const std::string& text, std::string* why);
// The colour code for a one-based macro number.
constexpr int MacroColourCode(MacroKind kind, int number)
{
    return 100 * static_cast<int>(kind) + number;
}
constexpr int MacroColourCode(bool isInt, int number) { return MacroColourCode(ScalarMacroKind(isInt), number); }
// A macro's colour (0xRRGGBB), one of 8 fixed by its number (not its name): 1, 9, 17 ... and 101 alike.
uint32_t MacroColour(int macro);

}  // namespace dx5
