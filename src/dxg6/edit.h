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
