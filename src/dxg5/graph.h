// DupliX 2 (design v5, 2 and 7): the graph. Nodes joined by wires; a wire feeds one input from one output, whether
// it carries a geometry or a value. The stored form uses one statement per line;
// only kFormatVersion is accepted.
#pragma once

#include <climits>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "dxg5/nodes.h"
#include "dxg5/value.h"

namespace dx5 {

// The format includes node level and space, component links, view frames and reroutes, and quaternion Rotation constants.
constexpr int kFormatVersion = 11;
constexpr int kNumMacros = 32;     // Macro 1..32 (Float)
constexpr int kNumIntMacros = 32;  // Int Macro 1..32
constexpr int kNumFloat3Macros = 8;
constexpr int kNumLayers = 8;

enum class MacroKind { Float, Int, Float3 };
inline constexpr MacroKind kMacroKinds[] = {MacroKind::Float, MacroKind::Int, MacroKind::Float3};

constexpr MacroKind ScalarMacroKind(bool isInt) { return isInt ? MacroKind::Int : MacroKind::Float; }
constexpr bool IsMacro3(MacroKind kind) { return kind == MacroKind::Float3; }
constexpr bool IsIntMacro(MacroKind kind) { return kind == MacroKind::Int; }

struct MacroDef {
    MacroKind kind;
    Type type;
    int count;
    const char* nodeType;
    const char* codePrefix;
    const char* titlePrefix;
    const char* label;
    const char* settingWord;
};

const MacroDef& MacroDefFor(MacroKind kind);
bool MacroKindOfNode(const std::string& nodeType, MacroKind* kind = nullptr);
// Code names and API indices are zero-based in k (e.g. k = 0 is f3m1).
std::string MacroCodeName(MacroKind kind, int k);
bool MacroName(const std::string& name, MacroKind* kind = nullptr, int* k = nullptr);

struct Link {
    uint32_t from = 0;  // 0: no wire
    int output = 0;
    uint32_t via = 0;   // reroute just before the input (0: direct wire)
};

struct Frame {
    uint32_t id = 0;
    std::string name = "Frame";
    uint32_t color = 0;  // 0: none; otherwise 0x1000000 | 0xRRGGBB
    uint32_t parent = 0;
    std::vector<std::string> nodes;
    std::vector<uint32_t> reroutes;
};

struct Reroute {
    uint32_t id = 0;
    double x = 0, y = 0;
    uint32_t fromNode = 0;
    int fromOutput = 0;
    uint32_t fromReroute = 0;  // when set, takes precedence over fromNode/fromOutput
    bool openEnd = false;     // created from an output and waiting for a destination
    uint32_t toNode = 0;      // created from an input and waiting for a source
    std::string toInput;
};

struct InputSlot {
    std::string name;
    Value value;  // used when no wire feeds it (a vector input: the components no wire feeds)
    Link link;
    Link part[3];  // a vector input: wires into x / y / z (the adapter, Rack design 6.6); never with `link`
};
// A vector input with a wire into one of its components (the editor draws the adapter then).
inline bool HasAdapter(const InputSlot& s) { return s.part[0].from || s.part[1].from || s.part[2].from; }

struct Graph;

struct Node {
    uint32_t id = 0;          // unique in the graph while the node lives (the stored wires refer to it)
    std::string key;          // unique, kept for life: element ids and the code's variable name (design v5 11)
    std::string type;         // a NodeDef name; an unknown name is kept and written back
    double x = 0, y = 0;      // the node view's position
    std::vector<InputSlot> inputs;
    std::string text;         // Expression's formula, Store / Attr's attribute name
    int setting = 0;          // Macros: one-based number; Reduce: the operation
    uint64_t salt = 0;        // Random's salt (0: from the key)
    std::shared_ptr<const Graph> body;  // The private group body of a Set Block.
    // the level an operation works on (design v5 20.4.1): "" = the outermost (follows upstream), "leaves", or the key
    // path of the placement that made the level
    std::string level;
    std::string from;       // Set Pick: the merge that supplied its candidates
    int space = 0;            // Set nodes: 0 = the parent's coordinates, 1 = world (design v5 20.4.2)
    std::string label;        // the name the user gave a Rack duplication, on its top node (Rack design 2.1)

    InputSlot* In(const std::string& name);
    const InputSlot* In(const std::string& name) const;
};

struct MacroSetting {
    std::string name;  // "" = "Macro N" / "Int Macro N"
    double sliderMin = 0, sliderMax = 100;
};

// A group the user defined or copied for themself (design v5 12.1): a function. Its body is a graph whose param /
// param_geo nodes are its inputs and whose group_output node's inputs are its outputs; `def` is its node's table entry
// (inputs, outputs, structural inputs found from the body). Saved as `group <name> 0` ... `end`.
struct UserGroup {
    std::string name;
    std::shared_ptr<const Graph> body;
    NodeDef def;
};

struct Graph {
    uint32_t revision = 0;  // +1 on every write from the editor (AE's undo is detected by it)
    uint32_t nextId = 1;
    std::vector<Node> nodes;
    std::vector<InputDef> inlets;  // Parameters of an owned group body, in socket order.
    // the user's groups, in the order they may use each other (a group uses only those before it). A group's body
    // holds the groups before it too, so it can be evaluated and written on its own.
    std::vector<UserGroup> groups;
    MacroSetting macros[kNumMacros];
    MacroSetting intMacros[kNumIntMacros];
    MacroSetting float3Macros[kNumFloat3Macros];
    std::vector<std::string> unknownLines;
    std::vector<Frame> frames;
    std::vector<Reroute> reroutes;

    Node* Find(uint32_t id);
    const Node* Find(uint32_t id) const;
    const Node* FindKey(const std::string& key) const;
    Node* FindKey(const std::string& key);
    Frame* FindFrame(uint32_t id);
    const Frame* FindFrame(uint32_t id) const;
    Reroute* FindReroute(uint32_t id);
    const Reroute* FindReroute(uint32_t id) const;
    const Node* OutputNode() const;
};

const UserGroup* FindUserGroup(const Graph& g, const std::string& name);
// A user's group's table entry (category Group, group = true).
NodeDef UserGroupDef(const std::string& name, std::vector<InputDef> in, std::vector<OutputDef> out);
// "geometry", "int", "float", "bool", "vector", "rotation", "any" (the code's and the stored form's type words)
std::string TypeWord(Type t);
Type WordType(const std::string& w);
// The table entry of a node type in this graph: a basic node or built-in group (FindDef), else the user's group.
const NodeDef* DefFor(const Graph& g, const std::string& type);

constexpr int kNotGG = INT_MIN;  // not a G -> G call (no geometry input, or geometry out of other kinds)
// How a G -> G call changes the tree's depth (design v5 20.6.1): +1 Generator (points, repeat, place, placements and
// groups made of them), 0 Set (Set nodes, store, capture, delete, sort, shuffle, the pick Set, orbit, each), -1 Flatten
// (flatten; Output and flatten(levels:) count -1 here, the representative value). merge is 0. A group: the sum along
// its body from the first geometry input to the output; kNotGG when that path does not exist. Morph, Pair, iterate: kNotGG.
int DepthChange(const Graph& g, const Node& n);
// Whether a node may be named by a level reference.
bool MakesLevel(const Graph& g, const Node& n);

// A Weighted Random's Node::text: its weights ("3 1"), then lines "rows:<rows>" and "keys:<keys>" when set (Rack v2
// 5.1, D24). part "" is the weights.
std::string TextPart(const std::string& text, const std::string& part);
std::string WithTextPart(const std::string& text, const std::string& part, const std::string& value);
// the text without its keys when they are the rows' places * 16 (the default: not stored, not written in code)
std::string WithoutDefaultKeys(const std::string& text);

// `want` if no node has it, else want_2, want_3, ...
std::string UniqueKey(const Graph& g, const std::string& want);
void RekeyNode(Node& n, const std::string& key);
// A node of `type` with its inputs at their defaults (an unknown type: no inputs). An empty key becomes
// <type><n> (the smallest n from 1 that is free). Returns its id.
// A math operation's code name ("math_add", "vmath_dot") is made a node of its family with the operator as text.
uint32_t AddNode(Graph& g, const std::string& type, const std::string& key, double x, double y);
// A code operation such as "math_add" becomes type "math", text "add".
bool NormalizeMath(Node& n);
// The node's outputs: an Expression node's come from its formula (design v5 8.3; `value` when it does not read),
// the others' from the node table.
std::vector<OutputDef> OutputsOf(const Graph& g, const Node& n);
const std::vector<InputDef>& InputsOf(const Graph& g, const Node& n);
const InputDef* InputDefOf(const Graph& g, const Node& n, const std::string& name);
// A math node's operation (nullptr for other nodes or an unknown operator).
const MathOpDef* MathOpOf(const Node& n);
// The type an output gives (a math node's comes from its operator).
Type OutputType(const Graph& g, const Node& n, int output);
// The type a math node's input k takes under its operator (Any for other nodes and hidden inputs).
Type MathInputType(const Graph& g, const Node& n, int k);
// Can a value of type `from` go into an input of type `to` (Any fits all)?
bool TypeFits(Type from, Type to, bool mathOperand = false);
// Is input k drawn? (A math node hides the inputs its operator does not use: design v5 6.2.)
bool InputVisible(const Graph& g, const Node& n, int k);
// Does the wire into input k count? Not on a hidden input, nor when the output's type does not fit the operator's
// input (drawn red). Such a wire is kept; evaluation uses the input's own value instead. True when unwired.
bool LinkActive(const Graph& g, const Node& n, int k);

std::string Serialize(const Graph& g);
// Reads only kFormatVersion. Failure leaves out untouched.
bool Parse(const std::string& text, Graph* out, std::string* error = nullptr);

const MacroSetting* MacroSettings(const Graph& g, MacroKind kind);
MacroSetting* MacroSettings(Graph& g, MacroKind kind);
// "Macro 7" / "Int Macro 2" or the name the editor gave it.
std::string MacroLabel(const Graph& g, MacroKind kind, int k);
inline std::string MacroLabel(const Graph& g, bool isInt, int k) { return MacroLabel(g, ScalarMacroKind(isInt), k); }
// A macro node's title (Rack design 6): "M2 (Spacing)", "I2 (Rows)", "M2" without a name. k counts from 1.
std::string MacroTitle(bool isInt, int k, const std::string& name);
std::string MacroTitle(MacroKind kind, int k, const std::string& name);

}  // namespace dx5
