// DupliX 2 (design 05): the code and the graph. Reading the code into a graph (CodeToGraph); expressions as text.
#pragma once

#include <string>
#include <vector>

#include "dxg6/graph.h"
#include "dxg6/lang_ast.h"

namespace dx5 {

// Reads `code` into a graph. Nodes that match `previous` by their place in the graph keep its ids and positions; new
// nodes are put left of the node they feed. The macros' names, frames and unknown statements come from `previous`.
// On failure `out` is not changed and `errors` holds the reasons with their lines and columns.
bool CodeToGraph(const std::string& code, const Graph& previous, Graph* out, std::vector<Diag>* errors,
                 std::vector<Diag>* notes);

// The graph as code in the fixed form (design 05 "書き出し"): the same graph gives the same text, and the text reads
// back to the same graph. Geometry used in two places becomes `shared_<n>`, units wired to nothing `unused_<n>`.
std::string GraphToCode(const Graph& g);
// One call as the body's code writes it, on one line: without the chain left of its `|>`; a container with its chains
// inside (plan F4a: what a rack's text unit shows).
std::string UnitCode(const Graph& g, uint32_t node);
// One input's value as the code writes it: a constant, its formula, or the nodes wired into it folded into a formula
// (plan F4b: the rack reads a Pick Layer's or a Selection's fixed shape from it). "" for no such input.
std::string InputCode(const Graph& g, uint32_t node, const std::string& input);
// The same graph (design 05 "往復の決まり"): positions and ids are not compared; value nodes are folded into the
// formulas of the inputs they feed. `why`: the first difference.
bool SameGraph(const Graph& a, const Graph& b, std::string* why);

// The names in a formula written into an input (design 05 "名前の解き方", plan F1): the graph's value statements
// (Expression nodes; not inside a group's body), the group's parameters `params` (inside one; null outside), the
// built-in values and the functions. False, with why ("知らない名前: spread"), for any other name.
bool CheckFormulaNames(const Graph& g, const Expr& e, const std::vector<std::string>* params, std::string* why);

// A name a statement cannot take: a node's, a built-in value's (time, m3, ...), a function's (sin, vec, ...) and the
// reader's own words (leaves, seed, geometry).
bool IsReservedName(const std::string& name);

// A constant expression's value (numbers, true / false, a minus, vec(...) of constants). False for anything else.
bool EvalConst(const Expr& e, Value* out);
// An expression in the code's fixed form (one space around binary operators, parentheses only where needed).
std::string PrintExpr(const Expr& e);
// A number as written: Int without a point or exponent (hex 0x.. too), otherwise Float.
Value NumberValue(const std::string& text);

// A built-in group's definition as a graph (dx6_groups.cpp): its body and the node giving its result. False for a
// name without a definition.
bool BuiltinGroupBody(const std::string& name, std::shared_ptr<const Graph>* body, uint32_t* result);

}  // namespace dx5
