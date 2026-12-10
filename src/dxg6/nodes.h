// DupliX 2 (design 04): the table of node types. A node is a function: its inputs are the arguments, its outputs
// what it returns. The code's names and the stored types are these names.
#pragma once

#include <string>
#include <vector>

#include "dxg6/value.h"

namespace dx5 {

struct InputDef {
    std::string name;
    Type type = Type::Float;
    Value dflt;
    bool structural = false;  // decides the number or order of elements: single values only (design 01)
    bool field = false;       // takes a field (a value per element)
    double softMin = 0, softMax = 100;  // the editor's slider
    std::string choices;      // "A|B|C": an Int choice (structural)
    std::string label;  // the editor's name of the input ("" : made from `name`, InputLabel)
    int dims = 3;       // visible components of a vector or Euler-angle input
    bool HasXYZComponents() const { return dims > 0 && (IsXYZ(type) || type == Type::Rotation); }
};

// Display names only. The code and stored graph keep the socket names.
std::string SocketLabel(const std::string& name);
// An input's explicit label, a conventional label, or its socket label.
std::string InputLabel(const InputDef& in);

// "count.x" -> ("count", 0): a vector input's component. False for a name without .x / .y / .z.
bool PartName(const std::string& name, std::string* base, int* axis);

struct OutputDef {
    std::string name;
    Type type = Type::Float;
    bool field = false;  // a value per element (used where it is plugged in)
};

struct NodeDef {
    std::string name;      // the code's function name and the stored type (never change it)
    std::string label;     // the editor's title
    std::string category;  // Generate, Set, Geometry, Input, Math, Utility, Group, Zone, Output, Hidden
    std::string menu;      // optional submenu within the category
    std::vector<InputDef> inputs;
    std::vector<OutputDef> outputs;
    bool group = false;      // a built-in group (design 04): defined in code, evaluated natively when it can
    bool container = false;  // holds chains inside (map, iterate, merge's lanes: design 02)
    bool usesSeed = false;   // takes `seed:` (design 02 "key")
    // what the node's text holds ("" none): "expr" (an Expression's `name = formula`), "name" (an attribute or a
    // group parameter's name, an Index Table's table, a Weighted Random's weights), "op" (a math operator),
    // "sets" (Set Attributes' lines)
    std::string text;
    // what the node's setting holds ("" none): "macro" / "int_macro" / "f3_macro" (1..), "layer" (-1, 0..7),
    // "op" (reduce: 0 sum 1 min 2 max 3 mean)
    std::string setting;
    int FirstGeometryInput() const;
    // A single geometry input on a node whose only result is geometry is passed by pipe or by name (design 02:
    // it is not counted among the positional arguments).
    int PipeOnlyInput() const;
    int Input(const std::string& n) const;   // index or -1
    int Output(const std::string& n) const;  // index or -1
};

// The table holds the six math families (math, vmath, compare, boolmath, rotmath, xform); FindDef also answers a
// math operation's code name ("math_add", "vmath_dot") with a def of that operation's inputs.
const NodeDef* FindDef(const std::string& name);
const std::vector<NodeDef>& AllDefs();

// ---- the math nodes: a family and an operator (the node's text) ----
struct MathOpDef {
    std::string family;          // math, vmath, compare, boolmath, rotmath, xform
    std::string op;              // add, sin, dot, lt, and, rot_mul, ...
    int arity = 2;               // inputs a, b, c used (the rest are hidden)
    std::vector<Type> inTypes;   // per used input (Any: whatever comes)
    Type out = Type::Any;
    std::string impl;            // the MathOp name that computes it
    std::string label;           // the editor's name for it ("Subtract")
    std::string column;          // the editor's menu column (Functions, Comparison, Rounding, ...)
    std::string CodeName() const { return family + "_" + op; }
};
bool IsMathFamily(const std::string& type);
const MathOpDef* FindMathOp(const std::string& family, const std::string& op);
// "math_add" -> math/add, "vmath_dot" -> vmath/dot; "math_<op>" also finds the op in the other families
const MathOpDef* FindMathOpByCodeName(const std::string& name);
std::vector<const MathOpDef*> MathOps(const std::string& family);
// the operator a new node of the family starts with
std::string DefaultMathOp(const std::string& family);
// The built-in groups' table entries (design 04), part of AllDefs.
std::vector<NodeDef> GroupDefs();

}  // namespace dx5
