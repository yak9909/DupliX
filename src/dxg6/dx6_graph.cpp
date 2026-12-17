// DupliX 2 (design 02, 05): the graph: lookups, node creation, outputs and inputs, the wires allowed, macros.
#include "dxg6/graph.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <string_view>

#include "dxg6/geometry.h"  // BuiltinAttrs (D56: the rows' types)

#include "dxg6/lang_ast.h"

namespace dx5 {

namespace {

constexpr MacroDef kMacroDefs[] = {
    {MacroKind::Float, Type::Float, kNumMacros, "macro", "m", "M", "Macro", "macro"},
    {MacroKind::Int, Type::Int, kNumIntMacros, "int_macro", "i", "I", "Int Macro", "imacro"},
    {MacroKind::Float3, Type::Vector, kNumFloat3Macros, "f3_macro", "f3m", "F3M", "Float3 Macro", "f3macro"},
};

void FillInputs(Node& n, const Graph& g)
{
    n.inputs.clear();
    for (const InputDef& i : InputsOf(g, n)) {
        InputSlot s;
        s.name = i.name;
        s.value = i.dflt;
        if (i.type == Type::Geometry || i.type == Type::Layer) s.value.type = i.type;  // no value of its own
        const Type type = MathInputType(g, n, static_cast<int>(n.inputs.size()));
        if (type != Type::Any) s.value.type = type;
        n.inputs.push_back(s);
    }
}

}  // namespace

InputSlot* Node::In(const std::string& name)
{
    for (InputSlot& s : inputs)
        if (s.name == name) return &s;
    return nullptr;
}
const InputSlot* Node::In(const std::string& name) const
{
    for (const InputSlot& s : inputs)
        if (s.name == name) return &s;
    return nullptr;
}

Node* Graph::Find(uint32_t id)
{
    for (Node& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}
const Node* Graph::Find(uint32_t id) const
{
    for (const Node& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}
Frame* Graph::FindFrame(uint32_t id)
{
    for (Frame& f : frames)
        if (f.id == id) return &f;
    return nullptr;
}
const Frame* Graph::FindFrame(uint32_t id) const
{
    for (const Frame& f : frames)
        if (f.id == id) return &f;
    return nullptr;
}
Reroute* Graph::FindReroute(uint32_t id)
{
    for (Reroute& r : reroutes)
        if (r.id == id) return &r;
    return nullptr;
}
const Reroute* Graph::FindReroute(uint32_t id) const
{
    for (const Reroute& r : reroutes)
        if (r.id == id) return &r;
    return nullptr;
}
const Node* Graph::OutputNode() const
{
    for (const Node& n : nodes)
        if (n.type == "output" && n.owner == 0) return &n;
    return nullptr;
}

uint32_t AddNode(Graph& g, const std::string& type, double x, double y, uint32_t owner, int lane)
{
    Node n;
    n.id = g.nextId++;
    n.type = type;
    n.x = x, n.y = y;
    n.owner = owner, n.lane = lane;
    NormalizeMath(n);
    if (IsMathFamily(n.type) && n.text.empty()) n.text = DefaultMathOp(n.type);
    if (const NodeDef* d = DefFor(g, n.type); d && d->setting == "layer") n.setting = -1;
    FillInputs(n, g);
    g.nodes.push_back(n);
    return n.id;
}

bool NormalizeMath(Node& n)
{
    if (IsMathFamily(n.type)) return true;
    const MathOpDef* m = FindMathOpByCodeName(n.type);
    if (!m) return false;
    n.type = m->family;
    n.text = m->op;
    return true;
}

const std::vector<InputDef>& InputsOf(const Graph& g, const Node& n)
{
    if (const NodeDef* d = DefFor(g, n.type)) return d->inputs;
    static const std::vector<InputDef> empty;
    return empty;
}

namespace {

// D56: a Set Attributes row's input: the attribute's type and default (01), a field. X / Y / Z are the position's
// components; a named attribute takes any type (Any, 0 when nothing is typed)
const InputDef* AttrRowDef(const std::string& input)
{
    static const std::map<std::string, InputDef> table = [] {
        std::map<std::string, InputDef> t;
        auto add = [&](const std::string& attr, Type type, const Value& dflt, const std::string& label) {
            InputDef d;
            d.name = "@" + attr, d.type = type, d.dflt = dflt, d.field = true, d.label = label;
            d.softMin = 0, d.softMax = type == Type::Float ? 1 : 100;
            t.emplace(d.name, d);
        };
        add("x", Type::Float, Value::F(0), "X");
        add("y", Type::Float, Value::F(0), "Y");
        add("z", Type::Float, Value::F(0), "Z");
        for (const BuiltinAttr& b : BuiltinAttrs()) {
            std::string label = SocketLabel(b.name);
            if (b.name == "t_i") label = "Start Time";
            add(b.name, b.type, b.dflt, label);
        }
        add("world.position", Type::Vector, Value::V({0, 0, 0}), "World Position");
        Value identity;
        identity.type = Type::Xform;  // its x is the identity
        add("conv", Type::Xform, identity, "Conv");
        InputDef any;
        any.type = Type::Any, any.dflt = Value::F(0), any.field = true;
        t.emplace("", any);
        return t;
    }();
    if (auto it = table.find(input); it != table.end()) return &it->second;
    return &table.at("");  // a named attribute (its label is its name: the editor writes it)
}

}  // namespace

const InputDef* InputDefOf(const Graph& g, const Node& n, const std::string& name)
{
    if (n.type == "set_attr" && IsAttrRow(name)) return AttrRowDef(name);
    for (const InputDef& in : InputsOf(g, n))
        if (in.name == name) return &in;
    return nullptr;
}

std::vector<OutputDef> OutputsOf(const Graph& g, const Node& n)
{
    if (n.type == "expr") {
        // `name = formula` (or `name = (x: e, y: e)`, one output per name: plan E Task 2)
        std::vector<OutputDef> o;
        Program p;
        Diag d;
        if (ParseProgram(n.text + ";", &p, &d) && p.stmts.size() == 1 && p.stmts[0].kind == Stmt::Value) {
            const Stmt& s = p.stmts[0];
            if (s.value && s.value->kind == Expr::Tuple)
                for (const auto& part : s.value->named) o.push_back({part.first, Type::Any, true});
            else
                o.push_back({s.name, Type::Any, true});
        }
        if (o.empty()) o.push_back({"value", Type::Any, true});
        return o;
    }
    if (const MathOpDef* m = MathOpOf(n)) return {{"value", m->out, true}};
    const NodeDef* d = DefFor(g, n.type);
    if (!d) return {};
    auto outputs = d->outputs;
    if (n.type == "separate_xyz")
        for (int k = 0; k < (int)outputs.size(); ++k) outputs[k].type = OutputType(g, n, k);
    return outputs;
}

const UserGroup* FindUserGroup(const Graph& g, const std::string& name)
{
    for (const UserGroup& u : g.groups)
        if (u.name == name) return &u;
    return nullptr;
}

const NodeDef* DefFor(const Graph& g, const std::string& type)
{
    if (const NodeDef* d = FindDef(type)) return d;
    const UserGroup* u = FindUserGroup(g, type);
    return u ? &u->def : nullptr;
}

NodeDef UserGroupDef(const UserGroup& u)
{
    NodeDef d;
    d.name = u.name, d.label = u.name, d.category = "Group", d.group = true;
    d.inputs = u.params;
    if (u.body)
        if (const Node* r = u.body->Find(u.result)) {
            const std::vector<OutputDef> outs = OutputsOf(*u.body, *r);
            if (!outs.empty()) d.outputs.push_back(outs[0]);
        }
    for (const InputDef& in : d.inputs)
        if (in.name == "seed") d.usesSeed = true;
    return d;
}

bool LinkAllowed(const Graph& g, uint32_t from, uint32_t toNode)
{
    const Node* f = g.Find(from);
    const Node* t = g.Find(toNode);
    if (!f || !t) return false;
    const std::vector<OutputDef> outs = OutputsOf(g, *f);
    if (!outs.empty() && outs[0].type == Type::Geometry) return f->owner == t->owner && f->lane == t->lane;
    // a value: from t's container outwards to the drawn body
    uint32_t owner = t->owner;
    int lane = t->lane;
    for (size_t steps = 0; steps <= g.nodes.size(); ++steps) {
        if (f->owner == owner && f->lane == lane) return true;
        if (!owner) return false;
        const Node* c = g.Find(owner);
        if (!c) return false;
        owner = c->owner, lane = c->lane;
    }
    return false;
}

std::string TextPart(const std::string& text, const std::string& part)
{
    size_t at = 0;
    while (at <= text.size()) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        if (part.empty()) return line;
        if (line.size() > part.size() && line.compare(0, part.size(), part) == 0 && line[part.size()] == ':')
            return line.substr(part.size() + 1);
        at = end + 1;
    }
    return "";
}

std::string WithTextPart(const std::string& text, const std::string& part, const std::string& value)
{
    std::string out = part.empty() ? value : TextPart(text, "");
    for (const char* p : {"rows", "keys"}) {
        const std::string v = part == p ? value : TextPart(text, p);
        if (!v.empty()) out += std::string("\n") + p + ":" + v;
    }
    return out;
}

std::string WithoutDefaultKeys(const std::string& text)
{
    auto words = [](const std::string& s) {
        std::vector<std::string> w;
        for (size_t at = 0; at < s.size();) {
            const size_t sp = std::min(s.find(' ', at), s.size());
            if (sp > at) w.push_back(s.substr(at, sp - at));
            at = sp + 1;
        }
        return w;
    };
    const std::vector<std::string> keys = words(TextPart(text, "keys"));
    if (keys.empty()) return text;
    const std::string rows = TextPart(text, "rows");
    const size_t n = words(rows.empty() ? TextPart(text, "") : rows).size();
    bool plain = keys.size() <= n;
    for (size_t i = 0; plain && i < keys.size(); i++) plain = keys[i] == std::to_string(i * 16);
    return plain ? WithTextPart(text, "keys", "") : text;
}

const MathOpDef* MathOpOf(const Node& n) { return IsMathFamily(n.type) ? FindMathOp(n.type, n.text) : nullptr; }

Type OutputType(const Graph& g, const Node& n, int output)
{
    if (const MathOpDef* m = MathOpOf(n)) return m->out;
    const NodeDef* d = DefFor(g, n.type);
    if (!d || output < 0 || output >= (int)d->outputs.size()) return Type::Any;
    if (n.type == "separate_xyz") {
        const InputSlot* input = n.In("vector");
        if (input && !HasAdapter(*input)) {
            const Node* from = g.Find(input->link.from);
            if (from && from->type != "separate_xyz") {
                const Type type = OutputType(g, *from, input->link.output);
                return type == Type::Any ? Type::Any : Type::Float;
            }
        }
    }
    return d->outputs[output].type;
}

bool InputVisible(const Graph&, const Node& n, int k)
{
    if (!IsMathFamily(n.type)) return true;
    const MathOpDef* m = MathOpOf(n);
    return m && k < m->arity;
}

Type MathInputType(const Graph&, const Node& n, int k)
{
    const MathOpDef* m = MathOpOf(n);
    return m && k >= 0 && k < m->arity ? m->inTypes[k] : Type::Any;
}

bool TypeFits(Type ot, Type it, bool mathOperand)
{
    if (it == ot) return true;
    if (it == Type::Geometry || ot == Type::Geometry) return false;
    if (it == Type::Any || ot == Type::Any) return true;
    if (it == Type::Rotation) return ot == Type::Vector;
    if (it == Type::Bool) return mathOperand && (ot == Type::Float || ot == Type::Int);
    // Bool already broadcasts in value conversion. A float3 socket only accepts numeric broadcasts.
    if (it == Type::Vector && ot == Type::Bool) return false;
    Value in, out;
    in.type = ot;
    return Convert(in, it, &out);
}

bool LinkActive(const Graph& g, const Node& n, int k)
{
    if (k < 0 || k >= (int)n.inputs.size()) return false;
    const InputSlot& s = n.inputs[k];
    if (!s.link.from) return true;
    const bool math = IsMathFamily(n.type);
    Type expected = Type::Rotation;
    if (math) {
        const MathOpDef* m = MathOpOf(n);
        if (!m || k >= m->arity) return false;
        expected = m->inTypes[k];
    } else {
        const InputDef* in = InputDefOf(g, n, s.name);
        if (!in || in->type != Type::Rotation) return true;
    }
    const Node* f = g.Find(s.link.from);
    if (!f) return false;
    return TypeFits(OutputType(g, *f, s.link.output), expected, math);
}

const MacroDef& MacroDefFor(MacroKind kind) { return kMacroDefs[static_cast<int>(kind)]; }

bool MacroKindOfNode(const std::string& nodeType, MacroKind* kind)
{
    for (const MacroDef& def : kMacroDefs) {
        if (nodeType != def.nodeType) continue;
        if (kind) *kind = def.kind;
        return true;
    }
    return false;
}

std::string MacroCodeName(MacroKind kind, int k) { return MacroDefFor(kind).codePrefix + std::to_string(k + 1); }

bool MacroName(const std::string& name, MacroKind* kind, int* k)
{
    for (const MacroDef& def : kMacroDefs) {
        const size_t p = std::string_view(def.codePrefix).size();
        if (name.size() <= p || name.compare(0, p, def.codePrefix) != 0 || name[p] < '1' || name[p] > '9') continue;
        const char* end = name.data() + name.size();
        int number = 0;
        const auto found = std::from_chars(name.data() + p, end, number);
        if (found.ec != std::errc() || found.ptr != end || number > def.count) continue;
        if (kind) *kind = def.kind;
        if (k) *k = number - 1;
        return true;
    }
    return false;
}

const MacroSetting* MacroSettings(const Graph& g, MacroKind kind)
{
    switch (kind) {
    case MacroKind::Int: return g.intMacros;
    case MacroKind::Float3: return g.float3Macros;
    case MacroKind::Float: return g.macros;
    }
    return nullptr;
}

MacroSetting* MacroSettings(Graph& g, MacroKind kind)
{
    return const_cast<MacroSetting*>(MacroSettings(static_cast<const Graph&>(g), kind));
}

std::string MacroLabel(const Graph& g, MacroKind kind, int k)
{
    const MacroDef& def = MacroDefFor(kind);
    if (k < 0 || k >= def.count) return "";
    const MacroSetting& m = MacroSettings(g, kind)[k];
    return m.name.empty() ? std::string(def.label) + " " + std::to_string(k + 1) : m.name;
}

std::string MacroTitle(bool isInt, int k, const std::string& name) { return MacroTitle(ScalarMacroKind(isInt), k, name); }

std::string MacroTitle(MacroKind kind, int k, const std::string& name)
{
    const std::string tag = MacroDefFor(kind).titlePrefix + std::to_string(k);
    return name.empty() ? tag : tag + " (" + name + ")";
}

std::string TypeWord(Type t)
{
    switch (t) {
    case Type::Geometry: return "geometry";
    case Type::Int: return "int";
    case Type::Bool: return "bool";
    case Type::Vector: return "float3";
    case Type::Rotation: return "rotation";
    case Type::Xform: return "xform";
    case Type::Layer: return "layer";
    case Type::Float: return "float";
    default: return "any";
    }
}
Type WordType(const std::string& w)
{
    if (w == "geometry") return Type::Geometry;
    if (w == "int") return Type::Int;
    if (w == "bool") return Type::Bool;
    if (w == "float3") return Type::Vector;
    if (w == "rotation") return Type::Rotation;
    if (w == "xform") return Type::Xform;
    if (w == "layer") return Type::Layer;
    if (w == "float") return Type::Float;
    return Type::Any;
}

}  // namespace dx5
