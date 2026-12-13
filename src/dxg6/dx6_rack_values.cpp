// DupliX 2 (design 08 "値の欄"; plan F4e): the rack's value fields. A field shows its input: a wire (a Macro node, an
// Expression node, a component's wire), its formula (InputSlot::expr; a vector's row: the argument of vec(a, b, c)), or
// its constant.
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"

namespace dx5 {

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

// a macro's colour code and its name as shown ("Spread", "M3")
void MacroLook(const Graph& g, MacroKind kind, int k, int* code, std::string* name)
{
    *code = MacroColourCode(kind, k + 1);
    const std::string& own = MacroSettings(g, kind)[k].name;
    *name = own.empty() ? MacroTitle(kind, k + 1, {}) : own;
}

// the macros a formula reads (kind, k), in order of first use
void MacrosIn(const Expr& e, std::vector<std::pair<MacroKind, int>>* out)
{
    MacroKind kind;
    int k = 0;
    if (e.kind == Expr::Name && MacroName(e.text, &kind, &k)) {
        bool seen = false;
        for (const auto& m : *out) seen = seen || (m.first == kind && m.second == k);
        if (!seen) out->push_back({kind, k});
    }
    for (const auto& a : e.args) MacrosIn(*a, out);
    for (const auto& a : e.named) MacrosIn(*a.second, out);
}

// does a formula read values per copy (an attribute, or a function that does)?
bool FieldExpr(const Expr& e)
{
    if (e.kind == Expr::Attr) return true;
    if (e.kind == Expr::Call)
        for (const char* f : {"random", "rank", "accumulate", "index_table", "weighted_random", "at", "nearest"})
            if (e.text == f) return true;
    for (const auto& a : e.args)
        if (FieldExpr(*a)) return true;
    for (const auto& a : e.named)
        if (FieldExpr(*a.second)) return true;
    return false;
}

// is `name` a value statement (an Expression node's name) of the drawn body?
bool IsValueName(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (n.type == "expr" && !n.owner && n.text.compare(0, name.size() + 3, name + " = ") == 0) return true;
    return false;
}

// the field's formula as an expression: the input's code, or for a row the argument of vec(a, b, c) (null: none)
std::unique_ptr<Expr> FieldExprOf(const Graph& g, uint32_t node, const std::string& input, int axis, bool* whole)
{
    std::unique_ptr<Expr> e;
    Diag d;
    *whole = true;
    if (!ParseExpr(InputCode(g, node, input), &e, &d)) return nullptr;
    if (axis >= 0 && axis < 3 && e->kind == Expr::Call && e->text == "vec" && e->args.size() == 3 && e->named.empty()) {
        *whole = false;
        return std::move(e->args[(size_t)axis]);
    }
    return e;
}

}  // namespace

RackValue RackValueOf(const Graph& g, uint32_t node, const std::string& input, int axis, const EvalContext& ctx)
{
    RackValue r;
    const Node* n = g.Find(node);
    if (!n) return r;
    if (input == "#level") {
        r.text = n->level.empty() ? "1" : n->level;
        return r;
    }
    const InputSlot* s = n->In(input);
    if (!s) return r;
    const bool row = axis >= 0 && axis < 3;
    auto component = [&](const Value& v) {
        Value x;
        if (!row || !Convert(v, Type::Vector, &x)) return v;
        return Value::F(axis == 0 ? x.v.x : axis == 1 ? x.v.y : x.v.z);
    };
    bool whole = true;
    const std::unique_ptr<Expr> e = FieldExprOf(g, node, input, axis, &whole);
    Value constant;
    if (!e) return r;
    if (EvalConst(*e, &constant)) {
        r.text = ValueText(whole ? component(constant) : constant);
        return r;
    }
    // a named value, a field: shown as ƒ
    const bool field = whole ? InputIsField(g, *n, input) : FieldExpr(*e);
    if (e->kind == Expr::Name && IsValueName(g, e->text)) {
        r.formula = true, r.editable = false, r.field = field;
        r.text = "\xC6\x92 " + e->text;
        return r;
    }
    if (field) {
        r.formula = true, r.editable = false, r.field = true;
        r.text = "\xC6\x92 " + RackFormulaShown(g, node, input, axis);
        return r;
    }
    // one value for every copy: its value now, in its macro's colour
    std::vector<std::pair<MacroKind, int>> macros;
    MacrosIn(*e, &macros);
    if (macros.size() == 1) MacroLook(g, macros[0].first, macros[0].second, &r.macro, &r.name);
    r.formula = e->kind != Expr::Name || macros.size() != 1;
    r.editable = !r.formula;
    dxg::EvalResult res;
    Evaluator ev(g, ctx, res);
    r.text = ValueText(component(ev.Single(*n, input, FieldScope{})));
    return r;
}

std::string RackFormulaShown(const Graph& g, uint32_t node, const std::string& input, int axis)
{
    bool whole = true;
    std::unique_ptr<Expr> e = FieldExprOf(g, node, input, axis, &whole);
    if (!e) return "";
    std::function<void(Expr&)> rename = [&](Expr& x) {
        MacroKind kind;
        int k = 0;
        if (x.kind == Expr::Name && MacroName(x.text, &kind, &k)) {
            int code = 0;
            MacroLook(g, kind, k, &code, &x.text);
        }
        for (auto& a : x.args) rename(*a);
        for (auto& a : x.named) rename(*a.second);
    };
    rename(*e);
    return PrintExpr(*e);
}

}  // namespace dx5
