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

// ---- macros ----
// A new Macro (Int Macro, Float3 Macro) node for macro k+1 at (x, y), also when one exists. 0 for k out of range.
uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y);
uint32_t PlaceMacroNodeK(Graph& g, MacroKind kind, int k, double x, double y);

}  // namespace dx5
