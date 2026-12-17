// DupliX 2 (design 02, 05, 06): the graph. Nodes joined by wires; a wire feeds one input from one output, whether it
// carries a geometry or a value. The nodes are one flat list: a node inside a container (map, iterate, a merge's
// lane) names it by `owner` and `lane` (plan E, decision 1). The stored form is one statement per line; only
// kFormatVersion is read (design 06).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "dxg6/nodes.h"
#include "dxg6/value.h"

namespace dx5 {

constexpr int kFormatVersion = 12;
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
    std::vector<uint32_t> nodes;  // node ids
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
    Value value;       // used when no wire and no expression feeds it (a vector input: the components no wire feeds)
    std::string expr;  // a formula written in the input itself (plan E, decision 9); "" none
    Link link;
    Link part[3];  // a vector input: wires into x / y / z (the adapter); never with `link`
    bool off = false;  // a Set Attributes row turned off (D56): kept, not applied
};
// D56: Set Attributes' rows are its inputs named "@<attribute>" ("@scale", "@x", "@world.position", "@ix"), in order.
inline bool IsAttrRow(const std::string& input) { return !input.empty() && input[0] == '@'; }
inline std::string AttrOfRow(const std::string& input) { return IsAttrRow(input) ? input.substr(1) : input; }
// A vector input with a wire into one of its components (the editor draws the adapter then).
inline bool HasAdapter(const InputSlot& s) { return s.part[0].from || s.part[1].from || s.part[2].from; }

struct Graph;

struct Node {
    uint32_t id = 0;          // the node's identity while it lives: wires, positions and notes (not in ids or random)
    std::string type;         // a NodeDef name; an unknown name is kept and written back
    double x = 0, y = 0;      // the node view's position
    std::vector<InputSlot> inputs;
    std::string text;         // see NodeDef::text
    int setting = 0;          // see NodeDef::setting
    // the level an operation works on (map, flatten: design 02): "" the default, "2", "leaves", "2..3" (flatten)
    std::string level;
    bool fan = false;         // a merge written `x |> merge(a, b)`: not a candidate merge (plan E, decision 3)
    std::string label;        // the code's note
    uint32_t owner = 0;       // the container node it is in (0: the drawn body)
    int lane = 0;             // its lane in a merge (0 in map and iterate)
    std::vector<uint32_t> results;  // a container: per lane, the node whose result the lane gives (0: none)
    std::vector<std::string> unknownInputs;  // `in` statements of inputs this build does not know (kept, written back)

    InputSlot* In(const std::string& name);
    const InputSlot* In(const std::string& name) const;
};

struct MacroSetting {
    std::string name;  // "" = "Macro N" / "Int Macro N"
    double sliderMin = 0, sliderMax = 100;
};

// A group the user defined (design 05 "グループ"): a function. Its body is a graph whose param nodes read its
// parameters; `result` is the body's node whose output is the group's. `def` is its table entry (from params and the
// result's output). Saved as `group <name> 0` ... `end`.
struct UserGroup {
    std::string name;
    std::vector<InputDef> params;
    std::shared_ptr<const Graph> body;
    uint32_t result = 0;
    NodeDef def;
};

struct Graph {
    uint32_t revision = 0;  // +1 on every write from the editor (AE's undo is detected by it)
    uint32_t nextId = 1;
    std::vector<Node> nodes;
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
    Frame* FindFrame(uint32_t id);
    const Frame* FindFrame(uint32_t id) const;
    Reroute* FindReroute(uint32_t id);
    const Reroute* FindReroute(uint32_t id) const;
    const Node* OutputNode() const;  // the drawn body's output
};

const UserGroup* FindUserGroup(const Graph& g, const std::string& name);
// A user's group's table entry (category Group, group = true): its params and the result's output.
NodeDef UserGroupDef(const UserGroup& u);
// "geometry", "int", "float", "bool", "float3", "rotation", "xform", "layer", "any" (the stored form's type words)
std::string TypeWord(Type t);
Type WordType(const std::string& w);
// The table entry of a node type in this graph: a basic node or built-in group (FindDef), else the user's group.
const NodeDef* DefFor(const Graph& g, const std::string& type);

// A candidate merge (plan E, decision 3): a merge not written as a fan.
inline bool IsCandidateMerge(const Node& n) { return n.type == "merge" && !n.fan; }
// May a wire run from node `from` into node `toNode`? A value wire: when from's container is toNode's or one around
// it. A geometry wire (from's first output is a geometry): only in the same container (owner and lane).
bool LinkAllowed(const Graph& g, uint32_t from, uint32_t toNode);

// A Weighted Random's Node::text: its weights ("3 1"), then lines "rows:<rows>" and "keys:<keys>" when set.
// part "" is the weights.
std::string TextPart(const std::string& text, const std::string& part);
std::string WithTextPart(const std::string& text, const std::string& part, const std::string& value);
// the text without its keys when they are the rows' places * 16 (the default: not stored, not written in code)
std::string WithoutDefaultKeys(const std::string& text);

// A node of `type` with its inputs at their defaults (an unknown type: no inputs), in container `owner`'s `lane`.
// A math operation's code name ("math_add") becomes a node of its family with the operator as text. Returns its id.
uint32_t AddNode(Graph& g, const std::string& type, double x, double y, uint32_t owner = 0, int lane = 0);
// A code operation such as "math_add" becomes type "math", text "add".
bool NormalizeMath(Node& n);
// The node's outputs: an Expression node's come from its `name = formula` (a tuple: one per name), the others' from
// the node table.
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
// Is input k drawn? (A math node hides the inputs its operator does not use.)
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
// A macro node's title: "M2 (Spacing)", "I2 (Rows)", "M2" without a name. k counts from 1.
std::string MacroTitle(bool isInt, int k, const std::string& name);
std::string MacroTitle(MacroKind kind, int k, const std::string& name);

}  // namespace dx5
