// DupliX 2 (design v5, 7): the graph's stored form and the conversion of version 1 graphs.
#include "dxg5/graph.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>

#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/viewparts.h"
#include "dxg5/xform.h"
#include "graph/graph.h"

namespace dx5 {

namespace {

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

// A formula saved by P1.5 read a named attribute by its bare name (ix); now a bare unknown name is an input
// (design v5 8.3, 16 4), so on reading, a name the formula uses that has no input slot becomes attr("ix").
void MigrateFormula(Node& n)
{
    const FormulaSockets fs = ReadFormula(n.text);
    std::set<std::string> bare;
    for (const std::string& name : fs.inputs)
        if (!n.In(name) && !(IsFormulaBuiltinName(name) && (name[0] == 'm' || name[0] == 'i'))) bare.insert(name);  // a macro gets its input (WireAllExprMacros)
    if (bare.empty()) return;
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(n.text, &lines, &d)) return;
    std::string text;
    for (const FormulaLine& l : lines) {
        std::unique_ptr<Expr> e;
        if (!ParseExpr(PrintExpr(*l.expr), &e, &d)) return;
        std::function<void(Expr&)> walk = [&](Expr& x) {
            if (x.kind == Expr::Name && bare.count(x.text)) {
                auto s = std::make_unique<Expr>();
                s->kind = Expr::Str, s->text = x.text;
                x.kind = Expr::Call, x.text = "attr";
                x.args.clear();
                x.args.push_back(std::move(s));
                return;
            }
            if (x.kind == Expr::Member && x.args[0]->kind == Expr::Name && x.args[0]->text == "parent") return;
            for (auto& a : x.args) walk(*a);
            for (auto& a : x.named) walk(*a.second);
        };
        walk(*e);
        if (!text.empty()) text += "\n";
        text += lines.size() == 1 && l.name == "value" ? PrintExpr(*e) : l.name + " = " + PrintExpr(*e);
    }
    n.text = text;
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
    case Type::Int3: return "j:" + std::to_string(RoundHalfAway(v.v.x)) + "," +
                             std::to_string(RoundHalfAway(v.v.y)) + "," + std::to_string(RoundHalfAway(v.v.z));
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
        *v = Value::F(CleanFloat(x));  // a value an older editor stored as 0.09999999999999995 reads as 0.1 (11/30)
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
    case 'j': {
        const size_t c1 = b.find(','), c2 = c1 == std::string::npos ? c1 : b.find(',', c1 + 1);
        int64_t x = 0, y = 0, z = 0;
        if (c2 == std::string::npos || !ParseInt(b.substr(0, c1), &x) || !ParseInt(b.substr(c1 + 1, c2 - c1 - 1), &y) ||
            !ParseInt(b.substr(c2 + 1), &z)) return false;
        *v = Value::I3(x, y, z);
        return true;
    }
    case 'v': {
        const size_t c1 = b.find(','), c2 = c1 == std::string::npos ? c1 : b.find(',', c1 + 1);
        Vec3 x;
        if (c2 == std::string::npos || !ParseNum(b.substr(0, c1), &x.x) || !ParseNum(b.substr(c1 + 1, c2 - c1 - 1), &x.y) ||
            !ParseNum(b.substr(c2 + 1), &x.z))
            return false;
        *v = Value::V({CleanFloat(x.x), CleanFloat(x.y), CleanFloat(x.z)});
        return true;
    }
    case 'r': {  // Rotation constants through version 5
        Rot matrix;
        if (!ParseNumbers(b, matrix.m, 9)) return false;
        *v = Value::R(ToQuat(matrix));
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
    const NodeDef* d = DefFor(g, n.type);
    if (!d) return;
    for (const InputDef& i : d->inputs) {
        InputSlot s;
        s.name = i.name;
        s.value = i.dflt;
        const Type type = MathInputType(g, n, static_cast<int>(n.inputs.size()));
        if (type != Type::Any) s.value.type = type;
        n.inputs.push_back(s);
    }
}

// ---- version 1 ----

struct KeyMap {
    const char* v1;
    const char* v5;
};

const char* MapKey(const std::string& v1Type, const std::string& key)
{
    static const struct {
        const char* type;
        KeyMap keys[10];
    } maps[] = {
        {"Grid", {{"countX", "cx"}, {"countY", "cy"}, {"countZ", "cz"}, {"spacingX", "sx"}, {"spacingY", "sy"}, {"spacingZ", "sz"}}},
        {"Circle", {{"count", "count"}, {"radius", "radius"}, {"startAngle", "start_angle"}, {"sweep", "sweep"}, {"align", "align"}}},
        {"Line", {{"count", "count"}, {"length", "length"}, {"angle", "angle"}}},
        {"Transform", {{"rotX", "rotation_x"}, {"rotY", "rotation_y"}, {"rotZ", "rotation_z"}, {"scale", "scale"}, {"pivot", "pivot"}}},
        {"Modify", {{"rotX", "rotation_x"}, {"rotY", "rotation_y"}, {"rotZ", "rotation_z"}, {"scale", "scale"}, {"opacity", "opacity"}}},
        {"Output", {{"copyScale", "copy_scale"}}},
    };
    for (const auto& m : maps) {
        if (v1Type != m.type) continue;
        for (const KeyMap& k : m.keys)
            if (k.v1 && key == k.v1) return k.v5;
    }
    return nullptr;
}

std::string LowerName(const std::string& s)
{
    std::string o = s;
    for (char& c : o)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return o;
}

// base + depth x macro as a formula ("10 + 2*m2", "-0.5*m2 + m3", "m1")
std::string FormulaOf(const dxg::Input& in)
{
    std::vector<std::string> terms;
    std::vector<std::string> links;
    for (const dxg::Link& l : in.links) {
        const int k = dxg::MacroIndex(l.src);
        if (k < 0) continue;  // a source this build does not read (it read 0)
        const std::string m = "m" + std::to_string(k + 1);
        if (l.depth == 1) links.push_back(m);
        else if (l.depth == -1) links.push_back("-" + m);
        else links.push_back(Num(l.depth) + "*" + m);
    }
    if (in.base != 0 || links.empty()) terms.push_back(Num(in.base));
    for (auto& l : links) terms.push_back(l);
    std::string s;
    for (size_t i = 0; i < terms.size(); i++) {
        const std::string& t = terms[i];
        if (i == 0) s = t;
        else if (!t.empty() && t[0] == '-') s += " - " + t.substr(1);
        else s += " + " + t;
    }
    return s;
}

bool PlainMacro(const dxg::Input& in, int* k)
{
    if (in.base != 0 || in.links.size() != 1 || in.links[0].depth != 1) return false;
    *k = dxg::MacroIndex(in.links[0].src);
    return *k >= 0;
}

bool ConvertStoredInput(const Node& n, const std::string& name, const Value& stored, Type type, Value* out)
{
    if (n.type == "transform" && name == "scale" && stored.type == Type::Float && type == Type::Vector) {
        *out = Value::V({stored.f, stored.f, 100});
        return true;
    }
    return Convert(stored, InputValueType(n, type, stored.type), out);
}

void FromV1(const dxg::Graph& v1, Graph* out)
{
    Graph g;
    g.revision = v1.revision;
    for (int k = 0; k < dxg::kNumMacros && k < kNumMacros; k++)
        g.macros[k] = {v1.macros[k].name, v1.macros[k].sliderMin, v1.macros[k].sliderMax};
    uint32_t maxId = 0;
    for (const dxg::Node& n : v1.nodes) maxId = std::max(maxId, n.id);
    g.nextId = std::max(v1.nextId, maxId + 1);
    // the nodes first (their ids stay: the wires and the element ids refer to them)
    for (const dxg::Node& n : v1.nodes) {
        Node m;
        m.id = n.id;
        m.legacyId = n.id;
        m.type = LowerName(n.typeName);
        // a Source: kept as the Source group's node it was read as before 12/01 (MigrateSourceLayers makes it a Layer
        // and a Choose); `source` alone reads the element's attribute
        const bool source = m.type == "source";
        if (source) m.type = "source_layers";
        m.key = m.type + std::to_string(n.id);
        m.x = n.x, m.y = n.y;
        FillInputs(m, g);
        if (source) {
            const dxg::Param* f = n.Find("first");
            const dxg::Param* c = n.Find("count");
            const dxg::Param* a = n.Find("assign");
            auto slot = [&](const char* name, double v) {
                InputSlot s;
                s.name = name, s.value = Value::I((int64_t)std::llround(v));
                m.inputs.push_back(s);
            };
            m.inputs.push_back(InputSlot{});
            m.inputs.back().name = "geometry";
            slot("first", f ? f->in.base : 1), slot("layers", c ? c->in.base : 1), slot("assign", a ? a->in.base : 0);
        }
        g.nodes.push_back(m);
    }
    auto macroNode = [&](int k, const Node& near) {
        const std::string key = "m" + std::to_string(k + 1);
        if (const Node* m = g.FindKey(key)) return m->id;
        Node m;
        m.id = g.nextId++;
        m.type = "macro";
        m.key = key;
        m.setting = k + 1;
        m.x = near.x - 160, m.y = near.y + 40 * k;
        g.nodes.push_back(m);
        return m.id;
    };
    auto exprNode = [&](const std::string& key, const std::string& text, const Node& near) {
        Node e;
        e.id = g.nextId++;
        e.type = "expr";
        e.key = UniqueKey(g, key);
        e.text = text;
        e.x = near.x - 200, e.y = near.y;
        g.nodes.push_back(e);
        return e.id;
    };
    for (const dxg::Node& n : v1.nodes) {
        // positions of the vector are read before the node may move in the vector (push_back)
        const std::string type = n.typeName;
        const dxg::Param* pos[3] = {n.Find("posX"), n.Find("posY"), n.Find("posZ")};
        for (const dxg::Param& p : n.params) {
            const char* name = MapKey(type, p.key);
            if (!name) continue;
            Node near = *g.Find(n.id);
            const NodeDef* d = FindDef(near.type);
            int idx = d ? d->Input(name) : -1;
            // a value that is a vector's component now (Grid's countX -> cx -> count.x: Rack design 6.6)
            std::string base;
            int axis = -1;
            if (idx < 0 && PartName(OldPartName(near.type, name), &base, &axis) && near.In(base)) {
                int k = -1;
                Link link;
                if (PlainMacro(p.in, &k)) link = {macroNode(k, near), 0};
                else if (std::any_of(p.in.links.begin(), p.in.links.end(), [](const dxg::Link& l) { return dxg::MacroIndex(l.src) >= 0; }))
                    link = {exprNode(near.key + "." + base + "." + char('x' + axis), FormulaOf(p.in), near), 0};
                InputSlot* s = g.Find(n.id)->In(base);
                if (link.from) {
                    s->part[axis] = link;
                } else {
                    Value vec;
                    if (!Convert(s->value, Type::Vector, &vec)) vec = Value::V({});
                    (axis == 0 ? vec.v.x : axis == 1 ? vec.v.y : vec.v.z) = p.in.base;
                    Convert(vec, s->value.type == Type::Int3 ? Type::Int3 : Type::Vector, &s->value);
                }
                continue;
            }
            // the Output's Copy Scale (removed 11/30) is kept as an unknown input for MigrateCopyScale
            const bool copyScale = idx < 0 && near.type == "output" && std::strcmp(name, "copy_scale") == 0;
            if (copyScale) {
                InputSlot cs;
                cs.name = name, cs.value = Value::F(100);
                g.Find(n.id)->inputs.push_back(cs);
                near = *g.Find(n.id);
                idx = 0;
            }
            if (idx < 0) continue;
            const Type t = copyScale ? Type::Float : d->inputs[idx].type;
            int k = -1;
            Link link;
            Value v;
            if (PlainMacro(p.in, &k)) {
                link = {macroNode(k, near), 0};
            } else if (std::any_of(p.in.links.begin(), p.in.links.end(), [](const dxg::Link& l) { return dxg::MacroIndex(l.src) >= 0; })) {
                link = {exprNode(near.key + "." + name, FormulaOf(p.in), near), 0};
            } else if (!ConvertStoredInput(near, name, Value::F(p.in.base), t, &v)) {
                continue;
            }
            Node* m = g.Find(n.id);
            InputSlot* s = m->In(name);
            if (link.from) s->link = link;
            else s->value = v;
        }
        if (pos[0] || pos[1] || pos[2]) {
            Node near = *g.Find(n.id);
            if (!near.In("position")) continue;
            bool linked = false;
            Vec3 c;
            double* comp[3] = {&c.x, &c.y, &c.z};
            std::string parts[3];
            for (int a = 0; a < 3; a++) {
                const dxg::Input in = pos[a] ? pos[a]->in : dxg::Input{};
                *comp[a] = in.base;
                parts[a] = FormulaOf(in);
                for (const dxg::Link& l : in.links) linked |= dxg::MacroIndex(l.src) >= 0;
            }
            if (linked) {
                const uint32_t e = exprNode(near.key + ".position", "vec(" + parts[0] + ", " + parts[1] + ", " + parts[2] + ")", near);
                g.Find(n.id)->In("position")->link = {e, 0};
            } else {
                g.Find(n.id)->In("position")->value = Value::V(c);
            }
        }
    }
    for (const dxg::Wire& w : v1.wires) {
        Node* to = g.Find(w.to);
        if (!to || !g.Find(w.from)) continue;
        if (InputSlot* s = to->In("geometry")) s->link = {w.from, 0};
    }
    *out = g;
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
    if (const char* out = LegacyXYZOutput(n.type)) n.type = *out == 'v' ? "combine_xyz" : "separate_xyz";
    NormalizeMath(n);
    if (IsMathFamily(n.type) && n.text.empty()) n.text = DefaultMathOp(n.type);
    FillInputs(n, g);
    g.nodes.push_back(n);
    return n.id;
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

const MathOpDef* MathOpOf(const Node& n) { return IsMathFamily(n.type) ? FindMathOp(n.type, n.text) : nullptr; }

Type OutputType(const Graph& g, const Node& n, int output)
{
    if (const MathOpDef* m = MathOpOf(n)) return m->out;
    const NodeDef* d = DefFor(g, n.type);
    if (!d || output < 0 || output >= (int)d->outputs.size()) return Type::Any;
    if (n.type == "separate_xyz") {
        const InputSlot* input = n.In("vector");
        if (input && !HasAdapter(*input)) {
            if (!input->link.from) return XYZComponentType(input->value.type);
            const Node* from = g.Find(input->link.from);
            if (from && from->type != "separate_xyz") {
                const Type type = OutputType(g, *from, input->link.output);
                return type == Type::Any ? Type::Any : XYZComponentType(type);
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
    if (!IsMathFamily(n.type)) return true;
    const MathOpDef* m = MathOpOf(n);
    if (!m || k >= m->arity) return false;
    const Node* f = g.Find(s.link.from);
    if (!f) return false;
    return TypeFits(OutputType(g, *f, s.link.output), m->inTypes[k], true);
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

std::string MacroLabel(const Graph& g, bool isInt, int k)
{
    const int n = isInt ? kNumIntMacros : kNumMacros;
    if (k < 0 || k >= n) return "";
    const MacroSetting& m = isInt ? g.intMacros[k] : g.macros[k];
    return m.name.empty() ? std::string(isInt ? "Int Macro " : "Macro ") + std::to_string(k + 1) : m.name;
}

std::string MacroTitle(bool isInt, int k, const std::string& name)
{
    const std::string tag = (isInt ? "I" : "M") + std::to_string(k);
    return name.empty() ? tag : tag + " (" + name + ")";
}

Type InputValueType(const Node& n, Type declared, Type source)
{
    // Separate XYZ accepts float3 broadcasts and keeps int3 so its components stay Int.
    return n.type == "separate_xyz" && declared == Type::Vector && source == Type::Int3 ? source : declared;
}

std::string TypeWord(Type t)
{
    switch (t) {
    case Type::Geometry: return "geometry";
    case Type::Int: return "int";
    case Type::Bool: return "bool";
    case Type::Vector: return "float3";
    case Type::Int3: return "int3";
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
    if (w == "vector" || w == "float3") return Type::Vector;
    if (w == "int3") return Type::Int3;
    if (w == "rotation") return Type::Rotation;
    if (w == "xform") return Type::Xform;
    if (w == "float") return Type::Float;
    return Type::Any;
}

std::string SerializeBody(const Graph& g, bool top);
bool ParseBody(const std::string& text, Graph* g);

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
            for (const InputDef& i : u.def.inputs)
                s += "gparam " + i.name + " " + TypeWord(i.type) + " " + (i.structural ? "1" : "0") + " " + (i.field ? "1" : "0") + " " +
                     (ValueText(i.dflt).empty() ? "-" : ValueText(i.dflt)) + "\n";
            for (const OutputDef& o : u.def.outputs) s += "gout " + o.name + " " + TypeWord(o.type) + " " + (o.field ? "1" : "0") + "\n";
            if (u.body) s += SerializeBody(*u.body, false);
            s += "end\n";
        }
    for (int pass = 0; pass < 2; pass++) {
        const MacroSetting* ms = pass ? g.intMacros : g.macros;
        for (int k = 0; k < 32; k++) {
            const MacroSetting& m = ms[k];
            if (m.name.empty() && m.sliderMin == 0 && m.sliderMax == 100) continue;
            s += std::string(pass ? "imacro " : "macro ") + std::to_string(k + 1) + " " + Num(m.sliderMin) + " " + Num(m.sliderMax);
            if (!m.name.empty()) s += " " + m.name;
            s += "\n";
        }
    }
    for (const Node& n : g.nodes) {
        s += "node " + std::to_string(n.id) + " " + n.type + " " + Num(n.x) + " " + Num(n.y) + " " + n.key;
        if (n.legacyId) s += " legacy=" + std::to_string(n.legacyId);
        if (n.zone) s += " zone=" + std::to_string(n.zone);
        if (n.salt) {
            char b[32];
            std::snprintf(b, sizeof(b), "%llx", (unsigned long long)n.salt);
            s += std::string(" salt=") + b;
        }
        if (n.setting) s += " setting=" + std::to_string(n.setting);
        // version 3 (design v5 20.4): the level an operation works on, and Set's space
        if (!n.level.empty()) s += " level=" + n.level;
        if (n.space == 1) s += " space=world";
        const bool math = IsMathFamily(n.type);
        if (math) s += " op=" + n.text;
        s += "\n";
        for (const InputSlot& in : n.inputs) {
            if (in.link.from) {
                s += "in " + std::to_string(n.id) + " " + in.name + LinkText(in.link);
            } else {
                const std::string v = ValueText(in.value);
                if (!v.empty()) s += "in " + std::to_string(n.id) + " " + in.name + " const " + v + "\n";
                for (int a = 0; a < 3; a++)  // a vector input's wired components (version 4)
                    if (in.part[a].from)
                        s += "in " + std::to_string(n.id) + " " + in.name + "." + char('x' + a) + LinkText(in.part[a]);
            }
        }
        if (!n.text.empty() && !math) s += "text " + std::to_string(n.id) + " " + EscapeLine(n.text) + "\n";
        if (!n.label.empty()) s += "label " + std::to_string(n.id) + " " + EscapeLine(n.label) + "\n";  // version 4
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

namespace {
// The Output's Copy Scale (a percent, removed 11/30: a Set Scale does it) of a graph stored before: a Set Scale put
// before the Output that multiplies each copy's scale by the percent / 100 (Scale -> Vector Math scale -> Set Scale;
// what was wired to Copy Scale goes through a Math node dividing it by 100). The copies are drawn exactly as before.
void MigrateCopyScale(Graph& g)
{
    for (size_t i = 0; i < g.nodes.size(); i++) {
        if (g.nodes[i].type != "output") continue;
        std::vector<InputSlot>& ins = g.nodes[i].inputs;
        auto it = std::find_if(ins.begin(), ins.end(), [](const InputSlot& s) { return s.name == "copy_scale"; });
        if (it == ins.end()) continue;
        const InputSlot cs = *it;
        ins.erase(it);
        if (!cs.link.from && AsFloat(cs.value) == 100) continue;
        const uint32_t outId = g.nodes[i].id;
        const double x = g.nodes[i].x, y = g.nodes[i].y;
        const InputSlot* geo = g.Find(outId)->In("geometry");
        const Link src = geo ? geo->link : Link{};
        const uint32_t ss = AddNode(g, "set_scale", "copy_scale", x, y + 140);
        g.Find(ss)->In("geometry")->link = src;
        const uint32_t rd = AddNode(g, "scale", "copy_scale_was", x - 420, y + 200);
        const uint32_t mul = AddNode(g, "vmath", "copy_scale_times", x - 210, y + 200);
        g.Find(mul)->text = "scale";
        g.Find(mul)->In("a")->link = {rd, 0};
        if (cs.link.from) {
            const uint32_t d = AddNode(g, "math", "copy_scale_percent", x - 420, y + 300);
            Node* dn = g.Find(d);
            dn->text = "div";
            dn->In("a")->link = cs.link;
            dn->In("b")->value = Value::F(100);
            g.Find(mul)->In("b")->link = {d, 0};
        } else {
            g.Find(mul)->In("b")->value = Value::F(CleanFloat(AsFloat(cs.value) / 100));
        }
        g.Find(ss)->In("scale")->link = {mul, 0};
        g.Find(outId)->In("geometry")->link = {ss, 0};
    }
}

// The Source group (removed 12/01: Rack design 4.2) of a graph stored before, or a version 1 Source: right after an
// arrangement with nothing in its elm, a Layer (first, layers) in a Choose in that elm (Sequential: the copy's index,
// which wraps over the set layers as before; Random: equal weights, another order). Elsewhere it is left out (the
// copies are this layer).
void MigrateSourceLayers(Graph& g)
{
    std::vector<uint32_t> ids;
    for (const Node& n : g.nodes)
        if (n.type == "source_layers") ids.push_back(n.id);
    for (uint32_t id : ids) {
        const Node s = *g.Find(id);
        auto value = [&](const char* name, int64_t d) {
            const InputSlot* x = s.In(name);
            return x && !x->link.from ? AsInt(x->value) : d;
        };
        const int64_t first = value("first", 1), count = std::clamp<int64_t>(value("layers", 1), 1, kNumLayers);
        const bool random = value("assign", 0) == 1;
        const InputSlot* in = s.In("geometry");
        const uint32_t from = in ? in->link.from : 0;
        for (Node& u : g.nodes)
            for (InputSlot& x : u.inputs)
                if (x.link.from == id) x.link = {from, 0};
        g.nodes.erase(std::remove_if(g.nodes.begin(), g.nodes.end(), [&](const Node& x) { return x.id == id; }), g.nodes.end());
        const Node* p = g.Find(from);
        const InputSlot* elm = p ? p->In("elm") : nullptr;
        if (!elm || elm->link.from) continue;
        Node l;
        l.id = id, l.type = "layer", l.key = s.key, l.legacyId = s.legacyId, l.x = s.x - 200, l.y = s.y;
        FillInputs(l, g);
        l.In("layer")->value = Value::I(first), l.In("count")->value = Value::I(count);
        Node c;
        c.id = g.nextId++, c.type = "choose", c.key = UniqueKey(g, s.key + "_choose"), c.x = s.x, c.y = s.y;
        FillInputs(c, g);
        Node ix;
        ix.id = g.nextId++, ix.type = random ? "weighted_random" : "index", ix.key = UniqueKey(g, c.key + ".index");
        ix.x = s.x - 200, ix.y = s.y + 90;
        FillInputs(ix, g);
        for (int64_t k = 0; random && k < count; k++) ix.text += k ? " 1" : "1";
        c.In("in0")->link = {id, 0};
        c.In("index")->link = {ix.id, 0};
        g.Find(from)->In("elm")->link = {c.id, 0};
        g.nodes.push_back(l);
        g.nodes.push_back(c);
        g.nodes.push_back(ix);
    }
}
}  // namespace

bool Parse(const std::string& text, Graph* out, std::string* error)
{
    // the header decides the version
    {
        const size_t e = text.find('\n');
        std::string first = text.substr(0, e);
        if (!first.empty() && first.back() == '\r') first.pop_back();
        const auto t = Split(first);
        int ver = 0;
        if (t.size() < 3 || t[0] != "DupliX" || t[1] != "graph" || !ParseInt(t[2], &ver) || ver < 1) {
            if (error) *error = "not a DupliX graph";
            return false;
        }
        if (ver == 1) {
            dxg::Graph v1;
            if (!dxg::Parse(text, &v1, error)) return false;
            FromV1(v1, out);
            MigrateCopyScale(*out);
            MigrateSourceLayers(*out);
            WireAllExprMacros(*out);  // a formula's m3 is an input wired to a Macro node (Rack design 5)
            TidyViewParts(*out);
            return true;
        }
    }
    Graph g;
    if (!ParseBody(text, &g)) return false;
    MigrateCopyScale(g);
    MigrateSourceLayers(g);
    WireAllExprMacros(g);
    TidyViewParts(g);
    *out = g;
    return true;
}

// Each old Separate operation exposed its selected axis at output 0.
void MigrateXYZ(Graph& g)
{
    std::map<uint32_t, int> outputs;
    for (Node& n : g.nodes) {
        const char* out = LegacyXYZOutput(n.type == "vmath" ? "vmath_" + n.text : n.type);
        if (!out) continue;
        const bool combine = *out == 'v';
        const std::vector<InputSlot> old = std::move(n.inputs);
        n.type = combine ? "combine_xyz" : "separate_xyz";
        n.text.clear();
        FillInputs(n, g);
        for (InputSlot& in : n.inputs) {
            const std::string name(1, combine ? 'a' + in.name[0] - 'x' : 'a');
            const auto prev = std::find_if(old.begin(), old.end(), [&](const InputSlot& s) { return s.name == name; });
            if (prev == old.end()) continue;
            Value v;
            if (Convert(prev->value, in.value.type, &v)) in.value = v;
            in.link = prev->link;
        }
        if (!combine) outputs[n.id] = *out - 'x';
    }
    auto remap = [&](Link& link) {
        const auto it = outputs.find(link.from);
        if (it != outputs.end() && link.output == 0) link.output = it->second;
    };
    for (Node& n : g.nodes)
        for (InputSlot& in : n.inputs) {
            remap(in.link);
            for (Link& part : in.part) remap(part);
        }
}

// Read lines into g (which may already hold the groups a body may use).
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
            // a user's group: its table entry, then its body up to `end`
            UserGroup u;
            u.name = t[1];
            std::vector<InputDef> ins;
            std::vector<OutputDef> outs;
            std::string bodyText = "DupliX graph 2\n";
            while (pos <= text.size()) {
                size_t e2 = text.find('\n', pos);
                if (e2 == std::string::npos) e2 = text.size();
                std::string l = text.substr(pos, e2 - pos);
                pos = e2 + 1;
                if (!l.empty() && l.back() == '\r') l.pop_back();
                const auto lt = Split(l);
                if (!lt.empty() && lt[0] == "end") break;
                if (lt.size() >= 6 && lt[0] == "gparam") {
                    InputDef i;
                    i.name = lt[1], i.type = WordType(lt[2]), i.structural = lt[3] == "1", i.field = lt[4] == "1";
                    i.softMin = 0, i.softMax = 100;
                    if (lt[5] != "-") ParseValue(lt[5], &i.dflt);
                    if (i.type == Type::Geometry) i.context = "";
                    else if (i.field) i.context = "make";
                    ins.push_back(i);
                } else if (lt.size() >= 4 && lt[0] == "gout") {
                    outs.push_back({lt[1], WordType(lt[2]), lt[3] == "1"});
                } else {
                    bodyText += l + "\n";
                }
                if (e2 >= text.size()) break;
            }
            u.def = UserGroupDef(u.name, ins, outs);
            auto b = std::make_shared<Graph>();
            b->groups = g.groups;  // the groups before it
            if (!ParseBody(bodyText, b.get())) return false;
            u.body = b;
            if (!ReservedName(u.name) && !FindUserGroup(g, u.name)) g.groups.push_back(u);
            if (pos > text.size()) break;
            continue;
        }
        if (w == "revision" && t.size() >= 2) {
            known = ParseInt(t[1], &g.revision);
        } else if (w == "nextid" && t.size() >= 2) {
            known = ParseInt(t[1], &g.nextId);
        } else if ((w == "macro" || w == "imacro") && t.size() >= 4) {
            t = Split(line, 4, &rest);
            int k = 0;
            double lo = 0, hi = 0;
            if (ParseInt(t[1], &k) && k >= 1 && k <= 32 && ParseNum(t[2], &lo) && ParseNum(t[3], &hi))
                (w == "macro" ? g.macros : g.intMacros)[k - 1] = {rest, lo, hi};
            else known = false;
        } else if (w == "node" && t.size() >= 6) {
            Node n;
            n.type = t[2];
            n.key = t[5];
            if (ParseInt(t[1], &n.id) && n.id && ParseNum(t[3], &n.x) && ParseNum(t[4], &n.y) && !g.Find(n.id) && !g.FindKey(n.key)) {
                NormalizeMath(n);  // P1.5's math_add -> math, op add
                for (size_t k = 6; k < t.size(); k++) {
                    const std::string& o = t[k];
                    if (o.rfind("op=", 0) == 0 && IsMathFamily(n.type)) n.text = o.substr(3);
                    else if (o.rfind("legacy=", 0) == 0) ParseInt(o.substr(7), &n.legacyId);
                    else if (o.rfind("zone=", 0) == 0) ParseInt(o.substr(5), &n.zone);
                    else if (o.rfind("salt=", 0) == 0) ParseInt(o.substr(5), &n.salt, 16);
                    else if (o.rfind("setting=", 0) == 0) ParseInt(o.substr(8), &n.setting);
                    else if (o.rfind("level=", 0) == 0) n.level = o.substr(6);
                    else if (o == "space=world") n.space = 1;
                }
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
            if (ok && t[3] == "const") ok = ParseValue(t[4], &s.value);
            else if (ok && t[3] == "link" && t.size() >= 6) {
                ok = ParseInt(t[4], &s.link.from) && ParseInt(t[5], &s.link.output);
                uint32_t via = 0;
                if (t.size() >= 8 && t[6] == "via" && ParseInt(t[7], &via)) s.link.via = via;
            } else ok = false;
            // a component (`count.x`, version 4) or a name before 12/01 that is one now (`cx`: Rack design 6.6)
            std::string base;
            int axis = -1;
            const std::string now = ok ? OldPartName(n->type, s.name) : "";
            const bool part = ok && (PartName(now.empty() ? s.name : now, &base, &axis)) && n->In(base);
            if (part) {
                InputSlot* have = n->In(base);
                if (s.link.from) {
                    have->part[axis] = s.link, have->link = {};
                } else {
                    Value vec, c;
                    if (!Convert(have->value, Type::Vector, &vec)) vec = Value::V({});
                    const double x = Convert(s.value, Type::Float, &c) ? c.f : 0;
                    (axis == 0 ? vec.v.x : axis == 1 ? vec.v.y : vec.v.z) = x;
                    Convert(vec, have->value.type == Type::Int3 ? Type::Int3 : Type::Vector, &have->value);
                }
            } else if (ok) {
                if (InputSlot* have = n->In(s.name)) {
                    if (s.link.from) have->link = s.link;
                    else {
                        Value c;
                        // a stored value of another type than the input's (an older build): converted if it can be
                        if (ConvertStoredInput(*n, s.name, s.value, have->value.type, &c)) have->value = c;
                        else if (!(IsMathFamily(n->type) && s.value.type == Type::Float && s.value.f == 0 &&
                                   (have->value.type == Type::Rotation || have->value.type == Type::Xform)))
                            have->value = s.value;
                    }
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
        } else if (w == "label" && t.size() >= 2) {  // a Rack duplication's name (version 4)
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
    MigrateXYZ(g);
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
    for (Node& n : g.nodes)
        if (n.type == "expr") MigrateFormula(n);
    TidyViewParts(g);
    return true;
}

}  // namespace dx5
