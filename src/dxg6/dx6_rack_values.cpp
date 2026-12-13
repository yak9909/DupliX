// DupliX 2 (design 08 "値の欄"; plan F4e): the rack's value fields. A field shows its input: a wire (a Macro node, an
// Expression node, a component's wire), its formula (InputSlot::expr; a vector's row: the argument of vec(a, b, c)), or
// its constant.
#include <algorithm>
#include <cctype>
#include <charconv>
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

// an editable field shows every digit (typed back, it keeps the value); a formula's value is rounded to 6 digits
std::string ValueText(const Value& v, bool exact)
{
    auto num = [&](double x) {
        if (std::fabs(x) < 1e-12) x = 0;
        if (exact) return Num(x);
        char b[32];
        std::snprintf(b, sizeof(b), "%.6g", x);
        return std::string(b);
    };
    switch (v.type) {
    case Type::Int: return std::to_string((long long)v.i);
    case Type::Bool: return v.b() ? "On" : "Off";
    case Type::Float: return num(v.f);
    case Type::Vector: return num(v.v.x) + ", " + num(v.v.y) + ", " + num(v.v.z);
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

// is `name` a value statement (an Expression node's name, "tilt = 15" or "tilt=15") of the drawn body?
bool IsValueName(const Graph& g, const std::string& name)
{
    auto trim = [](std::string s) {
        while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
        size_t i = 0;
        while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
        return s.substr(i);
    };
    for (const Node& n : g.nodes)
        if (n.type == "expr" && !n.owner) {
            const size_t eq = n.text.find('=');
            if (eq != std::string::npos && trim(n.text.substr(0, eq)) == name) return true;
        }
    return false;
}

// is `name` a parameter of the group whose body g is (a Group Input node)?
bool IsParamName(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (n.type == "param" && n.text == name) return true;
    return false;
}

// does the formula read a parameter of the group (its value comes from each call)?
bool ReadsParam(const Graph& g, const Expr& e)
{
    if (e.kind == Expr::Name && IsParamName(g, e.text)) return true;
    for (const auto& a : e.args)
        if (ReadsParam(g, *a)) return true;
    for (const auto& a : e.named)
        if (ReadsParam(g, *a.second)) return true;
    return false;
}

// is the formula a named value: a statement's name (tilt) or one of its outputs (p.y)?
bool IsNamedValue(const Graph& g, const Expr& e)
{
    if (e.kind == Expr::Name) return IsValueName(g, e.text);
    return e.kind == Expr::Member && e.args.size() == 1 && e.args[0]->kind == Expr::Name && IsValueName(g, e.args[0]->text);
}

// does the formula give three numbers where a row wants one: a Float3 macro read whole, or vec(...)?
bool GivesThreeNumbers(const Expr& e)
{
    MacroKind kind;
    int k = 0;
    if (e.kind == Expr::Name && MacroName(e.text, &kind, &k) && kind == MacroKind::Float3) return true;
    if (e.kind == Expr::Call) return e.text == "vec";  // another function's value is its own (length(F3M1))
    if (e.kind == Expr::Unary || e.kind == Expr::Binary)
        for (const auto& a : e.args)
            if (GivesThreeNumbers(*a)) return true;
    if (e.kind == Expr::Cond && e.args.size() == 3) return GivesThreeNumbers(*e.args[1]) || GivesThreeNumbers(*e.args[2]);
    return false;  // f3m1.x is one number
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
        if (n->type == "map") r.text = n->level.empty() ? "1" : n->level;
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
        r.text = ValueText(whole ? component(constant) : constant, true);
        return r;
    }
    // a named value, a field: shown as ƒ
    const bool field = whole ? InputIsField(g, *n, input) : FieldExpr(*e);
    if (IsNamedValue(g, *e)) {
        r.formula = true, r.editable = false, r.field = field;
        r.text = "\xC6\x92 " + PrintExpr(*e);
        return r;
    }
    // a group's body: a formula reading its parameters has a value per call, so its formula is shown
    if (field || ReadsParam(g, *e)) {
        r.formula = true, r.editable = false, r.field = field;
        r.text = "\xC6\x92 " + RackFormulaShown(g, node, input, axis);
        return r;
    }
    // one value for every copy: its value now, in its macro's colour
    std::vector<std::pair<MacroKind, int>> macros;
    MacrosIn(*e, &macros);
    if (macros.size() == 1) MacroLook(g, macros[0].first, macros[0].second, &r.macro, &r.name);
    r.formula = e->kind != Expr::Name || macros.size() != 1;
    // a row of a vector wired or written whole (a Float3 Macro) is not typed into on its own
    r.editable = !r.formula && !(row && whole);
    dxg::EvalResult res;
    Evaluator ev(g, ctx, res);
    // a macro's value now, rounded: typing into its field replaces the wire, so the digits are not typed back
    r.text = ValueText(component(ev.Single(*n, input, FieldScope{})), false);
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

std::string RackFormulaTyped(const Graph& g, const std::string& text)
{
    auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    // the word s[at, end) names something else than a macro: an attribute (@index), a member (F3M1.x; a range's 0..x is
    // a word), a named argument (random(seed: 3)), or it is in a string ("Spread")
    auto notMacro = [&](const std::string& s, size_t at, size_t end) {
        if (std::count(s.begin(), s.begin() + (std::ptrdiff_t)at, '"') % 2 == 1) return true;
        if (at > 0 && s[at - 1] == '@') return true;
        if (at > 0 && s[at - 1] == '.' && !(at > 1 && s[at - 2] == '.')) return true;
        size_t a = at, b = end;
        while (a > 0 && std::isspace((unsigned char)s[a - 1])) a--;
        while (b < s.size() && std::isspace((unsigned char)s[b])) b++;
        return b < s.size() && s[b] == ':' && a > 0 && (s[a - 1] == '(' || s[a - 1] == ',');
    };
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
            if ((at > 0 && word(s[at - 1])) || (end < s.size() && word(s[end])) || notMacro(s, at, end)) {
                at = end;
                continue;
            }
            s.replace(at, name.size(), tag);
            at += tag.size();
        }
    }
    // the tags as the rack shows them (M3, F3M1) in the code's letters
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
        if (MacroName(code) && !notMacro(s, i, j)) w = code;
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
    Node* n = g.Find(node);
    if (!n) return fail("no such unit");
    if (input == "#level") {
        if (n->type != "map") return fail("only a Map has a level");
        if (text == "leaves") {
            n->level = text;
            return true;
        }
        int k = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), k);
        if (ec != std::errc{} || end != text.data() + text.size() || k < 1) return fail("a level is a number from 1, or leaves");
        n->level = k == 1 ? "" : text;
        return true;
    }
    const std::string formula = RackFormulaTyped(g, text);
    std::string base = input;
    int axis = -1;
    const bool row = PartName(input, &base, &axis) && n->In(base);
    if (!row) return SetConstText(g, node, input, formula, why);
    // a row: a number into a field with no formula is that component; anything else makes the whole field vec(x, y, z)
    std::unique_ptr<Expr> typed;
    Diag d;
    if (!ParseExpr(formula, &typed, &d)) return fail("line " + std::to_string(d.pos.line) + " col " + std::to_string(d.pos.col) + ": " + d.msg);
    if (GivesThreeNumbers(*typed)) return fail(input + " is one number (write F3M1.x for a Float3 macro's row)");
    Value v;
    if (EvalConst(*typed, &v) && n->In(base)->expr.empty() && !n->In(base)->link.from)
        return SetConstText(g, node, input, formula, why);
    std::unique_ptr<Expr> now;
    if (!ParseExpr(InputCode(g, node, base), &now, &d)) return fail("this field cannot take a formula per row");
    std::string parts[3];
    Value c;
    if (now->kind == Expr::Call && now->text == "vec" && now->args.size() == 3 && now->named.empty()) {
        for (int a = 0; a < 3; a++) parts[a] = PrintExpr(*now->args[(size_t)a]);
    } else if (EvalConst(*now, &c) && Convert(c, Type::Vector, &c)) {
        parts[0] = Num(c.v.x), parts[1] = Num(c.v.y), parts[2] = Num(c.v.z);
    } else {
        return fail("the whole field is one formula: edit it whole");
    }
    parts[axis] = formula;
    return SetConstText(g, node, base, "vec(" + parts[0] + ", " + parts[1] + ", " + parts[2] + ")", why);
}

}  // namespace dx5
