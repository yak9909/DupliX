// DupliX 2 (design v5, 7): the current graph's stored form.
#include "dxg5/graph.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/viewparts.h"
#include "dxg5/xform.h"

namespace dx5 {

namespace {

constexpr MacroDef kMacroDefs[] = {
    {MacroKind::Float, Type::Float, kNumMacros, "macro", "m", "M", "Macro", "macro"},
    {MacroKind::Int, Type::Int, kNumIntMacros, "int_macro", "i", "I", "Int Macro", "imacro"},
    {MacroKind::Float3, Type::Vector, kNumFloat3Macros, "f3_macro", "f3m", "F3M", "Float3 Macro", "f3macro"},
};

const MacroDef* MacroDefBySettingWord(const std::string& word)
{
    for (const MacroDef& def : kMacroDefs)
        if (word == def.settingWord) return &def;
    return nullptr;
}

bool ParseNum(const std::string& s, double* v)
{
    auto r = std::from_chars(s.data(), s.data() + s.size(), *v);
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(*v);
}
template <class T>
bool ParseInt(const std::string& s, T* v, int base = 10)
{
    auto r = std::from_chars(s.data(), s.data() + s.size(), *v, base);
    return r.ec == std::errc() && r.ptr == s.data() + s.size();
}

std::vector<std::string> Split(const std::string& line, size_t restAfter = 0, std::string* rest = nullptr,
                               bool keepLeadingSpaces = false)
{
    std::vector<std::string> t;
    size_t i = 0;
    const size_t n = line.size();
    while (i < n) {
        if (rest && keepLeadingSpaces && t.size() == restAfter) {
            *rest = line.substr(i + 1);  // only the first separator belongs to the fields
            return t;
        }
        while (i < n && line[i] == ' ') i++;
        if (i >= n) break;
        if (rest && restAfter && t.size() == restAfter) {
            *rest = line.substr(i);
            return t;
        }
        size_t j = i;
        while (j < n && line[j] != ' ') j++;
        t.push_back(line.substr(i, j - i));
        i = j;
    }
    if (rest) rest->clear();
    return t;
}

// a node's text on one line: a formula of several lines (design v5 8.3) keeps its line breaks as \n
std::string EscapeLine(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c != '\r') o += c;
    }
    return o;
}
std::string UnescapeLine(const std::string& s)
{
    std::string o;
    for (size_t k = 0; k < s.size(); k++) {
        if (s[k] == '\\' && k + 1 < s.size() && (s[k + 1] == 'n' || s[k + 1] == '\\')) {
            o += s[k + 1] == 'n' ? '\n' : '\\';
            k++;
        } else {
            o += s[k];
        }
    }
    return o;
}

std::string LinkText(const Link& link)
{
    std::string s = " link " + std::to_string(link.from) + " " + std::to_string(link.output);
    if (link.via) s += " via " + std::to_string(link.via);
    return s + "\n";
}

std::string FrameColorText(uint32_t color)
{
    if (!color) return "-";
    char hex[7];
    std::snprintf(hex, sizeof(hex), "%06x", static_cast<unsigned>(color & 0xffffff));
    return hex;
}

bool ParseFrameColor(const std::string& text, uint32_t* color)
{
    if (text == "-") {
        *color = 0;
        return true;
    }
    uint32_t rgb = 0;
    if (text.size() != 6 || !ParseInt(text, &rgb, 16)) return false;
    *color = 0x1000000 | rgb;
    return true;
}

std::string ValueText(const Value& v)
{
    switch (v.type) {
    case Type::Float: return "f:" + Num(v.f);
    case Type::Int: return "i:" + std::to_string(v.i);
    case Type::Bool: return std::string("b:") + (v.i ? "1" : "0");
    case Type::Vector: return "v:" + Num(v.v.x) + "," + Num(v.v.y) + "," + Num(v.v.z);
    case Type::Rotation: return QuatText(v.q);
    case Type::Xform: {
        std::string s = "x:";
        for (int i = 0; i < 16; ++i) s += (i ? "," : "") + Num(v.x[i]);
        return s;
    }
    default: return "";
    }
}

bool ParseNumbers(const std::string& text, double* values, int size)
{
    size_t begin = 0;
    for (int i = 0; i < size; ++i) {
        const size_t end = text.find(',', begin);
        if ((end == std::string::npos) != (i == size - 1) ||
            !ParseNum(text.substr(begin, end - begin), &values[i])) return false;
        if (end != std::string::npos) begin = end + 1;
    }
    return true;
}

bool ParseValue(const std::string& s, Value* v)
{
    if (s.size() >= 6 && s.compare(0, 5, "quat(") == 0 && s.back() == ')') {
        double components[4];
        if (!ParseNumbers(s.substr(5, s.size() - 6), components, 4)) return false;
        const Quat q{components[0], components[1], components[2], components[3]};
        const double norm = std::hypot(std::hypot(q.w, q.x), std::hypot(q.y, q.z));
        if (std::abs(norm - 1) > 1e-12) return false;
        *v = Value::R(q);
        return true;
    }
    if (s.size() < 2 || s[1] != ':') return false;
    const std::string b = s.substr(2);
    switch (s[0]) {
    case 'f': {
        double x = 0;
        if (!ParseNum(b, &x)) return false;
        *v = Value::F(x);
        return true;
    }
    case 'i': {
        int64_t x = 0;
        if (!ParseInt(b, &x)) return false;
        *v = Value::I(x);
        return true;
    }
    case 'b':
        if (b != "0" && b != "1") return false;
        *v = Value::B(b == "1");
        return true;
    case 'v': {
        const size_t c1 = b.find(','), c2 = c1 == std::string::npos ? c1 : b.find(',', c1 + 1);
        Vec3 x;
        if (c2 == std::string::npos || !ParseNum(b.substr(0, c1), &x.x) || !ParseNum(b.substr(c1 + 1, c2 - c1 - 1), &x.y) ||
            !ParseNum(b.substr(c2 + 1), &x.z))
            return false;
        *v = Value::V(x);
        return true;
    }
    case 'x': {
        double matrix[16];
        if (!ParseNumbers(b, matrix, 16)) return false;
        *v = Value::X(matrix);
        return true;
    }
    default: return false;
    }
}

void FillInputs(Node& n, const Graph& g)
{
    n.inputs.clear();
    for (const InputDef& i : InputsOf(g, n)) {
        InputSlot s;
        s.name = i.name;
        s.value = i.dflt;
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
const Node* Graph::FindKey(const std::string& key) const
{
    for (const Node& n : nodes)
        if (n.key == key) return &n;
    return nullptr;
}
Node* Graph::FindKey(const std::string& key)
{
    for (Node& n : nodes)
        if (n.key == key) return &n;
    return nullptr;
}
const Node* Graph::OutputNode() const
{
    for (const Node& n : nodes)
        if (n.type == "output") return &n;
    return nullptr;
}

std::string UniqueKey(const Graph& g, const std::string& want)
{
    if (!g.FindKey(want)) return want;
    for (int k = 2;; k++) {
        const std::string s = want + "_" + std::to_string(k);
        if (!g.FindKey(s)) return s;
    }
}

void RekeyNode(Node& n, const std::string& key)
{
    if (n.key == key) return;
    if (n.body) {
        auto body = std::make_shared<Graph>(*n.body);
        const std::string prefix = n.key + ".";
        auto rename = [&](std::string& inner) {
            if (inner.compare(0, prefix.size(), prefix) == 0) inner.replace(0, n.key.size(), key);
        };
        for (Node& inner : body->nodes) rename(inner.key);
        for (Frame& frame : body->frames)
            for (std::string& member : frame.nodes) rename(member);
        n.body = std::move(body);
    }
    n.key = key;
}

uint32_t AddNode(Graph& g, const std::string& type, const std::string& key, double x, double y)
{
    Node n;
    n.id = g.nextId++;
    n.type = type;
    if (key.empty()) {
        for (int k = 1;; k++) {
            const std::string s = type + std::to_string(k);
            if (!g.FindKey(s)) {
                n.key = s;
                break;
            }
        }
    } else {
        n.key = UniqueKey(g, key);
    }
    n.x = x, n.y = y;
    NormalizeMath(n);
    if (IsMathFamily(n.type) && n.text.empty()) n.text = DefaultMathOp(n.type);
    FillInputs(n, g);
    g.nodes.push_back(n);
    return n.id;
}

const std::vector<InputDef>& InputsOf(const Graph& g, const Node& n)
{
    if (n.body) return n.body->inlets;
    if (const NodeDef* d = DefFor(g, n.type)) return d->inputs;
    static const std::vector<InputDef> empty;
    return empty;
}

const InputDef* InputDefOf(const Graph& g, const Node& n, const std::string& name)
{
    for (const InputDef& in : InputsOf(g, n))
        if (in.name == name) return &in;
    return nullptr;
}

std::vector<OutputDef> OutputsOf(const Graph& g, const Node& n)
{
    if (n.type == "expr") {
        const FormulaSockets s = ReadFormula(n.text);
        std::vector<OutputDef> o;
        for (const std::string& name : s.outputs) o.push_back({name, Type::Any, true});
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

namespace {

// a user's group: from its output back to its first geometry input, each step through its node's first geometry input
int GroupDepth(const UserGroup& u)
{
    thread_local int nested = 0;  // groups call only those before them; a limit all the same
    if (!u.body || nested > 64) return kNotGG;
    struct Guard {
        Guard() { ++nested; }
        ~Guard() { --nested; }
    } guard;
    const Graph& b = *u.body;
    const Node* out = nullptr;
    for (const Node& x : b.nodes)
        if (x.type == "group_output") out = &x;
    const InputSlot* s = nullptr;
    if (out)
        for (const OutputDef& o : u.def.outputs)
            if (o.type == Type::Geometry) {
                s = out->In(o.name);
                break;
            }
    int sum = 0;
    for (size_t steps = 0; s && s->link.from && steps <= b.nodes.size(); ++steps) {
        const Node* n = b.Find(s->link.from);
        if (!n) return kNotGG;
        if (n->type == "param_geo") return sum;
        const int d = DepthChange(b, *n);
        if (d == kNotGG) return kNotGG;
        sum += d;
        const NodeDef* def = DefFor(b, n->type);
        const int k = def ? def->FirstGeometryInput() : -1;
        s = k >= 0 ? n->In(def->inputs[k].name) : nullptr;
    }
    return kNotGG;
}

}  // namespace

int DepthChange(const Graph& g, const Node& n)
{
    const std::string& t = n.type;
    const NodeDef* d = DefFor(g, t);
    if (!d || d->FirstGeometryInput() < 0) return kNotGG;
    if (t == "output" || t == "flatten") return -1;
    if (d->outputs.empty() || d->outputs[0].type != Type::Geometry) return kNotGG;
    if (const UserGroup* u = FindUserGroup(g, t)) return GroupDepth(*u);
    if (d->group) return d->category == "Generate" ? 1 : d->category == "Set" ? 0 : kNotGG;
    if (t == "points" || t == "repeat" || t == "place") return 1;
    if (t.rfind("set_", 0) == 0 || t == "store" || t == "capture" || t == "delete" || t == "merge" || t == "pick" ||
        t == "choose")
        return 0;
    return kNotGG;
}

bool MakesLevel(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    if (!d || d->outputs.empty() || d->outputs[0].type != Type::Geometry) return false;
    const int depth = DepthChange(g, n);
    return n.type == "merge" || n.type == "layer" || (depth != kNotGG && depth > 0) ||
           (depth == kNotGG && FindUserGroup(g, n.type));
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
    if (n.type == "merge") {  // the wired inputs and one more (at least a and b: Rack design 6.5 1)
        int last = 0;
        for (int i = 0; i < (int)n.inputs.size(); i++)
            if (n.inputs[i].link.from) last = i;
        return k <= std::max(1, last + 1);
    }
    if (n.type == "choose") {  // in0..in15 as Merge's (at least in0 and in1); index always
        if (k >= 16) return true;
        int last = 0;
        for (int i = 0; i < 16 && i < (int)n.inputs.size(); i++)
            if (n.inputs[i].link.from) last = i;
        return k <= std::max(1, last + 1);
    }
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
    if (it == Type::Bool)
        return mathOperand && (ot == Type::Float || ot == Type::Int);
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

bool NormalizeMath(Node& n)
{
    if (IsMathFamily(n.type)) return true;
    const MathOpDef* m = FindMathOpByCodeName(n.type);
    if (!m) return false;
    n.type = m->family;
    n.text = m->op;
    return true;
}

const MacroDef& MacroDefFor(MacroKind kind)
{
    return kMacroDefs[static_cast<int>(kind)];
}

bool MacroKindOfNode(const std::string& nodeType, MacroKind* kind)
{
    for (const MacroDef& def : kMacroDefs) {
        if (nodeType != def.nodeType) continue;
        if (kind) *kind = def.kind;
        return true;
    }
    return false;
}

std::string MacroCodeName(MacroKind kind, int k)
{
    return MacroDefFor(kind).codePrefix + std::to_string(k + 1);
}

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

std::string MacroTitle(bool isInt, int k, const std::string& name)
{
    return MacroTitle(ScalarMacroKind(isInt), k, name);
}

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
    if (w == "float") return Type::Float;
    return Type::Any;
}

std::string SerializeBody(const Graph& g, bool top);
bool ParseBody(const std::string& text, Graph* g);

std::string WriteParam(const InputDef& i)
{
    const std::string value = ValueText(i.dflt);
    return "gparam " + i.name + " " + TypeWord(i.type) + " " + (i.structural ? "1" : "0") + " " +
           (i.field ? "1" : "0") + " " + (value.empty() ? "-" : value) + "\n";
}

std::string Serialize(const Graph& g) { return SerializeBody(g, true); }

std::string SerializeBody(const Graph& g, bool top)
{
    std::string s;
    if (top) {
        s = "DupliX graph " + std::to_string(kFormatVersion) + "\n";
        s += "revision " + std::to_string(g.revision) + "\n";
    }
    s += "nextid " + std::to_string(g.nextId) + "\n";
    if (top)
        for (const UserGroup& u : g.groups) {
            s += "group " + u.name + " 0\n";
            for (const InputDef& i : u.def.inputs) s += WriteParam(i);
            for (const OutputDef& o : u.def.outputs) s += "gout " + o.name + " " + TypeWord(o.type) + " " + (o.field ? "1" : "0") + "\n";
            if (u.body) s += SerializeBody(*u.body, false);
            s += "end\n";
        }
    for (const MacroDef& def : kMacroDefs) {
        const MacroSetting* ms = MacroSettings(g, def.kind);
        for (int k = 0; k < def.count; k++) {
            const MacroSetting& m = ms[k];
            if (m.name.empty() && m.sliderMin == 0 && m.sliderMax == 100) continue;
            s += std::string(def.settingWord) + " " + std::to_string(k + 1) + " " + Num(m.sliderMin) + " " + Num(m.sliderMax);
            if (!m.name.empty()) s += " " + m.name;
            s += "\n";
        }
    }
    for (const Node& n : g.nodes) {
        s += "node " + std::to_string(n.id) + " " + n.type + " " + Num(n.x) + " " + Num(n.y) + " " + n.key;
        if (n.salt) {
            char b[32];
            std::snprintf(b, sizeof(b), "%llx", (unsigned long long)n.salt);
            s += std::string(" salt=") + b;
        }
        if (n.setting) s += " setting=" + std::to_string(n.setting);
        // The level an operation works on, and Set's space (design v5 20.4)
        if (!n.level.empty()) s += " level=" + n.level;
        if (!n.from.empty()) s += " from=" + n.from;
        if (n.space == 1) s += " space=world";
        const bool math = IsMathFamily(n.type);
        if (math) s += " op=" + n.text;
        s += "\n";
        if (n.body) {
            s += "group_body " + std::to_string(n.id) + "\n";
            for (const InputDef& in : n.body->inlets) s += WriteParam(in);
            s += SerializeBody(*n.body, false);
            s += "end\n";
        }
        for (const InputSlot& in : n.inputs) {
            if (in.link.from) {
                s += "in " + std::to_string(n.id) + " " + in.name + LinkText(in.link);
            } else {
                const std::string v = ValueText(in.value);
                if (!v.empty()) s += "in " + std::to_string(n.id) + " " + in.name + " const " + v + "\n";
                for (int a = 0; a < 3; a++)  // a vector input's wired components
                    if (in.part[a].from)
                        s += "in " + std::to_string(n.id) + " " + in.name + "." + char('x' + a) + LinkText(in.part[a]);
            }
        }
        if (!n.text.empty() && !math) s += "text " + std::to_string(n.id) + " " + EscapeLine(n.text) + "\n";
        if (!n.label.empty()) s += "label " + std::to_string(n.id) + " " + EscapeLine(n.label) + "\n";
    }
    for (const Reroute& r : g.reroutes) {
        s += "reroute " + std::to_string(r.id) + " " + Num(r.x) + " " + Num(r.y);
        if (r.toNode) s += " input " + std::to_string(r.toNode) + " " + r.toInput;
        else if (r.fromReroute) s += " reroute " + std::to_string(r.fromReroute);
        else s += " node " + std::to_string(r.fromNode) + " " + std::to_string(r.fromOutput);
        if (r.openEnd) s += " open";
        s += "\n";
    }
    for (const Frame& f : g.frames) {
        const std::string id = std::to_string(f.id);
        s += "frame " + id + " " + std::to_string(f.parent) + " " + FrameColorText(f.color) + " " + EscapeLine(f.name) + "\n";
        for (const std::string& key : f.nodes) s += "fnode " + id + " " + key + "\n";
        for (uint32_t reroute : f.reroutes) s += "freroute " + id + " " + std::to_string(reroute) + "\n";
    }
    for (const std::string& l : g.unknownLines) s += l + "\n";
    return s;
}

NodeDef UserGroupDef(const std::string& name, std::vector<InputDef> in, std::vector<OutputDef> out)
{
    NodeDef d;
    d.name = name, d.label = name, d.category = "Group", d.group = true;
    d.inputs = std::move(in), d.outputs = std::move(out);
    return d;
}

bool Parse(const std::string& text, Graph* out, std::string* error)
{
    const size_t end = text.find('\n');
    std::string first = text.substr(0, end);
    if (!first.empty() && first.back() == '\r') first.pop_back();
    const auto fields = Split(first);
    int version = 0;
    if (fields.size() != 3 || fields[0] != "DupliX" || fields[1] != "graph" || !ParseInt(fields[2], &version)) {
        if (error) *error = "not a DupliX graph";
        return false;
    }
    if (version != kFormatVersion) {
        if (error) *error = "unsupported graph version: " + std::to_string(version);
        return false;
    }
    Graph graph;
    if (!ParseBody(text, &graph)) {
        if (error) *error = "invalid graph data";
        return false;
    }
    TidyViewParts(graph);
    *out = std::move(graph);
    return true;
}

// Read lines into g (which may already hold the groups a body may use).
// Read a group record, retaining nested records for the recursive graph parser.
bool ReadGroupBlock(const std::string& text, size_t& pos, Graph& body, std::vector<InputDef>& ins,
                    std::vector<OutputDef>& outs, const char* fieldContext)
{
    std::string bodyText = "DupliX graph " + std::to_string(kFormatVersion) + "\n";
    int depth = 0;
    while (pos < text.size()) {
        const size_t end = std::min(text.find('\n', pos), text.size());
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto words = Split(line);
        if (!words.empty() && words[0] == "end") {
            if (depth == 0) return ParseBody(bodyText, &body);
            --depth;
        } else if (depth == 0 && words.size() >= 6 && words[0] == "gparam") {
            InputDef in;
            in.name = words[1], in.type = WordType(words[2]), in.structural = words[3] == "1", in.field = words[4] == "1";
            in.softMin = 0, in.softMax = 100;
            if (words[5].compare(0, 2, "j:") == 0) return false;
            if (words[5] != "-") ParseValue(words[5], &in.dflt);
            if (in.type != Type::Geometry && in.field) in.context = fieldContext;
            ins.push_back(in);
            continue;
        } else if (depth == 0 && words.size() >= 4 && words[0] == "gout") {
            outs.push_back({words[1], WordType(words[2]), words[3] == "1"});
            continue;
        } else if (!words.empty() && (words[0] == "group_body" || words[0] == "group")) {
            ++depth;
        }
        bodyText += line + "\n";
    }
    return false;
}

bool ParseBody(const std::string& text, Graph* gp)
{
    Graph& g = *gp;
    size_t pos = 0;
    bool header = false;
    while (pos <= text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) {
            if (e >= text.size()) break;
            continue;
        }
        if (!header) {
            header = true;
            continue;
        }
        std::string rest;
        auto t = Split(line);
        if (t.empty()) continue;
        const std::string w = t[0];  // a copy: t is split again below
        bool known = true;
        if (w == "group" && t.size() >= 3) {
            UserGroup u;
            u.name = t[1];
            auto b = std::make_shared<Graph>();
            b->groups = g.groups;  // the groups before it
            std::vector<InputDef> ins;
            std::vector<OutputDef> outs;
            if (!ReadGroupBlock(text, pos, *b, ins, outs, "make")) return false;
            u.def = UserGroupDef(u.name, std::move(ins), std::move(outs));
            u.body = b;
            if (!ReservedName(u.name) && !FindUserGroup(g, u.name)) g.groups.push_back(u);
            continue;
        }
        if (w == "group_body" && t.size() == 2) {
            uint32_t id = 0;
            Node* n = ParseInt(t[1], &id) ? g.Find(id) : nullptr;
            if (!n || n->type != "each" || n->body) return false;
            auto b = std::make_shared<Graph>();
            b->groups = g.groups;
            std::vector<OutputDef> outs;
            if (!ReadGroupBlock(text, pos, *b, b->inlets, outs, "geometry") || !outs.empty() ||
                b->inlets.empty() || b->inlets.front().name != "geometry" || b->inlets.front().type != Type::Geometry) return false;
            n->body = b;
            FillInputs(*n, g);
            continue;
        }
        if (w == "revision" && t.size() >= 2) {
            known = ParseInt(t[1], &g.revision);
        } else if (w == "nextid" && t.size() >= 2) {
            known = ParseInt(t[1], &g.nextId);
        } else if (const MacroDef* def = MacroDefBySettingWord(w); def && t.size() >= 4) {
            t = Split(line, 4, &rest);
            int k = 0;
            double lo = 0, hi = 0;
            if (ParseInt(t[1], &k) && k >= 1 && k <= def->count && ParseNum(t[2], &lo) && ParseNum(t[3], &hi))
                MacroSettings(g, def->kind)[k - 1] = {rest, lo, hi};
            else known = false;
        } else if (w == "node" && t.size() >= 6) {
            Node n;
            n.type = t[2];
            n.key = t[5];
            if (ParseInt(t[1], &n.id) && n.id && ParseNum(t[3], &n.x) && ParseNum(t[4], &n.y) && !g.Find(n.id) && !g.FindKey(n.key)) {
                for (size_t k = 6; k < t.size(); k++) {
                    const std::string& o = t[k];
                    if (o.rfind("op=", 0) == 0 && IsMathFamily(n.type)) n.text = o.substr(3);
                    else if (o.rfind("op=", 0) == 0 && n.type == "rotate") return false;
                    else if (o.rfind("zone=", 0) == 0) return false;
                    else if (o.rfind("salt=", 0) == 0) ParseInt(o.substr(5), &n.salt, 16);
                    else if (o.rfind("setting=", 0) == 0) ParseInt(o.substr(8), &n.setting);
                    else if (o.rfind("level=", 0) == 0) n.level = o.substr(6);
                    else if (o.rfind("from=", 0) == 0 && n.type == "pick") n.from = o.substr(5);
                    else if (o == "space=world") n.space = 1;
                }
                if (!n.from.empty() && !n.level.empty()) return false;
                FillInputs(n, g);
                g.nodes.push_back(n);
            } else {
                known = false;
            }
        } else if (w == "in" && t.size() >= 5) {
            uint32_t id = 0;
            Node* n = ParseInt(t[1], &id) ? g.Find(id) : nullptr;
            InputSlot s;
            s.name = t[2];
            bool ok = n != nullptr;
            if (ok && t[3] == "const") {
                // A removed saved-value tag is an error. Keep other unreadable records as before.
                if (t[4].compare(0, 2, "j:") == 0) return false;
                ok = ParseValue(t[4], &s.value);
            } else if (ok && t[3] == "link" && t.size() >= 6) {
                ok = ParseInt(t[4], &s.link.from) && ParseInt(t[5], &s.link.output);
                uint32_t via = 0;
                if (t.size() >= 8 && t[6] == "via" && ParseInt(t[7], &via)) s.link.via = via;
            } else ok = false;
            std::string base;
            int axis = -1;
            const bool part = ok && s.link.from && PartName(s.name, &base, &axis) && n->In(base);
            if (part) {
                InputSlot* have = n->In(base);
                have->part[axis] = s.link;
                have->link = {};
            } else if (ok) {
                if (InputSlot* have = n->In(s.name)) {
                    if (s.link.from) have->link = s.link;
                    else have->value = s.value;
                } else {
                    n->inputs.push_back(s);  // an input this build does not know: kept
                }
            } else {
                known = false;
            }
        } else if (w == "reroute" && t.size() >= 6) {
            Reroute r;
            known = ParseInt(t[1], &r.id) && r.id && !g.FindReroute(r.id) && ParseNum(t[2], &r.x) && ParseNum(t[3], &r.y);
            if (t[4] == "input") {
                known = known && t.size() >= 7 && ParseInt(t[5], &r.toNode) && r.toNode;
                if (known) r.toInput = t[6];
            } else if (t[4] == "reroute") {
                known = known && ParseInt(t[5], &r.fromReroute);
                r.openEnd = t.size() >= 7 && t[6] == "open";
            } else {
                known = known && t[4] == "node" && t.size() >= 7 && ParseInt(t[5], &r.fromNode) && ParseInt(t[6], &r.fromOutput);
                r.openEnd = t.size() >= 8 && t[7] == "open";
            }
            if (known) g.reroutes.push_back(std::move(r));
        } else if (w == "frame" && t.size() >= 4) {
            Frame f;
            t = Split(line, 4, &rest, true);
            known = ParseInt(t[1], &f.id) && f.id && !g.FindFrame(f.id) && ParseInt(t[2], &f.parent) && ParseFrameColor(t[3], &f.color);
            if (known) {
                f.name = UnescapeLine(rest);
                g.frames.push_back(std::move(f));
            }
        } else if ((w == "fnode" || w == "freroute") && t.size() >= 3) {
            uint32_t id = 0, reroute = 0;
            Frame* f = ParseInt(t[1], &id) ? g.FindFrame(id) : nullptr;
            if (f && w == "fnode") f->nodes.push_back(t[2]);
            else if (f && ParseInt(t[2], &reroute)) f->reroutes.push_back(reroute);
            else known = false;
        } else if (w == "label" && t.size() >= 2) {  // a Rack duplication's name
            t = Split(line, 2, &rest);
            uint32_t id = 0;
            Node* n = ParseInt(t[1], &id) ? g.Find(id) : nullptr;
            if (n) n->label = UnescapeLine(rest);
            else known = false;
        } else if (w == "text" && t.size() >= 2) {
            t = Split(line, 2, &rest);
            uint32_t id = 0;
            Node* n = ParseInt(t[1], &id) ? g.Find(id) : nullptr;
            if (n) n->text = UnescapeLine(rest);
            else known = false;
        } else {
            known = false;
        }
        if (!known) g.unknownLines.push_back(line);
        if (e >= text.size()) break;
    }
    for (const Node& n : g.nodes)
        if (n.type == "each" && !n.body) return false;
    // wires from nodes that are not there are dropped
    for (Node& n : g.nodes)
        for (InputSlot& s : n.inputs) {
            if (s.link.from && !g.Find(s.link.from)) s.link = {};
            for (Link& p : s.part)
                if (p.from && !g.Find(p.from)) p = {};
        }
    for (const Node& n : g.nodes)
        if (n.id >= g.nextId) g.nextId = n.id + 1;
    for (const Frame& f : g.frames)
        if (f.id >= g.nextId) g.nextId = f.id + 1;
    for (const Reroute& r : g.reroutes)
        if (r.id >= g.nextId) g.nextId = r.id + 1;
    TidyViewParts(g);
    return true;
}

}  // namespace dx5
