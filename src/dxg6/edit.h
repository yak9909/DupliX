// DupliX 2 (design 05, 07, 09; plan F1): the editor's operations on a graph. The editor's views (nodes, macros, code)
// call only these, and so do the tests (RunScript), so what a test drives is what the user drives. The names and
// arguments are the old core's (src/dxg5/edit.h), so the editor switches by its #include (plan G).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/graph.h"
#include "dxg6/lang_ast.h"

namespace dx5 {

inline constexpr int kNodeWidth = 200;
inline constexpr int kNodeTitleHeight = 22;
inline constexpr int kNodeRowHeight = 20;
inline constexpr int kNodeColumnStep = kNodeWidth + kNodeRowHeight;
constexpr int NodeCardHeight(int rows) { return kNodeTitleHeight + rows * kNodeRowHeight + 4; }

// ---- nodes and wires ----
// A node of `type` at (x, y) in container `owner`'s `lane` (0: the drawn body). A Macro node takes a free macro and
// names it ("Macro 3"). 0: an unknown type, a second Output, or no free macro.
uint32_t AddNodeAt(Graph& g, const std::string& type, double x, double y, uint32_t owner = 0, int lane = 0);
// Removes the node and the wires from it. A caller that reconnects wires can defer the view parts' cleanup.
bool RemoveNode(Graph& g, uint32_t id, bool tidyViewParts = true);
bool MoveNode(Graph& g, uint32_t id, double x, double y);
// The whole or component link at this input ("position.x"), including when it is unwired. Null if the input is missing.
Link* InputLink(Graph& g, uint32_t to, const std::string& input);
// Feeds `input` of `to` (or one component, "position.x") from `output` of `from`, replacing what fed it. Refused
// (with why) for a type that does not fit, a field into an input that takes single values (also further down, through
// math), a loop, or a wire across containers (LinkAllowed).
bool Connect(Graph& g, uint32_t from, int output, uint32_t to, const std::string& input, std::string* why);
bool Disconnect(Graph& g, uint32_t to, const std::string& input);
// Whether the input can show vector component rows when it has no whole wire; whether it shows them now.
bool SupportsVectorRows(const Graph& g, const Node& n, int k);
bool ShowsRows(const Graph& g, const Node& n, int k);
// Whether the output is Float or Int, including scalar results inferred for Math.
bool IsScalarOutput(const Graph& g, uint32_t node, int output);
// Is this output a field (a value per element)?
bool IsField(const Graph& g, uint32_t node, int output);
// Is the input's value a field (its wire, its components' wires or its formula)?
bool InputIsField(const Graph& g, const Node& n, const std::string& input);
// Replace the supplied Euler components and remove their wires. The input is untouched on refusal.
bool SetRotationParts(InputSlot& input, const std::array<std::optional<double>, 3>& constants);
// Why a value of type `from` cannot go into this input ("" when it can): a math node's input takes what its operator
// takes.
std::string LinkRefusal(const Graph& g, uint32_t id, const std::string& input, Type from);
// A math node's operator. Its wires stay; those on inputs the operator does not use stop counting. Refused when a
// wire that starts counting would carry a field into a single value.
bool SetMathOp(Graph& g, uint32_t id, const std::string& op, std::string* why);
// "Connect Expression": a new Expression node (`<type>_<input> = 0`) to the input's left, wired into it.
bool ConnectExpression(Graph& g, uint32_t id, const std::string& input);

// ---- copy and paste (design 09 "貼り付け") ----
// The selected nodes (a selected Frame brings what it holds, a container its inside) with the wires between them, the
// frames selected and the reroutes those wires pass, in the saved format. Output nodes and group interfaces stay.
std::string CopyNodes(const Graph& g, const std::vector<uint32_t>& ids);
// Adds them with new ids, centred at (cx, cy), in container `owner`'s `lane` (0: the drawn body; a node copied from a
// container comes out of it). Their arguments, seeds and so their random numbers are the copies' own (D45-27). Returns
// the new nodes', frames' and reroutes' ids; empty (why) when the text does not read, names a group this graph has not,
// or owner is not a map / iterate / merge with that lane.
std::vector<uint32_t> PasteNodes(Graph& g, const std::string& text, double cx, double cy, std::string* why,
                                 uint32_t owner = 0, int lane = 0);
// The lane's result (Node::results[lane]) is `node` (plan G2a: the exit of an opened container): a node of that
// container's lane with a geometry output. Refused (graph untouched, why): not a map / iterate / merge, a lane out of
// range, a node in another view or lane, no geometry output.
bool SetLaneResult(Graph& g, uint32_t container, int lane, uint32_t node, std::string* why);

// ---- values (design 09 "入力欄") ----
// Sets an unwired value (the wire and the input's formula are taken off). Structural inputs are rounded, choices
// kept in range; a vector's component ("position.x") sets that component.
bool SetConst(Graph& g, uint32_t id, const std::string& input, double v);
// Text typed into an input: a number or a formula of numbers ("360 / 12") is the value; any other formula stays in
// the input as its formula (design 05: it is no node). Refused (graph untouched, with why) for a formula that does
// not read, an unknown name, a field into an input of single values (also further down), or a formula into one
// component.
bool SetConstText(Graph& g, uint32_t id, const std::string& input, const std::string& text, std::string* why);

// ---- Expression nodes (design 05 "Expression ノード") ----
// An Expression node's formula `name = formula` (or `name = (x: e, y: e)`), applied on commit. Refused (graph
// untouched, why = "line L col C: ...") when it does not read, or when its name is another statement's. Its inputs
// are the formula's unknown names and macros, in the written order: kept by name with their wires and values, the
// others go; a new macro's input comes wired from a Macro node (WireExprMacros). Wires from its outputs follow the
// outputs' names (an output that goes takes its wires).
bool SetFormula(Graph& g, uint32_t exprNode, const std::string& text, std::string* why);
// An Expression's macros (m3, i2 in its formula) that have no input yet: an input each, wired to a Macro node of its
// own. Reuses the nearest unconnected matching Macro node, or adds one at its left. An input the user unwired is kept
// as it is. False when nothing changed.
bool WireExprMacros(Graph& g, uint32_t exprNode);
// WireExprMacros for every Expression of the graph and its groups' bodies (a graph read from code).
void WireAllExprMacros(Graph& g);

// ---- macros (design 07 "マクロ", 09 "右の Macros の欄") ----
// A macro whose value must be set in After Effects together with the graph (in the same undo step).
struct MacroWrite {
    MacroKind kind = MacroKind::Float;
    int k = -1;  // zero-based in its family
    double value = 0;
    Vec3 value3;
};
// A new Macro (Int Macro, Float3 Macro) node for macro k+1 at (x, y), also when one exists. 0 for k out of range.
uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y);
uint32_t PlaceMacroNodeK(Graph& g, MacroKind kind, int k, double x, double y);
// Wires macro k+1 into the input (or one component, "position.x"): the Macro node of that macro in the input's
// container when there is one, else a new one at the input's left.
bool LinkMacro(Graph& g, uint32_t id, const std::string& input, bool isInt, int k);
bool LinkMacroK(Graph& g, uint32_t id, const std::string& input, MacroKind kind, int k);
// "Expose": a free macro of the input's kind takes the input's value now (returned in `write`), the input's name and
// its slider range (widened to the value), and is wired in. False for a choice, a wired input, or no free macro.
bool Expose(Graph& g, uint32_t id, const std::string& input, MacroWrite* write);
// Why Expose cannot pick a macro ("" when it can).
std::string ExposeRefusal(const Graph& g, MacroKind kind);
inline std::string ExposeRefusal(const Graph& g, bool isInt) { return ExposeRefusal(g, ScalarMacroKind(isInt)); }
bool RenameMacro(Graph& g, bool isInt, int k, const std::string& name);
bool RenameMacroK(Graph& g, MacroKind kind, int k, const std::string& name);
bool SetMacroRange(Graph& g, bool isInt, int k, double lo, double hi);
bool SetMacroRangeK(Graph& g, MacroKind kind, int k, double lo, double hi);
// The lowest macro no one uses, with no Macro node and no name, or -1.
int FreeMacro(const Graph& g, bool isInt);
// Bits of the macros the graph uses (design 07 "使われているマクロ"): wired from a Macro node, or read by name in an
// input's formula or an Expression's formula; in the user's groups too.
uint32_t UsedMacros(const Graph& g);
uint32_t UsedIntMacros(const Graph& g);
uint32_t UsedMacrosK(const Graph& g, MacroKind kind);
// Bits of the layers the graph reads (Layer 1 = bit 0); all of them when a layer is chosen by a wire or layer_set.
uint32_t UsedLayers(const Graph& g);
// Bits of the macros that have a Macro node in this graph (wired or not): the panel lists them.
uint32_t MacroNodeBits(const Graph& g, bool isInt);
uint32_t MacroNodeBitsOf(const Graph& g, MacroKind kind);
// The macros no one uses and no Macro node stands for that have a name (the panel folds them under "unused").
std::vector<int> UnusedNamedMacros(const Graph& g, MacroKind kind);
inline std::vector<int> UnusedNamedMacros(const Graph& g, bool isInt) { return UnusedNamedMacros(g, ScalarMacroKind(isInt)); }
// The colour code for a one-based macro number, and its colour (0xRRGGBB): one of 8 fixed by the number, not the name.
constexpr int MacroColourCode(MacroKind kind, int number) { return 100 * static_cast<int>(kind) + number; }
constexpr int MacroColourCode(bool isInt, int number) { return MacroColourCode(ScalarMacroKind(isInt), number); }
uint32_t MacroColour(int macro);
// The effect's defaults: Macro 1..32 (5, 100, 100, then 0), Int Macro 1..32 (5, then 0), Float3 Macro (0, 0, 0).
double MacroDefault(int k);
int64_t IntMacroDefault(int k);
Vec3 Float3MacroDefault(int k);

// ---- an Expression node as nodes (design 05 "Expression ノード"; plan F3b, dx6_edit_expr.cpp) ----
// "Expand to Nodes": the Expression becomes math nodes (Combine / Separate XYZ, Attribute, Random, Time, ...) wired as
// its formula, in the view where it is used; its outputs' wires (and inputs whose formula is just its name) go to them.
// False (graph untouched) for a formula with a function nodes cannot say, a name read inside another formula, or uses
// in two views.
bool ExpandExpression(Graph& g, uint32_t exprNode);
// D54 "Expand into Nodes" on a field: its formula as nodes wired into it — a macro alone as its Macro node, else the
// operation nodes (ExpandExpression), else (a function nodes cannot say) one Expression node. In a group's body
// (`groupBody`) the group's parameters it reads come wired from their Group Input nodes, and the Expression is refused
// (a body holds none). False (why) without a formula there; the graph is then untouched.
bool ExpandFieldFormula(Graph& g, uint32_t node, const std::string& input, std::string* why, bool groupBody = false);

// ---- Set Attributes' rows (D56: the node's inputs "@<attribute>", one per attribute, each on or off) ----
// The built-in attributes a row can write, for the ▼: x, y, z, then 01's (position ... t_i), world.position, conv.
std::vector<std::string> AttrRowChoices(const Graph& g, uint32_t node);
// A row at the end: the first choice no row has, its default value. Refused when every choice has a row.
bool AddAttrRow(Graph& g, uint32_t node, std::string* why);
bool RemoveAttrRow(Graph& g, uint32_t node, const std::string& input);
bool SetAttrRowOn(Graph& g, uint32_t node, const std::string& input, bool on, std::string* why);
// The row writes `attr` instead, in its place: a constant of another type becomes the new default, a formula stays, a
// wire stays when it still fits. Refused (why) for an empty or unreadable name, one another row has, one that cannot
// be written (index, id, count, pick, iteration, parent.*, world.* but world.position).
bool SetAttrRowName(Graph& g, uint32_t node, const std::string& input, const std::string& attr, std::string* why);
// "Collapse to Expression": the nodes (math, Combine / Separate XYZ, Attribute, Random, Time, Macro, Expression) become
// one Expression node in the drawn body, one output per output used outside them (`position = …`, or
// `e = (position: …, scale: …)`, named after the inputs they feed). A source outside them is read by its name, else by
// an input in1, in2, ... wired from it. False (graph untouched) for another node, a source no body node can be wired
// from, a chosen Expression read by name, or a formula SetFormula refuses.
bool CollapseToExpression(Graph& g, const std::vector<uint32_t>& nodes);
// Tab on an Expression node: its inside, a Group Input (param) per input and per other statement it reads, its formula
// as nodes (a macro input as its Macro node), an Expression Output (expr_output, text: the name) per output.
bool OpenExpression(const Graph& g, uint32_t exprNode, Graph* inside);
// The inside written back as the node's formula (SetFormula: its inputs' wires kept by name; an output renamed takes the
// inputs that read the old name alone). Nothing changes for an inside only moved. False (why) for a node a formula
// cannot say, no Expression Output, or a renamed name read inside a formula.
bool CloseExpression(Graph& g, uint32_t exprNode, const Graph& inside, std::string* why);

// ---- the user's groups (design 05 "グループ", 09; plan F3a, dx6_edit_groups.cpp) ----
// "Copy for Myself": a built-in group's definition copied into the graph as grid_copy, grid_copy_2, ...; the node
// becomes that group (its inputs kept by name). False for a node that is no built-in group.
bool CopyGroupForSelf(Graph& g, uint32_t node, std::string* newName);
// Tab on a group's node: its body (a built-in group's definition: readOnly), with an Output node wired from its result
// and a Group Input (param) node per value parameter.
bool OpenGroup(const Graph& g, uint32_t node, Graph* inside, bool* readOnly);
// An opened body written back into the user's group `name`: its Output node's source is the result; its parameters are
// those still read (by name or a wired Group Input) and the new wired Group Inputs; the calls' inputs follow by name.
// Refused (graph untouched, why) for a built-in group, no Output, an Expression node, an unknown name, or a parameter
// that becomes structural while a call gives it a field.
bool SetGroupBody(Graph& g, const std::string& name, const Graph& body, std::string* why);
// Ctrl+G: the nodes (of one view; a container brings its inside) become a call of a new group (an empty name gives
// group1, group2, ...). Its result is the one node whose geometry is used outside or nowhere inside; the geometry from
// outside goes into the chain's head; each value wired from outside, and each value statement a formula reads, becomes
// a parameter. Refused (graph untouched) for a value used outside, two results, two views, Output or Group Input nodes,
// or a formula reading a statement's member (p.y).
bool GroupSelection(Graph& g, const std::vector<uint32_t>& nodes, const std::string& name, uint32_t* groupNode);
// A user's group's call back into its nodes, with new ids, in the call's view (the definition goes when nothing else
// calls it). Its parameters become what the call gives: a Group Input's wires take the call's wire, formula or value;
// a parameter's name in a formula becomes the call's formula, value, or its wire's source's name (a statement, an
// attribute, a built-in value, a macro). Refused (graph untouched) when a formula reads a parameter wired from any other
// node.
bool UngroupNode(Graph& g, uint32_t node);

// ---- the code view, presets, scripts ----
// The code view's Apply: the graph read from `code` (ids and positions kept from `g` where they match), the
// Expressions' macros wired (WireAllExprMacros), the revision kept. On failure `g` is untouched.
bool ApplyCode(Graph& g, const std::string& code, std::vector<Diag>* errors, std::vector<Diag>* notes);

struct Preset {
    Graph graph;
    std::vector<MacroWrite> macros;  // the macro values that go with it
};
// The graph a new instance starts with (design 07): a 5 x 5 grid; Count (Int Macro 1), Spacing (Macro 2), Scale
// (Macro 3, a percent of each copy's size), each read by a named value wired into the fields (D55: nodes the node view
// shows). Its macro values are the effect's defaults, so it draws as it is.
Preset DefaultPreset();
Preset CirclePreset();
struct PresetInfo {
    const char* name;
    Preset (*make)();
};
const std::vector<PresetInfo>& Presets();

// ---- scripts (tests, and the editor's test hook) ----
// One command per line:
//   clear | preset <name> | add <type> <x> <y> [as <alias>] | remove <n> | move <n> <x> <y>
//   wire <from> <to> | unwire <to> | set <n> <input> <value> | expr <n> <input> <formula> | op <n> <operator>
//   formula <n> <name = formula> | connectexpr <n> <input>
//   link <n> <input> <macro> | unlink <n> <input> | expose <n> <input>
//   name <macro> <name> | range <macro> <lo> <hi> | value m<k>|i<k> <v> | value f3m<k> <x> <y> <z>
//   code ... end (the lines between applied as code)
// <macro> is m<k>, i<k>, or f3m<k>. <n> is an alias, a node id, or a node type the graph has one of. '#' starts a
// comment. `value` and `expose` add to `writes`; nothing else writes a macro's value.
bool RunScript(Graph& g, const std::string& script, std::vector<MacroWrite>* writes, std::string* error);
// A node named as RunScript names it: a node id ("12") or a node type the graph has exactly one of ("circle"). 0 when
// there is none; *why says "ambiguous: 2 nodes of type circle" or "no node <ref>". (Aliases are the script's own.)
uint32_t ScriptNodeRef(const Graph& g, const std::string& ref, std::string* why = nullptr);

}  // namespace dx5
