// Rack value fields and the Nodes view's upstream choices for Pick Layer's From socket.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>

#include "dxg5/edit.h"
#include "dxg5/eval_internal.h"
#include "dxg5/lang.h"
#include "dxg5/lang_ast.h"

namespace dx5 {
namespace {

// the geometry inputs of a node, in the table's order (their names)
std::vector<std::string> GeoInputs(const Graph& g, const Node& n)
{
    std::vector<std::string> r;
    const NodeDef* d = DefFor(g, n.type);
    if (!d) return r;
    for (const InputDef& in : d->inputs)
        if (in.type == Type::Geometry) r.push_back(in.name);
    return r;
}

// the nodes upstream of `id` along geometry wires (nearest first, breadth first)
std::vector<uint32_t> Upstream(const Graph& g, uint32_t id)
{
    std::vector<uint32_t> r;
    std::set<uint32_t> seen = {id};
    std::vector<uint32_t> todo = {id};
    for (size_t i = 0; i < todo.size(); i++) {
        const Node* n = g.Find(todo[i]);
        if (!n) continue;
        for (const std::string& in : GeoInputs(g, *n)) {
            const InputSlot* s = n->In(in);
            if (!s || !s->link.from || seen.count(s->link.from)) continue;
            seen.insert(s->link.from);
            todo.push_back(s->link.from);
            r.push_back(s->link.from);
        }
    }
    return r;
}

std::string LabelOf(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    return d ? d->label : n.type;
}

}  // namespace

// From lists upstream Merge nodes, using their keys to disambiguate matching labels.
std::vector<RackLevel> RackLevels(const Graph& g, uint32_t node, bool pickFrom)
{
    std::vector<RackLevel> r;
    std::vector<const Node*> places;
    for (uint32_t id : Upstream(g, node))
        if (const Node* u = g.Find(id); u && (pickFrom ? u->type == "merge" : MakesLevel(g, *u))) places.push_back(u);
    std::map<std::string, int> labels;
    for (const Node* p : places) labels[LabelOf(g, *p)]++;
    auto label = [&](const Node& p) { return labels[LabelOf(g, p)] > 1 ? LabelOf(g, p) + " (" + p.key + ")" : LabelOf(g, p); };
    r.push_back({"", pickFrom || places.empty() ? "Auto" : "Auto (" + label(*places[0]) + ")"});
    for (const Node* p : places) r.push_back({p->key, label(*p)});
    if (!pickFrom) r.push_back({"leaves", "Each copy"});
    return r;
}

std::string RackLevelLabel(const Graph& g, uint32_t node, bool pickFrom)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    const std::string& ref = pickFrom ? n->from : n->level;
    for (const RackLevel& l : RackLevels(g, node, pickFrom))
        if (l.ref == ref) return l.label;
    return "? " + ref;
}

// ---- the values' fields (Rack design 2.3) ----
namespace {
std::string ValueText(const Value& v)
{
    char b[96];
    switch (v.type) {
    case Type::Int: std::snprintf(b, sizeof(b), "%lld", (long long)v.i); return b;
    case Type::Bool: return v.b() ? "On" : "Off";
    case Type::Float: std::snprintf(b, sizeof(b), "%.6g", std::fabs(v.f) < 1e-12 ? 0.0 : v.f); return b;
    case Type::Vector: std::snprintf(b, sizeof(b), "%.6g, %.6g, %.6g", v.v.x, v.v.y, v.v.z); return b;
    default: return "\xE2\x80\xA6";  // …
    }
}
// A macro node's colour and its name or slot tag.
bool MacroOf(const Graph& g, uint32_t id, int* code, std::string* name)
{
    const Node* m = g.Find(id);
    MacroKind kind;
    if (!m || !MacroKindOfNode(m->type, &kind) || m->setting < 1 || m->setting > MacroDefFor(kind).count) return false;
    const int k = m->setting;
    *code = MacroColourCode(kind, k);
    const std::string& own = MacroSettings(g, kind)[k - 1].name;
    *name = own.empty() ? MacroTitle(kind, k, {}) : own;
    return true;
}
}  // namespace

RackValue RackValueOf(const Graph& g, uint32_t node, const std::string& input, int axis, const EvalContext& ctx)
{
    RackValue r;
    const Node* n = g.Find(node);
    const InputSlot* s = n ? n->In(input) : nullptr;
    if (!s) return r;
    Link link = s->link;
    Value constant = s->value;
    const bool row = axis >= 0 && axis < 3;
    auto component = [&](const Value& v) {
        Value x;
        if (!row || !Convert(v, Type::Vector, &x)) return v;
        return Value::F(axis == 0 ? x.v.x : axis == 1 ? x.v.y : x.v.z);
    };
    if (row && !link.from) link = s->part[axis];
    if (!link.from) {
        r.text = ValueText(component(constant));
        return r;
    }
    int code = 0;
    std::string name;
    const Node* from = g.Find(link.from);
    if (!from) return r;
    if (MacroOf(g, link.from, &code, &name)) {
        r.macro = code, r.name = name;
    } else {
        r.formula = true, r.editable = false;
        // a formula of one macro takes its colour
        std::set<uint32_t> macros;
        for (const InputSlot& in : from->inputs)
            if (in.link.from && MacroOf(g, in.link.from, &code, &name)) macros.insert(in.link.from);
        if (macros.size() == 1) MacroOf(g, *macros.begin(), &r.macro, &r.name);
    }
    // one value for every copy, or one per copy (a field: its formula is shown)
    dxg::EvalResult res;
    Evaluator ev(g, ctx, res);
    auto two = std::make_shared<Geometry>(MakePoints(2));
    two->id = {1, 2};
    const Column c = ev.Field(link.from, link.output, two);
    if (c.size() == 1) {
        r.text = ValueText(component(c.Get(0)));
        return r;
    }
    r.field = true;
    r.text = "\xC6\x92 " + (from->type == "expr" ? RackFormulaShown(g, from->id) : ExprText(g, link.from, link.output));
    return r;
}

std::string RackFormulaShown(const Graph& g, uint32_t exprNode)
{
    const Node* e = g.Find(exprNode);
    if (!e || e->type != "expr") return "";
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(e->text, &lines, &d)) return e->text;
    std::map<std::string, std::string> names;  // input -> the macro's name
    for (const InputSlot& in : e->inputs) {
        int code = 0;
        std::string name;
        if (in.link.from && MacroOf(g, in.link.from, &code, &name)) names[in.name] = name;
    }
    std::function<void(Expr&)> rename = [&](Expr& x) {
        if (x.kind == Expr::Name) {
            auto it = names.find(x.text);
            if (it != names.end()) x.text = it->second;
        }
        for (auto& a : x.args) rename(*a);
        for (auto& a : x.named) rename(*a.second);
    };
    std::string s;
    for (const FormulaLine& l : lines) {
        std::unique_ptr<Expr> x;
        if (!ParseExpr(PrintExpr(*l.expr), &x, &d)) return e->text;
        rename(*x);
        const bool named = lines.size() > 1 || l.name != "value";
        s += (s.empty() ? "" : "; ") + (named ? l.name + " = " : std::string()) + PrintExpr(*x);
    }
    return s;
}

std::string RackFormulaTyped(const Graph& g, const std::string& text)
{
    auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    // the macros' names, longest first (one may hold another: "Spread" in "Spread X")
    std::vector<std::pair<std::string, std::string>> names;
    for (MacroKind kind : kMacroKinds) {
        const MacroSetting* ms = MacroSettings(g, kind);
        for (int k = 0; k < MacroDefFor(kind).count; k++)
            if (!ms[k].name.empty()) names.push_back({ms[k].name, MacroCodeName(kind, k)});
    }
    std::stable_sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    std::string s = text;
    for (const auto& [name, tag] : names) {
        for (size_t at = 0; (at = s.find(name, at)) != std::string::npos;) {
            const size_t end = at + name.size();
            if ((at > 0 && word(s[at - 1])) || (end < s.size() && word(s[end]))) {
                at = end;
                continue;
            }
            s.replace(at, name.size(), tag);
            at += tag.size();
        }
    }
    // The slot tags as the rack shows them, for example M3 and F3M1.
    std::string r;
    for (size_t i = 0; i < s.size();) {
        if (!word(s[i])) {
            r += s[i++];
            continue;
        }
        size_t j = i;
        while (j < s.size() && word(s[j])) j++;
        std::string w = s.substr(i, j - i);
        std::string code = w;
        std::transform(code.begin(), code.end(), code.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (MacroName(code)) w = code;
        r += w;
        i = j;
    }
    return r;
}

bool RackSetValueText(Graph& g, uint32_t node, const std::string& input, const std::string& text, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    std::string w;
    if (SetConstText(g, node, input, text, &w)) return true;  // a number, or a formula of numbers
    const std::string formula = RackFormulaTyped(g, text);
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(formula, &lines, &d)) return fail(w.empty() ? "cannot read " + text : w);
    const Graph before = g;
    if (!ConnectExpression(g, node, input)) return fail("no formula goes in " + input);
    // the Expression just wired in: the input's (or its row's) wire
    const Node* n = g.Find(node);
    std::string base = input;
    int axis = -1;
    if (PartName(input, &base, &axis) && !n->In(base)) base = input, axis = -1;
    const InputSlot* s = n->In(base);
    const uint32_t ex = !s ? 0 : axis >= 0 ? s->part[axis].from : s->link.from;
    std::string err;
    if (!ex || !SetFormula(g, ex, formula, &err)) {
        g = before;
        return fail("formula: " + err);
    }
    // a name that is no macro and nothing the element has would be an input wired to nothing
    for (const InputSlot& in : g.Find(ex)->inputs)
        if (!in.link.from) {
            const std::string name = in.name;
            g = before;
            return fail("no macro is called " + name);
        }
    return true;
}

uint32_t MacroColour(int macro)
{
    static const uint32_t palette[8] = {0xE0745A, 0xE3B341, 0x8DC255, 0x45BFB0, 0x5B9BE8, 0xA98BE8, 0xE57FB8, 0xB0B0B0};
    const int k = macro % 100;
    return palette[(std::max(1, k) - 1) % 8];
}

}  // namespace dx5
