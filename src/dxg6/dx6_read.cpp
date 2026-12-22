// DupliX 2 (design 05): reading the code into a graph. Statements are group definitions, value statements and one
// body; the body and the groups' bodies are chains of units joined by `|>`; arguments are written into the inputs as
// constants or as formulas (plan E, decision 9). A unit inside map, iterate or a merge's lane is in that container
// (plan E, decision 1).
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"

#include "dxg6/edit.h"  // kNodeColumnStep
#include "dxg6/geometry.h"
#include "dxg6/viewparts.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <tuple>

namespace dx5 {

// ---- expressions as text ----
namespace {

// Precedence, low to high (dx6_parse.cpp): |>  ?:  ||  &&  == !=  < <= > >=  ..  + -  * / %  unary  **  postfix
int Level(const Expr& e)
{
    switch (e.kind) {
    case Expr::Call:
    case Expr::SetBlock:
        return !e.named.empty() && e.named[0].first == "|>" ? 0 : 11;
    case Expr::Cond: return 1;
    case Expr::Range: return 6;
    case Expr::Binary: {
        const std::string& o = e.text;
        if (o == "||") return 2;
        if (o == "&&") return 3;
        if (o == "==" || o == "!=") return 4;
        if (o == "<" || o == "<=" || o == ">" || o == ">=") return 5;
        if (o == "+" || o == "-") return 7;
        if (o == "**") return 10;
        return 8;
    }
    case Expr::Unary: return 9;
    default: return 11;
    }
}

std::string Wrap(const Expr& e, bool paren) { return paren ? "(" + PrintExpr(e) + ")" : PrintExpr(e); }

std::string Args(const Expr& e)
{
    std::string s;
    bool first = true;
    for (const auto& a : e.args) s += (first ? "" : ", ") + PrintExpr(*a), first = false;
    for (const auto& a : e.named) {
        if (a.first == "|>") continue;
        s += (first ? "" : ", ") + a.first + ": " + PrintExpr(*a.second), first = false;
    }
    return s;
}

std::string Sets(const Expr& e)
{
    std::string s;
    for (size_t k = 0; k < e.sets.size(); k++) s += (k ? "; @" : "@") + e.sets[k].first + " = " + PrintExpr(*e.sets[k].second);
    return s;
}

}  // namespace

std::string PrintExpr(const Expr& e)
{
    std::string pipe;
    if ((e.kind == Expr::Call || e.kind == Expr::SetBlock) && !e.named.empty() && e.named[0].first == "|>")
        pipe = PrintExpr(*e.named[0].second) + " |> ";
    switch (e.kind) {
    case Expr::Num:
    case Expr::Name:
    case Expr::This: return e.text;
    case Expr::Str: return "\"" + e.text + "\"";
    case Expr::Attr: return "@" + e.text;
    case Expr::Member: return Wrap(*e.args[0], Level(*e.args[0]) < 11) + "." + e.text;
    case Expr::Index: return Wrap(*e.args[0], Level(*e.args[0]) < 11) + "[" + PrintExpr(*e.args[1]) + "]";
    case Expr::Unary: return e.text + Wrap(*e.args[0], Level(*e.args[0]) < 9);
    case Expr::Range: return Wrap(*e.args[0], Level(*e.args[0]) < 6) + ".." + Wrap(*e.args[1], Level(*e.args[1]) <= 6);
    case Expr::Binary: {
        if (e.text == "**") return Wrap(*e.args[0], Level(*e.args[0]) < 11) + " ** " + Wrap(*e.args[1], Level(*e.args[1]) < 9);
        const int lv = Level(e);
        return Wrap(*e.args[0], Level(*e.args[0]) < lv) + " " + e.text + " " + Wrap(*e.args[1], Level(*e.args[1]) <= lv);
    }
    case Expr::Cond:
        return Wrap(*e.args[0], Level(*e.args[0]) <= 1) + " ? " + Wrap(*e.args[1], Level(*e.args[1]) < 1) + " : " +
               Wrap(*e.args[2], Level(*e.args[2]) < 1);
    case Expr::Call: return pipe + e.text + "(" + Args(e) + ")";
    case Expr::SetBlock: return pipe + "@{ " + Sets(e) + " }";
    case Expr::Tuple: return "(" + Args(e) + ")";
    }
    return "";
}

Value NumberValue(const std::string& t)
{
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) return Value::I((int64_t)std::strtoull(t.c_str() + 2, nullptr, 16));
    if (t.find_first_of(".eE") != std::string::npos) {
        double v = 0;
        std::from_chars(t.data(), t.data() + t.size(), v);
        return Value::F(v);
    }
    int64_t v = 0;
    std::from_chars(t.data(), t.data() + t.size(), v);
    return Value::I(v);
}

bool EvalConst(const Expr& e, Value* out)
{
    switch (e.kind) {
    case Expr::Num: *out = NumberValue(e.text); return true;
    case Expr::Name:
        if (e.text != "true" && e.text != "false") return false;
        *out = Value::B(e.text == "true");
        return true;
    case Expr::Unary: {
        Value a;
        if (e.text != "-" || !EvalConst(*e.args[0], &a)) return false;
        if (a.type == Type::Int) *out = Value::I(-a.i);
        else if (a.type == Type::Float) *out = Value::F(-a.f);
        else if (a.type == Type::Vector) *out = Value::V(a.v * -1.0);
        else return false;
        return true;
    }
    case Expr::Call: {
        if (e.text != "vec" || e.args.size() != 3 || !e.named.empty()) return false;
        double c[3];
        for (int k = 0; k < 3; k++) {
            Value a;
            if (!EvalConst(*e.args[k], &a) || (a.type != Type::Int && a.type != Type::Float)) return false;
            c[k] = AsFloat(a);
        }
        *out = Value::V({c[0], c[1], c[2]});
        return true;
    }
    default: return false;
    }
}

// ---- the reader ----
namespace {

// Functions of the expressions (evaluated by the expression, never nodes: plan E Task 6).
bool IsExprFunction(const std::string& n)
{
    static const std::set<std::string> fns = {
        "vec",   "rot",   "quat",       "affine",          "floordiv", "random", "at",     "accumulate", "rank",  "bounds",
        "reduce", "layer_set", "index_table", "weighted_random", "slerp", "axis_x", "axis_y", "axis_z",     "sep_x", "sep_y",
        "sep_z", "inverse", "rot_mul", "rot_apply"};
    if (fns.count(n)) return true;
    for (const char* fam : {"math", "vmath", "compare", "boolmath", "rotmath"})
        for (const MathOpDef* m : MathOps(fam))
            if (m->op == n) return true;
    return false;
}

// Values every scope reads (design 04 "値を出すノード").
bool IsBuiltinValue(const std::string& n)
{
    return n == "time" || n == "random_seed" || n == "origin" || n == "true" || n == "false" || n == "layer" || MacroName(n);
}

}  // namespace

bool IsReservedName(const std::string& n)
{
    return FindDef(n) || IsBuiltinValue(n) || IsExprFunction(n) || n == "leaves" || n == "seed" || n == "geometry";
}

namespace {

const Expr* Upstream(const Expr& e)
{
    if ((e.kind == Expr::Call || e.kind == Expr::SetBlock) && !e.named.empty() && e.named[0].first == "|>")
        return e.named[0].second.get();
    return nullptr;
}
const Expr* Innermost(const Expr& e)
{
    const Expr* x = &e;
    while (const Expr* u = Upstream(*x)) x = u;
    return x;
}
bool IsLayerName(const Expr& e) { return e.kind == Expr::Name && e.text == "layer"; }
// layer, layer[k], layer_range(...): a chain's source (design 02 "merge")
bool IsSource(const Expr& e)
{
    return IsLayerName(e) || (e.kind == Expr::Index && IsLayerName(*e.args[0])) ||
           (e.kind == Expr::Call && e.text == "layer_range" && !Upstream(e));
}
// A group call written alike: its name and arguments (not what it receives)
std::string CallKey(const Expr& call) { return call.text + "(" + Args(call) + ")"; }

bool NotCallable(const std::string& n) { return n == "output" || n == "param" || n == "expr" || n == "attr"; }

bool GivesGeometry(const NodeDef& d)
{
    return !d.outputs.empty() && (d.outputs[0].type == Type::Geometry || d.outputs[0].type == Type::Layer);
}

class Reader {
public:
    Reader(const Graph& previous, std::vector<Diag>* errors) : prev_(previous), errs_(errors) {}

    bool Run(const Program& prog, Graph* g);

private:
    struct Scope {
        Graph* g = nullptr;
        const Stmt* group = nullptr;              // inside a group's body
        std::set<std::string> structuralParams;  // the group's parameters that reach a structural input
        std::map<std::string, uint32_t> memo;    // group calls: one node per container and arguments
    };

    const Graph& prev_;
    std::vector<Diag>* errs_;
    std::map<std::string, const Stmt*> values_;
    std::map<std::string, const Stmt*> groups_;

    bool Fail(Pos p, const std::string& msg)
    {
        errs_->push_back({p, msg});
        return false;
    }
    uint32_t Fail0(Pos p, const std::string& msg)
    {
        Fail(p, msg);
        return 0;
    }

    // ---- names ----
    bool Resolve(const Scope& s, const Expr& e)
    {
        const std::string& n = e.text;
        if (s.group)
            for (const Param& p : s.group->params)
                if (p.name == n) {
                    // 02: the group's Seed is mixed into the units inside; reading it would mix it twice
                    if (n == "seed") return Fail(e.pos, "グループの本体の中で引数 seed は読めない（中の乱数に混ざる）");
                    return true;
                }
        if (!s.group && values_.count(n)) return true;
        if (IsBuiltinValue(n)) return true;
        return Fail(e.pos, "知らない名前: " + n);
    }

    bool Names(const Scope& s, const Expr& e)
    {
        bool ok = true;
        switch (e.kind) {
        case Expr::Name: return Resolve(s, e);
        case Expr::Call:
            if (!IsExprFunction(e.text) && !FindMathOpByCodeName(e.text) &&
                !(DefFor(*s.g, e.text) && !NotCallable(e.text)))
                ok = Fail(e.pos, "知らない名前: " + e.text);
            break;
        case Expr::Str: return Fail(e.pos, "文字列はここに書けない");
        default: break;
        }
        // the tables: index_table("0 1"), weighted_random("3 1", rows: "0 1-2", keys: "0 16") (final review I4)
        const bool table = e.kind == Expr::Call && (e.text == "index_table" || e.text == "weighted_random");
        auto isTable = [&](const Expr& a, const std::string& name) {
            return table && a.kind == Expr::Str && (name == "rows" || name == "keys" || (name.empty() && &a == e.args[0].get()));
        };
        for (const auto& a : e.args)
            if (!isTable(*a, "")) ok = Names(s, *a) && ok;
        for (const auto& a : e.named)
            if (!isTable(*a.second, a.first)) ok = Names(s, *a.second) && ok;
        for (const auto& a : e.sets) ok = Names(s, *a.second) && ok;
        return ok;
    }

    // Does the expression change per element (reads @, or a value statement that does)?
    bool IsField(const Scope& s, const Expr& e, int depth = 0)
    {
        if (depth > 256) return false;
        switch (e.kind) {
        case Expr::Attr: return e.text != "count" && e.text != "iteration";  // single values (design 02; final review I7)
        case Expr::Name: {
            auto v = values_.find(e.text);
            return !s.group && v != values_.end() && v->second->value && IsField(s, *v->second->value, depth + 1);
        }
        case Expr::Call:
            if (e.text == "random" || e.text == "rank" || e.text == "accumulate" || e.text == "index_table" ||
                e.text == "weighted_random")
                return true;
            if (e.text == "bounds" || e.text == "reduce") return false;  // one value from a whole geometry
            if (e.text == "at") return e.args.size() >= 2 && IsField(s, *e.args[1], depth + 1);
            if (const NodeDef* d = DefFor(*s.g, e.text); d && GivesGeometry(*d)) return false;
            break;
        default: break;
        }
        for (const auto& a : e.args)
            if (IsField(s, *a, depth + 1)) return true;
        for (const auto& a : e.named)
            if (IsField(s, *a.second, depth + 1)) return true;
        return false;
    }

    // `seed:` of a random inside an expression takes one value (plan E, decision 4); not checked inside a map
    bool Seeds(const Scope& s, const Expr& e, bool inMap)
    {
        bool ok = true;
        if (!inMap && e.kind == Expr::Call && (e.text == "random" || e.text == "weighted_random"))
            for (const auto& a : e.named)
                if (a.first == "seed" && IsField(s, *a.second)) ok = Fail(a.second->pos, "Seed は要素ごとに変えられない");
        for (const auto& a : e.args) ok = Seeds(s, *a, inMap) && ok;
        for (const auto& a : e.named) ok = Seeds(s, *a.second, inMap) && ok;
        for (const auto& a : e.sets) ok = Seeds(s, *a.second, inMap) && ok;
        return ok;
    }

    void MarkParams(Scope& s, const Expr& e)
    {
        if (!s.group) return;
        if (e.kind == Expr::Name)
            for (const Param& p : s.group->params)
                if (p.name == e.text) s.structuralParams.insert(p.name);
        for (const auto& a : e.args) MarkParams(s, *a);
        for (const auto& a : e.named) MarkParams(s, *a.second);
    }

    bool IsGeometryExpr(const Scope& s, const Expr& e)
    {
        if (Upstream(e) || e.kind == Expr::SetBlock || IsSource(e)) return true;
        if (e.kind == Expr::Name || e.kind == Expr::Call) {
            const NodeDef* d = DefFor(*s.g, e.text);
            if (e.kind == Expr::Name && (!d || d->group)) return false;
            return d && !NotCallable(e.text) && GivesGeometry(*d);
        }
        return false;
    }

    // ---- inputs ----
    void Wire(Scope& s, uint32_t to, const std::string& input, uint32_t from)
    {
        if (Node* n = s.g->Find(to))
            if (InputSlot* slot = n->In(input)) {
                slot->link = {from, 0, 0};
                slot->expr.clear();
            }
    }

    bool Arg(Scope& s, uint32_t id, const std::string& input, const Expr& a, bool inMap, bool hidden)
    {
        const Node* n = s.g->Find(id);
        const InputDef* def = n ? InputDefOf(*s.g, *n, input) : nullptr;
        const InputSlot* slot = n ? n->In(input) : nullptr;
        if (!def || !slot) return Fail(a.pos, "知らない引数: " + input);
        Type type = def->type;
        if (const Type m = MathInputType(*s.g, *n, static_cast<int>(slot - n->inputs.data())); m != Type::Any) type = m;
        const std::string label = InputLabel(*def);
        const uint32_t owner = n->owner;
        const int lane = n->lane;
        if (type == Type::Geometry) {
            const uint32_t c = Chain(s, a, owner, lane, inMap);
            if (!c) return false;
            Wire(s, id, input, c);
            return true;
        }
        if (IsGeometryExpr(s, a)) return Fail(a.pos, "型が合わない: " + label + " にジオメトリは入れられない");
        if (a.kind == Expr::Call && FindMathOpByCodeName(a.text)) {
            const uint32_t m = MathNode(s, a, owner, lane, inMap);
            if (!m) return false;
            Wire(s, id, input, m);
            return true;
        }
        if (!Names(s, a) || !Seeds(s, a, inMap)) return false;
        if (def->structural) {
            if (!inMap && IsField(s, a)) return Fail(a.pos, label + " は要素ごとに変えられない");
            MarkParams(s, a);
        }
        InputSlot* to = s.g->Find(id)->In(input);
        Value v;
        if (EvalConst(a, &v)) {
            Value c = v;
            if (!hidden && type != Type::Any && v.type != type && !Convert(v, type, &c))
                return Fail(a.pos, "型が合わない: " + label + " に " + TypeName(v.type) + " は入れられない");
            to->value = c;
            to->expr.clear();
            return true;
        }
        if (type == Type::Vector && !def->structural && VecParts(s, id, input, a)) return true;
        // a value statement's name alone: a wire from its Expression node (an assignment is a node wired in: the user,
        // 12/18), as VecParts does for a vector's components. A group's parameter of that name reads the parameter.
        if (a.kind == Expr::Name && !s.group && values_.count(a.text) && values_.at(a.text)->value->kind != Expr::Tuple)
            for (const Node& x : s.g->nodes)
                if (x.type == "expr" && !x.owner && x.text.substr(0, x.text.find(' ')) == a.text) {
                    Wire(s, id, input, x.id);
                    return true;
                }
        to->expr = PrintExpr(a);
        return true;
    }

    // 09 "XYZ のアダプター": `vec(a, b, c)` whose components are each a number, a macro or a value statement's name,
    // one at least not a number: the names become component wires (one Macro node per macro in the input), the numbers
    // the components' values. Anything else stays the field's formula.
    bool VecParts(Scope& s, uint32_t id, const std::string& input, const Expr& a)
    {
        if (a.kind != Expr::Call || a.text != "vec" || a.args.size() != 3 || !a.named.empty()) return false;
        enum { Number, Macro, Statement } what[3];
        double num[3] = {0, 0, 0};
        bool wired = false;
        for (int k = 0; k < 3; k++) {
            const Expr& c = *a.args[k];
            Value v;
            if (EvalConst(c, &v) && (v.type == Type::Float || v.type == Type::Int)) {
                what[k] = Number, num[k] = AsFloat(v);
                continue;
            }
            if (c.kind != Expr::Name) return false;
            if (s.group)
                for (const Param& p : s.group->params)
                    if (p.name == c.text) return false;
            if (MacroName(c.text)) what[k] = Macro;
            else if (!s.group && values_.count(c.text) && values_.at(c.text)->value->kind != Expr::Tuple) what[k] = Statement;
            else return false;
            wired = true;
        }
        if (!wired) return false;
        const Node* n = s.g->Find(id);
        const uint32_t owner = n->owner;
        const int lane = n->lane;
        std::map<std::string, uint32_t> macros;
        Link parts[3];
        for (int k = 0; k < 3; k++) {
            if (what[k] == Number) continue;
            const std::string& name = a.args[k]->text;
            uint32_t from = 0;
            if (what[k] == Macro) {
                if (auto it = macros.find(name); it != macros.end()) {
                    from = it->second;
                } else {
                    MacroKind kind;
                    int m = 0;
                    MacroName(name, &kind, &m);
                    from = AddNode(*s.g, MacroDefFor(kind).nodeType, 0, 0, owner, lane);  // as PlaceMacroNodeK
                    s.g->Find(from)->setting = m + 1;
                    macros[name] = from;
                }
            } else {
                for (const Node& x : s.g->nodes)
                    if (x.type == "expr" && !x.owner && x.text.substr(0, x.text.find(' ')) == name) from = x.id;
            }
            if (!from) return false;
            parts[k] = {from, 0, 0};
        }
        InputSlot* to = s.g->Find(id)->In(input);
        to->expr.clear();
        to->value = Value::V({num[0], num[1], num[2]});
        for (int k = 0; k < 3; k++) to->part[k] = parts[k];
        return true;
    }

    // math_add(a, b), math_sin(x, _b: y): an operation node (05; `_`: a hidden input's wire, read without a type check)
    uint32_t MathNode(Scope& s, const Expr& call, uint32_t owner, int lane, bool inMap)
    {
        const uint32_t id = AddNode(*s.g, call.text, 0, 0, owner, lane);
        s.g->Find(id)->label = call.note;
        static const char* names[3] = {"a", "b", "c"};
        if (call.args.size() > 3) return Fail0(call.pos, "引数が多すぎる: " + call.text);
        for (size_t k = 0; k < call.args.size(); k++)
            if (!Arg(s, id, names[k], *call.args[k], inMap, false)) return 0;
        for (const auto& a : call.named) {
            const bool hidden = !a.first.empty() && a.first[0] == '_';
            if (!Arg(s, id, hidden ? a.first.substr(1) : a.first, *a.second, inMap, hidden)) return 0;
        }
        return id;
    }

    bool LevelText(const Expr& e, bool range, std::string* out)
    {
        Value a, b;
        if (e.kind == Expr::Name && e.text == "leaves") return *out = "leaves", true;
        if (EvalConst(e, &a) && a.type == Type::Int && a.i >= 1) return *out = std::to_string(a.i), true;
        if (range && e.kind == Expr::Range && EvalConst(*e.args[0], &a) && EvalConst(*e.args[1], &b) &&
            a.type == Type::Int && b.type == Type::Int && a.i >= 1 && b.i >= a.i) {
            *out = std::to_string(a.i) + ".." + std::to_string(b.i);
            return true;
        }
        return Fail(e.pos, range ? "levels: は 1 以上の数か k1..k2" : "level: は 1 以上の数か leaves");
    }

    // ---- the named attributes upstream (final review minor 1) ----
    // The named attributes the geometry from node `from` (0: what container `owner` gives its chain) can hold, into
    // `out`. False when the reader cannot tell: the start of a group's body (`body`), an iterate's rounds.
    bool Written(const Graph& g, uint32_t from, uint32_t owner, bool body, std::set<std::string>* out,
                 std::set<std::tuple<const Graph*, uint32_t, uint32_t>>& seen, int depth = 0)
    {
        if (depth > 256) return false;
        if (!seen.insert({&g, from, owner}).second) return true;
        if (!from) {
            if (!owner) return !body;  // the drawn body receives layer
            const Node* c = g.Find(owner);
            if (!c || c->type == "iterate") return false;
            const InputSlot* in = c->In("geometry");
            return Written(g, in && in->link.from ? in->link.from : 0, c->owner, body, out, seen, depth + 1);
        }
        const Node* n = g.Find(from);
        if (!n) return false;
        if (n->type == "iterate") return false;
        auto input = [&](const char* name) {
            const InputSlot* in = n->In(name);
            return Written(g, in && in->link.from ? in->link.from : 0, n->owner, body, out, seen, depth + 1);
        };
        if (n->type == "set_attr")
            for (const InputSlot& row : n->inputs)
                if (IsAttrRow(row.name) && !row.off) out->insert(AttrOfRow(row.name));
        if (n->type == "merge" || n->type == "map") {
            bool ok = true;
            for (uint32_t r : n->results) ok = (!r || Written(g, r, 0, body, out, seen, depth + 1)) && ok;
            return input("geometry") && ok;
        }
        if (n->type == "place") return input("template") && input("geometry");
        const NodeDef* d = DefFor(g, n->type);
        if (d && d->group) {
            // the body's writes, then what the call receives
            std::shared_ptr<const Graph> b;
            uint32_t result = 0;
            if (const UserGroup* u = FindUserGroup(g, n->type)) b = u->body, result = u->result;
            else if (!BuiltinGroupBody(n->type, &b, &result)) return false;
            std::set<std::tuple<const Graph*, uint32_t, uint32_t>> inner;
            if (!b || !Written(*b, result, 0, false, out, inner, depth + 1)) return false;
        }
        const int k = d ? d->FirstGeometryInput() : -1;
        if (k < 0) return d != nullptr;  // a source (layer, layer_range): no named attributes
        return input(d->inputs[k].name.c_str());
    }

    // the named attributes an expression reads over the entries it is evaluated on (not inside at / bounds / reduce,
    // which read another geometry)
    static void NamedReads(const Expr& e, std::vector<const Expr*>* out)
    {
        if (e.kind == Expr::Call && (e.text == "at" || e.text == "bounds" || e.text == "reduce")) return;
        if (e.kind == Expr::Attr) out->push_back(&e);
        for (const auto& a : e.args) NamedReads(*a, out);
        for (const auto& a : e.named) NamedReads(*a.second, out);
    }
    static bool IsNumberAttr(const std::string& a)
    {
        return a == "index" || a == "id" || a == "count" || a == "pick" || a == "iteration" || a == "L" ||
               a.rfind("index.", 0) == 0 || a.rfind("count.", 0) == 0;
    }

    // `up`: the unit before the block (0: the chain's start in container `owner`)
    // D56: the rows of `@{ }` as the Set Attributes node's inputs "@<attribute>", in order, each through Arg (a value
    // statement's name alone is a wire: D55); a row written `// @a = e` is off
    bool SetRows(Scope& s, uint32_t id, const Expr& block, bool inMap, uint32_t up, uint32_t owner)
    {
        bool ok = true;
        std::set<std::string> lines, written;
        bool known = false, checked = false;
        for (size_t k = 0; k < block.sets.size(); k++) {
            const std::string& a = block.sets[k].first;
            const Expr& value = *block.sets[k].second;
            const bool off = k < block.setsOff.size() && block.setsOff[k];
            {
                InputSlot row;
                row.name = "@" + a;
                row.off = off;
                if (const InputDef* d = InputDefOf(*s.g, *s.g->Find(id), row.name)) row.value = d->dflt;
                s.g->Find(id)->inputs.push_back(std::move(row));
            }
            // 03: one row per attribute, an off one too (a row is named by its attribute: D56)
            if (!lines.insert(a).second) {
                ok = Fail(value.pos, "同じ属性を 2 行で書いている: @" + a);
                continue;
            }
            if (!Arg(s, id, "@" + a, value, inMap, false)) ok = false;
            // the numbers and pick are not written (an off row too: its check box would turn it on)
            if (IsNumberAttr(a) || a.rfind("parent.", 0) == 0 || (a.rfind("world.", 0) == 0 && a != "world.position"))
                ok = Fail(value.pos, "@" + a + " には書けない");
            if (off) continue;  // an off row is kept as written; it writes nothing
            std::vector<const Expr*> reads;
            NamedReads(value, &reads);
            for (const Expr* r : reads) {
                const std::string& n = r->text;
                // 02: no parent at the outermost level of the drawn body
                if (n.rfind("parent.", 0) == 0 && !owner && !s.group && !inMap)
                    ok = Fail(r->pos, "いちばん外の階層には親がない: @" + n);
                if (IsNumberAttr(n) || FindBuiltin(n) || n == "x" || n == "y" || n == "z" || n == "conv" ||
                    n.rfind("world.", 0) == 0 || n.rfind("parent.", 0) == 0)
                    continue;
                // 02: a named attribute nothing upstream writes, where the reader can tell
                if (!checked) {
                    std::set<std::tuple<const Graph*, uint32_t, uint32_t>> seen;
                    known = Written(*s.g, up, owner, s.group != nullptr, &written, seen);
                    checked = true;
                }
                if (known && !written.count(n)) ok = Fail(r->pos, "@" + n + " を書く所が上流にない");
            }
        }
        return ok;
    }

    // ---- chains ----
    // The node at the end of a chain (0 on an error). `skip`: the chain's start that the container gives instead.
    uint32_t Chain(Scope& s, const Expr& e, uint32_t owner, int lane, bool inMap, const Expr* skip = nullptr)
    {
        if (IsLayerName(e)) {
            const uint32_t id = AddNode(*s.g, "layer", 0, 0, owner, lane);
            s.g->Find(id)->setting = -1;
            return id;
        }
        if (e.kind == Expr::Index && IsLayerName(*e.args[0])) {
            Value k;
            if (!EvalConst(*e.args[1], &k) || k.type != Type::Int || k.i < 0 || k.i >= kNumLayers)
                return Fail0(e.args[1]->pos, "layer[k] の k は 0〜7 の数");
            const uint32_t id = AddNode(*s.g, "layer", 0, 0, owner, lane);
            s.g->Find(id)->setting = static_cast<int>(k.i);
            return id;
        }
        if (e.kind == Expr::Name) {
            const NodeDef* d = DefFor(*s.g, e.text);
            if (d && !d->group && !NotCallable(e.text) && GivesGeometry(*d)) return Unit(s, e, owner, lane, inMap, skip);
            if (d && d->group) return Fail0(e.pos, "グループは呼び出しで書く: " + e.text + "()");
            if (!Resolve(s, e)) return 0;
            return Fail0(e.pos, "ジオメトリではない: " + e.text);
        }
        if (e.kind == Expr::Call || e.kind == Expr::SetBlock) return Unit(s, e, owner, lane, inMap, skip);
        if (e.kind == Expr::This) return Fail0(e.pos, "this はここでは使えない");
        return Fail0(e.pos, "ジオメトリではない: " + PrintExpr(e));
    }

    uint32_t Unit(Scope& s, const Expr& e, uint32_t owner, int lane, bool inMap, const Expr* skip)
    {
        const std::string name = e.kind == Expr::SetBlock ? "set_attr" : e.text;
        const NodeDef* found = NotCallable(name) ? nullptr : DefFor(*s.g, name);
        if (!found) return Fail0(e.pos, "知らない名前: " + name);
        if (!GivesGeometry(*found)) return Fail0(e.pos, "ジオメトリを返さない: " + name);
        const NodeDef def = *found;  // a copy: the graph's groups may move
        const Expr* upE = Upstream(e);
        uint32_t up = 0;
        if (upE && upE != skip) {
            up = Chain(s, *upE, owner, lane, inMap, skip);
            if (!up) return 0;
        }
        std::string memoKey;
        if (def.group && e.kind == Expr::Call) {
            memoKey = std::to_string(owner) + "/" + std::to_string(lane) + "/" + std::to_string(up) + "/" + CallKey(e);
            if (auto m = s.memo.find(memoKey); m != s.memo.end()) return m->second;
        }
        const uint32_t id = AddNode(*s.g, name, 0, 0, owner, lane);
        s.g->Find(id)->label = e.note;
        if (up) {
            const int k = def.FirstGeometryInput();
            if (k < 0) return Fail0(e.pos, name + " は受け取らない（|> の右に置けない）");
            Wire(s, id, def.inputs[k].name, up);
        }
        if (name == "merge") return Merge(s, e, id, upE != nullptr, owner, lane, inMap) ? id : 0;
        if (e.kind == Expr::SetBlock) return SetRows(s, id, e, inMap, up, owner) ? id : 0;
        if (e.kind == Expr::Name) return id;

        // positional arguments: the inputs in order, without the pipe-only geometry and what `|>` filled
        std::vector<std::string> targets;
        const int pipeOnly = def.PipeOnlyInput(), firstGeo = def.FirstGeometryInput();
        for (int k = 0; k < (int)def.inputs.size(); k++) {
            if (k == pipeOnly || (up && k == firstGeo)) continue;
            targets.push_back(def.inputs[k].name);
        }
        size_t positional = e.args.size();
        const bool chainLast = name == "map" || name == "iterate";
        const bool blockLast = name == "set_attr";
        if (chainLast || blockLast) {
            if (!positional) return Fail0(e.pos, chainLast ? name + " の中の鎖がない" : "set_attr の @{ } がない");
            positional--;
        }
        for (size_t k = 0; k < positional; k++) {
            if (k >= targets.size()) return Fail0(e.args[k]->pos, "引数が多すぎる: " + name);
            if (!Arg(s, id, targets[k], *e.args[k], inMap, false)) return 0;
        }
        for (const auto& a : e.named) {
            if (a.first == "|>") continue;
            if ((a.first == "level" && name == "map") || (a.first == "levels" && name == "flatten")) {
                std::string level;
                if (!LevelText(*a.second, name == "flatten", &level)) return 0;
                s.g->Find(id)->level = level;
                continue;
            }
            if (!a.first.empty() && a.first[0] == '_') return Fail0(a.second->pos, "_ の付いた引数は演算のノードだけ: " + a.first);
            if (!Arg(s, id, a.first, *a.second, inMap, false)) return 0;
        }
        if (blockLast) {
            const Expr& block = *e.args.back();
            if (block.kind != Expr::SetBlock || Upstream(block)) return Fail0(block.pos, "set_attr の最後の引数は @{ }");
            if (!SetRows(s, id, block, inMap, up, owner)) return 0;
        }
        if (chainLast) {
            const uint32_t inner = Chain(s, *e.args.back(), id, 0, inMap || name == "map");
            if (!inner) return 0;
            s.g->Find(id)->results = {inner};
        }
        if (!memoKey.empty()) s.memo[memoKey] = id;
        return id;
    }

    // merge(a, b, ...): the lanes inside it. Without `|>`, lanes that all start with the same group call (or a source)
    // share that call outside the merge (plan E, decision 3), when two or more start with it. Not in a map a call that
    // writes each copy: at the chain's head it writes the copy, in a lane the copy's content (02 "map").
    // fan: written `x |> merge(...)` (x may be what the container's merge gives this lane).
    bool Merge(Scope& s, const Expr& e, uint32_t id, bool fan, uint32_t owner, int lane, bool inMap)
    {
        for (const auto& a : e.named)
            if (a.first != "|>") return Fail(a.second->pos, "知らない引数: " + a.first);
        s.g->Find(id)->fan = fan;
        const Expr* shared = nullptr;
        if (!fan) {
            bool ok = true;
            int starts = 0;
            std::string key;
            for (const auto& l : e.args) {
                const Expr* st = Innermost(*l);
                if (IsSource(*st)) continue;
                const NodeDef* d = st->kind == Expr::Call ? DefFor(*s.g, st->text) : nullptr;
                if (!d || !d->group) {
                    ok = false;
                    break;
                }
                starts++;
                if (!shared) shared = st, key = CallKey(*st);
                else if (CallKey(*st) != key) ok = false;
            }
            if (!ok || starts < 2 || (shared && inMap && EachCopyIn(*s.g, shared->text))) shared = nullptr;
        }
        if (shared) {
            const uint32_t x = Unit(s, *shared, owner, lane, inMap, nullptr);
            if (!x) return false;
            Wire(s, id, "geometry", x);
        }
        std::vector<uint32_t> results;
        for (size_t k = 0; k < e.args.size(); k++) {
            const Expr& l = *e.args[k];
            const Expr* st = Innermost(l);
            const Expr* skip = shared && !IsSource(*st) ? st : nullptr;
            uint32_t r = 0;
            if (&l != skip) {
                r = Chain(s, l, id, static_cast<int>(k), inMap, skip);
                if (!r) return false;
            }
            results.push_back(r);
        }
        s.g->Find(id)->results = results;
        return true;
    }

    // ---- statements ----
    bool CheckStatements(const Program& prog);
    bool ReadGroup(const Stmt& st, Graph* g);
};

// Names referenced by an expression (calls too)
void Refs(const Expr& e, std::set<std::string>* names, std::set<std::string>* calls)
{
    if (e.kind == Expr::Name) names->insert(e.text);
    if (e.kind == Expr::Call) calls->insert(e.text);
    for (const auto& a : e.args) Refs(*a, names, calls);
    for (const auto& a : e.named) Refs(*a.second, names, calls);
    for (const auto& a : e.sets) Refs(*a.second, names, calls);
}

bool Reader::CheckStatements(const Program& prog)
{
    const Stmt* body = nullptr;
    for (const Stmt& st : prog.stmts) {
        if (st.kind == Stmt::Body) {
            if (body) return Fail(st.pos, "描く本体が 2 つある（同じものを 2 か所で使うときはグループにする）");
            body = &st;
            continue;
        }
        if (values_.count(st.name) || groups_.count(st.name)) {
            Fail(st.pos, "名前が重なっている: " + st.name);
            continue;
        }
        if (IsReservedName(st.name)) {
            Fail(st.pos, "組み込みと同じ名前: " + st.name);
            continue;
        }
        (st.kind == Stmt::Group ? groups_ : values_)[st.name] = &st;
    }
    if (!body) {
        Pos end;
        if (!prog.stmts.empty()) end = prog.stmts.back().pos;
        Fail(end, "描く本体がない");
    }
    if (!errs_->empty()) return false;

    // value statements: no cycles; group definitions: no recursion
    for (int pass = 0; pass < 2; pass++) {
        const auto& table = pass ? groups_ : values_;
        std::map<std::string, int> state;  // 1 visiting, 2 done
        std::function<bool(const std::string&)> visit = [&](const std::string& n) -> bool {
            if (state[n] == 2) return true;
            if (state[n] == 1) return false;
            state[n] = 1;
            const Stmt& st = *table.at(n);
            std::set<std::string> names, calls;
            if (st.value) Refs(*st.value, &names, &calls);
            for (const Param& p : st.params)
                if (p.dflt) Refs(*p.dflt, &names, &calls);
            for (const std::string& r : pass ? calls : names)
                if (table.count(r) && !visit(r)) return false;
            state[n] = 2;
            return true;
        };
        for (const Stmt& st : prog.stmts) {
            if (!table.count(st.name) || table.at(st.name) != &st || state[st.name] == 2) continue;
            if (!visit(st.name)) {
                if (pass) Fail(st.pos, "グループの再帰: " + st.name + "（繰り返しは iterate で書く）");
                else Fail(st.pos, "値の式が輪になっている: " + st.name);
            }
        }
    }
    return errs_->empty();
}

// Matching a new graph to the previous one: a node's place is the path from a root (the output, an Expression
// node's name, a group's result) through the inputs and lanes, with the types on the way.
void Places(const Graph& g, const std::vector<std::pair<uint32_t, std::string>>& roots, std::map<std::string, uint32_t>* byPlace,
            std::vector<uint32_t>* order)
{
    std::set<uint32_t> seen;
    std::function<void(uint32_t, const std::string&)> visit = [&](uint32_t id, const std::string& place) {
        const Node* n = g.Find(id);
        if (!n || seen.count(id)) return;
        seen.insert(id);
        (*byPlace)[place] = id;
        if (order) order->push_back(id);
        for (const InputSlot& s : n->inputs) {
            if (s.link.from)
                if (const Node* f = g.Find(s.link.from)) visit(f->id, place + "<" + s.name + "=" + f->type);
            for (int a = 0; a < 3; a++)
                if (const Node* f = g.Find(s.part[a].from)) visit(f->id, place + "<" + s.name + "." + char('x' + a) + "=" + f->type);
        }
        for (size_t k = 0; k < n->results.size(); k++)
            if (const Node* r = g.Find(n->results[k])) visit(r->id, place + "[" + std::to_string(k) + "]=" + r->type);
    };
    for (const auto& r : roots)
        if (const Node* n = g.Find(r.first)) visit(r.first, r.second + "=" + n->type);
}

std::vector<std::pair<uint32_t, std::string>> Roots(const Graph& g, uint32_t result)
{
    std::vector<std::pair<uint32_t, std::string>> roots;
    if (result) roots.push_back({result, "result"});
    for (const Node& n : g.nodes) {
        if (n.type == "output" && n.owner == 0) roots.push_back({n.id, "output"});
        if (n.type == "expr") roots.push_back({n.id, "expr:" + n.text.substr(0, n.text.find(' '))});
    }
    return roots;
}

// A node's upstream form: its type, the container it is in and what feeds its inputs (not the values: an edited number
// keeps the match). Nodes of the same form are told apart by their order in the graph (the code's order).
std::map<std::string, uint32_t> Forms(const Graph& g)
{
    std::map<uint32_t, uint64_t> memo;
    std::function<uint64_t(uint32_t, int)> form = [&](uint32_t id, int depth) -> uint64_t {
        if (auto m = memo.find(id); m != memo.end()) return m->second;
        const Node* n = g.Find(id);
        if (!n || depth > 512) return 0;
        std::string s = n->type;
        if (n->type == "expr") s += ":" + n->text.substr(0, n->text.find(' '));
        if (n->owner) s += "@" + std::to_string(form(n->owner, depth + 1)) + "[" + std::to_string(n->lane) + "]";
        for (const InputSlot& in : n->inputs) {
            if (in.link.from) s += "<" + in.name + "=" + std::to_string(form(in.link.from, depth + 1));
            for (int a = 0; a < 3; a++)
                if (in.part[a].from) s += "<" + in.name + "." + char('x' + a) + "=" + std::to_string(form(in.part[a].from, depth + 1));
        }
        return memo[id] = HashStr(s);
    };
    std::map<std::string, uint32_t> out;
    std::map<uint64_t, int> seen;
    for (const Node& n : g.nodes) {
        const uint64_t f = form(n.id, 0);
        out[std::to_string(f) + "#" + std::to_string(seen[f]++)] = n.id;
    }
    return out;
}

// Gives g's nodes prev's ids and positions where their upstream forms match; new ids (from prev's nextId) and
// positions left of the node they feed to the rest. Returns the id `result` now has.
uint32_t Adopt(const Graph& prev, Graph& g, uint32_t result, uint32_t prevResult)
{
    std::map<std::string, uint32_t> places;
    std::vector<uint32_t> order;
    Places(g, Roots(g, result), &places, &order);
    const std::map<std::string, uint32_t> oldForms = Forms(prev), newForms = Forms(g);
    std::map<uint32_t, uint32_t> remap;
    std::set<uint32_t> matched, taken;
    for (const auto& p : newForms) {
        auto o = oldForms.find(p.first);
        if (o == oldForms.end()) continue;
        Node* n = g.Find(p.second);
        const Node* old = prev.Find(o->second);
        if (!n || !old || old->type != n->type) continue;
        remap[n->id] = old->id;
        matched.insert(n->id);
        taken.insert(old->id);
        n->x = old->x, n->y = old->y;
    }
    // the rest by their type in the order from the roots, in the same container: a unit put into a chain changes the
    // upstream form of everything below it, which keeps its id, position and frame this way (design 09 "自動の並べ方")
    {
        std::map<std::string, uint32_t> oldPlaces;
        std::vector<uint32_t> oldOrder;
        Places(prev, Roots(prev, prevResult), &oldPlaces, &oldOrder);
        // who reads a node: the first node with a wire from it, else the container whose lane it ends
        auto readers = [](const Graph& gr) {
            std::map<uint32_t, uint32_t> r;
            for (const Node& n : gr.nodes) {
                for (const InputSlot& s : n.inputs) {
                    if (s.link.from) r.emplace(s.link.from, n.id);
                    for (const Link& p : s.part)
                        if (p.from) r.emplace(p.from, n.id);
                }
                for (uint32_t res : n.results)
                    if (res) r.emplace(res, n.id);
            }
            return r;
        };
        const std::map<uint32_t, uint32_t> newReader = readers(g), oldReader = readers(prev);
        // the first node downstream already matched, as prev's id (0: none). Two of the same type are the same node
        // only with the same such node: not a unit of another chain (final review I3)
        auto anchor = [](const std::map<uint32_t, uint32_t>& reader, uint32_t id, const std::function<uint32_t(uint32_t)>& known) {
            for (size_t steps = 0; steps < 100000; ++steps) {
                auto it = reader.find(id);
                if (it == reader.end()) return 0u;
                id = it->second;
                if (const uint32_t k = known(id)) return k;
            }
            return 0u;
        };
        auto newKnown = [&](uint32_t id) -> uint32_t {
            auto it = remap.find(id);
            return it == remap.end() ? 0u : it->second;
        };
        auto oldKnown = [&](uint32_t id) -> uint32_t { return taken.count(id) ? id : 0u; };
        for (uint32_t id : order) {
            Node* n = g.Find(id);
            if (!n || matched.count(id)) continue;
            uint32_t owner = 0;
            if (n->owner) {
                auto o = remap.find(n->owner);
                if (o == remap.end()) continue;  // a new container: its insides are new
                owner = o->second;
            }
            for (uint32_t oid : oldOrder) {
                const Node* old = prev.Find(oid);
                if (!old || taken.count(oid) || old->type != n->type || old->owner != owner || old->lane != n->lane) continue;
                if (n->type == "expr" && old->text.substr(0, old->text.find(' ')) != n->text.substr(0, n->text.find(' '))) continue;
                if (anchor(newReader, id, newKnown) != anchor(oldReader, oid, oldKnown)) continue;
                remap[id] = oid;
                matched.insert(id);
                taken.insert(oid);
                n->x = old->x, n->y = old->y;
                break;
            }
        }
    }
    // positions of the new nodes: left of the node they feed (the walk visits a node after the one it feeds)
    std::set<uint32_t> placed = matched;
    // new named values stacked above the body in the code's order, top first: the code is written by position, so
    // reading it again keeps the statements' order (12/18: it flipped on every read)
    int rootRows = 0, rootRow = 0;
    for (uint32_t id : order)
        if (!placed.count(id) && g.Find(id)->type == "expr") rootRows++;
    std::set<uint32_t> valueTrees;  // new named values and what was placed left of them
    for (uint32_t id : order) {
        Node* n = g.Find(id);
        if (!placed.count(id)) {
            n->x = 0, n->y = 0;
            if (n->type == "expr") n->x = -600, n->y = -120.0 * (rootRows - rootRow++), valueTrees.insert(id);
            placed.insert(id);
        }
        int row = 0;
        auto put = [&](uint32_t from) {
            row++;
            if (!from || placed.count(from)) return;
            if (Node* f = g.Find(from)) {
                f->x = n->x - kNodeColumnStep, f->y = n->y + 70.0 * (row - 1);
                placed.insert(from);
                if (valueTrees.count(n->id)) valueTrees.insert(from);
            }
        };
        for (const InputSlot& s : n->inputs) {
            put(s.link.from);
            for (const Link& p : s.part) put(p.from);
        }
        for (uint32_t r : n->results) put(r);
    }
    // the new named values a column left of the body's leftmost node (they feed it: 12/18, they sat over a long chain)
    double left = 1e300;
    for (const Node& n : g.nodes)
        if (!n.owner && !valueTrees.count(n.id) && n.type != "expr") left = std::min(left, n.x);
    double right = -1e300;
    for (uint32_t id : valueTrees)
        if (const Node* n = g.Find(id); n && !n->owner) right = std::max(right, n->x);
    if (left < 1e299 && right > -1e299 && right > left - kNodeColumnStep)
        for (uint32_t id : valueTrees)
            if (Node* n = g.Find(id)) n->x -= right - (left - kNodeColumnStep);
    uint32_t next = std::max<uint32_t>(prev.nextId, 1);
    for (const Node& n : prev.nodes) next = std::max(next, n.id + 1);
    for (const Node& n : g.nodes)
        if (!remap.count(n.id)) remap[n.id] = next++;
    auto map = [&](uint32_t id) { return id ? remap[id] : 0; };
    for (Node& n : g.nodes) {
        n.id = map(n.id);
        n.owner = map(n.owner);
        for (InputSlot& s : n.inputs) {
            s.link.from = map(s.link.from);
            for (Link& p : s.part) p.from = map(p.from);
        }
        for (uint32_t& r : n.results) r = map(r);
    }
    g.nextId = next;
    return map(result);
}

bool Reader::ReadGroup(const Stmt& st, Graph* g)
{
    UserGroup u;
    u.name = st.name;
    for (const Param& p : st.params) {
        Value v;
        if (!p.dflt || !EvalConst(*p.dflt, &v)) return Fail(p.pos, "引数の既定値は定数で書く: " + p.name);
        InputDef in;
        in.name = p.name, in.type = v.type, in.dflt = v, in.field = true;
        if (p.name == "seed") {
            if (v.type != Type::Int) return Fail(p.pos, "seed は整数");
            in.structural = true, in.field = false;
        }
        u.params.push_back(in);
    }
    InputDef geo;
    geo.name = "geometry", geo.type = Type::Geometry, geo.dflt.type = Type::Geometry;
    u.params.push_back(geo);
    auto body = std::make_shared<Graph>();
    body->groups = g->groups;  // the groups before it
    Scope s;
    s.g = body.get();
    s.group = &st;
    const uint32_t result = Chain(s, *st.value, 0, 0, false);
    if (!result) return false;
    for (InputDef& in : u.params)
        if (s.structuralParams.count(in.name)) in.structural = true, in.field = false;
    const UserGroup* old = FindUserGroup(prev_, st.name);
    // what the code does not say about a parameter: its label, choices and slider range, and that it is structural
    // (a copied built-in's), kept from the graph before (plan F3a final review I4)
    if (old)
        for (InputDef& in : u.params)
            for (const InputDef& was : old->params)
                if (was.name == in.name && was.type == in.type) {
                    in.label = was.label, in.choices = was.choices, in.softMin = was.softMin, in.softMax = was.softMax;
                    if (was.structural) in.structural = true, in.field = false;
                }
    u.result = Adopt(old && old->body ? *old->body : Graph(), *body, result, old ? old->result : 0);
    if (old && old->body) CarryViewParts(*old->body, body.get());  // the body's frames and reroutes (plan F3a)
    u.body = body;
    u.def = UserGroupDef(u);
    g->groups.push_back(std::move(u));
    return true;
}

bool Reader::Run(const Program& prog, Graph* g)
{
    if (!CheckStatements(prog)) return false;
    // the groups, each after those it calls (source order otherwise)
    std::vector<const Stmt*> order;
    std::set<std::string> done;
    std::function<void(const Stmt&)> add = [&](const Stmt& st) {
        if (done.count(st.name)) return;
        done.insert(st.name);
        std::set<std::string> names, calls;
        Refs(*st.value, &names, &calls);
        for (const Param& p : st.params)
            if (p.dflt) Refs(*p.dflt, &names, &calls);
        for (const std::string& c : calls)
            if (groups_.count(c) && c.rfind("unused_", 0) != 0) add(*groups_.at(c));
        order.push_back(&st);
    };
    // `unused_<n> = () => ...;`: units wired to nothing (design 05), not a group
    auto unused = [](const Stmt& st) { return st.name.rfind("unused_", 0) == 0 && st.params.empty(); };
    for (const Stmt& st : prog.stmts)
        if (st.kind == Stmt::Group && !unused(st)) add(st);
    for (const Stmt* st : order)
        if (!ReadGroup(*st, g)) return false;

    Scope top;
    top.g = g;
    for (const Stmt& st : prog.stmts) {
        if (st.kind != Stmt::Value) continue;
        if (st.value->kind == Expr::Tuple) {
            for (const auto& a : st.value->named)
                if (IsGeometryExpr(top, *a.second)) return Fail(a.second->pos, "値の式にジオメトリは入れられない（グループにする）");
        } else if (IsGeometryExpr(top, *st.value)) {
            return Fail(st.value->pos, "値の式にジオメトリは入れられない（グループにする）");
        }
        if (!Names(top, *st.value)) return false;
        const uint32_t id = AddNode(*g, "expr", 0, 0);
        Node* n = g->Find(id);
        n->text = st.name + " = " + PrintExpr(*st.value);
        n->label = st.note;
    }
    for (const Stmt& st : prog.stmts) {
        if (st.kind != Stmt::Body) continue;
        const uint32_t end = Chain(top, *st.value, 0, 0, false);
        if (!end) return false;
        const uint32_t out = AddNode(*g, "output", 0, 0);
        g->Find(out)->In("geometry")->link = {end, 0, 0};
        g->Find(out)->label = st.note;
    }
    for (const Stmt& st : prog.stmts)
        if (st.kind == Stmt::Group && unused(st) && !Chain(top, *st.value, 0, 0, false)) return false;
    Adopt(prev_, *g, 0, 0);
    return errs_->empty();
}

}  // namespace

bool CodeToGraph(const std::string& code, const Graph& previous, Graph* out, std::vector<Diag>* errors,
                 std::vector<Diag>* notes)
{
    (void)notes;
    std::vector<Diag> local;
    std::vector<Diag>* errs = errors ? errors : &local;
    Program prog;
    Diag d;
    if (!ParseProgram(code, &prog, &d)) {
        errs->push_back(d);
        return false;
    }
    Graph g;
    std::vector<Diag> mine;  // this read's errors (errors may hold earlier ones)
    Reader reader(previous, &mine);
    if (!reader.Run(prog, &g)) {
        errs->insert(errs->end(), mine.begin(), mine.end());
        return false;
    }
    g.revision = previous.revision;
    for (MacroKind kind : kMacroKinds) {
        const MacroDef& def = MacroDefFor(kind);
        for (int k = 0; k < def.count; k++) MacroSettings(g, kind)[k] = MacroSettings(previous, kind)[k];
    }
    g.unknownLines = previous.unknownLines;
    CarryViewParts(previous, &g);  // design 09 "コードを読み直したとき"
    *out = std::move(g);
    return true;
}

bool CheckFormulaNames(const Graph& g, const Expr& e, const std::vector<std::string>* params, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    switch (e.kind) {
    case Expr::Name: {
        const std::string& n = e.text;
        if (params && std::find(params->begin(), params->end(), n) != params->end()) {
            if (n == "seed") return no("グループの本体の中で引数 seed は読めない（中の乱数に混ざる）");
            return true;
        }
        bool value = false;
        // outside a group's body: the value statements; an opened body's Group Input nodes name its parameters (F3a)
        if (!params)
            for (const Node& x : g.nodes)
                value = value || (x.type == "expr" && x.text.substr(0, x.text.find(' ')) == n) || (x.type == "param" && x.text == n);
        if (!value && !IsBuiltinValue(n)) return no("知らない名前: " + n);
        return true;
    }
    case Expr::Call:
        if (!IsExprFunction(e.text) && !FindMathOpByCodeName(e.text) && !(DefFor(g, e.text) && !NotCallable(e.text)))
            return no("知らない名前: " + e.text);
        break;
    case Expr::Str: return no("文字列はここに書けない");
    case Expr::SetBlock: return no("@{ } はここに書けない");
    default: break;
    }
    const bool table = e.kind == Expr::Call && (e.text == "index_table" || e.text == "weighted_random");
    for (const auto& a : e.args)
        if (!(table && a->kind == Expr::Str && &a == &e.args[0]) && !CheckFormulaNames(g, *a, params, why)) return false;
    for (const auto& a : e.named)
        if (!(table && a.second->kind == Expr::Str && (a.first == "rows" || a.first == "keys")) &&
            !CheckFormulaNames(g, *a.second, params, why))
            return false;
    return true;
}

}  // namespace dx5
