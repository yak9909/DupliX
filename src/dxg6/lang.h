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

// A constant expression's value (numbers, true / false, a minus, vec(...) of constants). False for anything else.
bool EvalConst(const Expr& e, Value* out);
// An expression in the code's fixed form (one space around binary operators, parentheses only where needed).
std::string PrintExpr(const Expr& e);
// A number as written: Int without a point or exponent (hex 0x.. too), otherwise Float.
Value NumberValue(const std::string& text);

}  // namespace dx5
