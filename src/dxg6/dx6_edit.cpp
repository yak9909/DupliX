// DupliX 2 (plan F1): the editor's operations on the new core (from src/dxg5/dx5_edit.cpp, without keys, salts and
// Set Block bodies: nodes are ids in containers, inputs may hold formulas).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"

namespace dx5 {

namespace {

// an Expression node's statement name ("a" of "a = x * 2" and of "a=2": the name's characters only, plan G3b1)
std::string ExprName(const Node& n)
{
    if (n.type != "expr") return std::string();
    size_t i = 0;
    while (i < n.text.size() && std::isspace((unsigned char)n.text[i])) i++;
    size_t e = i;
    while (e < n.text.size() && (std::isalnum((unsigned char)n.text[e]) || n.text[e] == '_')) e++;
    return n.text.substr(i, e - i);
}

// what an Expression's formula reads and gives: its inputs (unknown names and macros, in the written order) and its
// outputs' names
struct FormulaSockets {
    bool ok = false;
    Diag error;
    std::string name;
    std::vector<std::string> inputs, outputs;
    bool tuple = false;  // `name = (x: e, y: e)`
};

FormulaSockets ReadFormula(const Graph& g, uint32_t self, const std::string& text)
{
    FormulaSockets s;
    Program p;
    if (!ParseProgram(text + ";", &p, &s.error)) return s;
    if (p.stmts.size() != 1 || p.stmts[0].kind != Stmt::Value) {
        s.error.msg = "write one statement: name = formula";
        return s;
    }
    const Stmt& st = p.stmts[0];
    s.name = st.name;
    // the names something else gives: other value statements, the built-in values (05 "名前の解き方")
    std::set<std::string> known = {"true", "false", "time", "random_seed", "origin"};
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.id != self) known.insert(ExprName(n));
    std::function<void(const Expr&)> walk = [&](const Expr& x) {
        if (x.kind == Expr::Name && !known.count(x.text) &&
            std::find(s.inputs.begin(), s.inputs.end(), x.text) == s.inputs.end())
            s.inputs.push_back(x.text);
        for (const auto& a : x.args) walk(*a);
        for (const auto& a : x.named) walk(*a.second);
    };
    walk(*st.value);
    s.tuple = st.value->kind == Expr::Tuple;
    if (s.tuple)
        for (const auto& part : st.value->named) s.outputs.push_back(part.first);
    else
        s.outputs.push_back(st.name);  // one output, named as the statement (OutputsOf)
    s.ok = true;
    return s;
}

// the nearest Macro node of macro k+1 that no input is wired from
uint32_t FindOrphanMacroNode(const Graph& g, const Node& expr, MacroKind kind, int k)
{
    std::set<uint32_t> connected;
    for (const Node& n : g.nodes)
        for (const InputSlot& in : n.inputs)
            for (const Link& link : {in.link, in.part[0], in.part[1], in.part[2]})
                if (link.from) connected.insert(link.from);
    const char* type = MacroDefFor(kind).nodeType;
    uint32_t nearest = 0;
    double nearestDistance = 0;
    for (const Node& n : g.nodes) {
        if (n.type != type || n.setting != k + 1 || connected.count(n.id) || n.owner != expr.owner ||
            n.lane != expr.lane)
            continue;
        const double distance = std::hypot(n.x - expr.x, n.y - expr.y);
        if (!nearest || distance < nearestDistance) nearest = n.id, nearestDistance = distance;
    }
    return nearest;
}

// a formula of numbers only ("360 / 12", "vec(1, 2, 3) * 2", "sin(30)") as its value; false when it reads a name, an
// attribute or anything that is not a pure function
bool FoldConst(const Expr& e, Value* out)
{
    if (EvalConst(e, out)) return true;
    static const std::map<std::string, std::string> binary = {
        {"+", "add"}, {"-", "sub"}, {"*", "mul"}, {"/", "div"}, {"%", "mod"}, {"**", "pow"}, {"==", "eq"},
        {"!=", "ne"}, {"<", "lt"},  {"<=", "le"}, {">", "gt"},  {">=", "ge"}, {"&&", "and"}, {"||", "or"}};
    std::string op, err;
    Value a[4];
    int n = 0;
    switch (e.kind) {
    case Expr::Unary: op = e.text == "-" ? "neg" : "not"; break;
    case Expr::Binary: {
        auto it = binary.find(e.text);
        if (it == binary.end()) return false;
        op = it->second;
        break;
    }
    case Expr::Cond: {
        Value c;
        return FoldConst(*e.args[0], &c) && FoldConst(*e.args[AsFloat(c) != 0 ? 1 : 2], out);
    }
    case Expr::Call: {
        static const std::set<std::string> notPure = {"random", "at", "accumulate", "rank", "bounds", "reduce",
                                                      "layer_set", "index_table", "weighted_random", "affine"};
        if (!e.named.empty() || notPure.count(e.text)) return false;
        const MathOpDef* m = FindMathOpByCodeName(e.text);
        op = m ? m->impl : e.text;
        break;
    }
    default: return false;
    }
    if (e.args.size() > 4) return false;
    for (const auto& x : e.args)
        if (!FoldConst(*x, &a[n++])) return false;
    return MathOp(op, a, n, out, &err);
}

// ---- fields: what varies per element (design 03) ----

bool IsFieldValue(const Graph& g, const Node& n, int output, int depth);

bool FormulaIsField(const Graph& g, const Node* self, const Expr& e, int depth);

// the value an input gives: its wire (when it counts), its components' wires, or its formula
bool InputIsField(const Graph& g, const Node& n, int k, int depth)
{
    const InputSlot& s = n.inputs[k];
    if (s.link.from && LinkActive(g, n, k))
        if (const Node* from = g.Find(s.link.from); from && IsFieldValue(g, *from, s.link.output, depth + 1)) return true;
    for (const Link& part : s.part)
        if (part.from)
            if (const Node* from = g.Find(part.from); from && IsFieldValue(g, *from, part.output, depth + 1)) return true;
    if (!s.link.from && !s.expr.empty()) {
        std::unique_ptr<Expr> e;
        Diag d;
        if (ParseExpr(s.expr, &e, &d) && FormulaIsField(g, nullptr, *e, depth + 1)) return true;
    }
    return false;
}

const Node* ExprNamed(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (n.type == "expr" && ExprName(n) == name) return &n;
    return nullptr;
}

// as the reader's IsField (dx6_read.cpp), with an Expression's inputs and the graph's value statements
bool FormulaIsField(const Graph& g, const Node* self, const Expr& e, int depth)
{
    if (depth > 256) return false;
    switch (e.kind) {
    case Expr::Attr: return e.text != "count" && e.text != "iteration";
    case Expr::Name: {
        if (self)
            for (int k = 0; k < (int)self->inputs.size(); k++)
                if (self->inputs[k].name == e.text) return InputIsField(g, *self, k, depth);
        const Node* v = ExprNamed(g, e.text);
        return v && v != self && IsFieldValue(g, *v, 0, depth + 1);
    }
    case Expr::Member:
        // p.y of a statement p = (x: ..., y: ...): its output y
        if (e.args[0]->kind == Expr::Name && !(self && self->In(e.args[0]->text)))
            if (const Node* v = ExprNamed(g, e.args[0]->text); v && v != self) {
                const std::vector<OutputDef> outs = OutputsOf(g, *v);
                for (int k = 0; k < (int)outs.size(); k++)
                    if (outs[k].name == e.text) return IsFieldValue(g, *v, k, depth + 1);
            }
        break;
    case Expr::Call:
        if (e.text == "random" || e.text == "rank" || e.text == "accumulate" || e.text == "index_table" ||
            e.text == "weighted_random")
            return true;
        if (e.text == "bounds" || e.text == "reduce") return false;
        if (e.text == "at") return e.args.size() >= 2 && FormulaIsField(g, self, *e.args[1], depth + 1);
        if (const NodeDef* d = DefFor(g, e.text); d && !d->outputs.empty() && d->outputs[0].type == Type::Geometry)
            return false;
        break;
    default: break;
    }
    for (const auto& a : e.args)
        if (FormulaIsField(g, self, *a, depth + 1)) return true;
    for (const auto& a : e.named)
        if (FormulaIsField(g, self, *a.second, depth + 1)) return true;
    return false;
}

// a pure function of its inputs: a field when a used input is
bool IsPureFunction(const std::string& t)
{
    return IsMathFamily(t) || t == "affine" || t == "decompose" || t == "combine_xyz" || t == "separate_xyz";
}

bool IsFieldValue(const Graph& g, const Node& n, int output, int depth)
{
    if (depth > 256) return false;
    const std::string& t = n.type;
    if (t == "expr") {
        Program p;
        Diag d;
        if (!ParseProgram(n.text + ";", &p, &d) || p.stmts.size() != 1 || !p.stmts[0].value) return false;
        const Expr& v = *p.stmts[0].value;
        if (v.kind == Expr::Tuple)
            return output >= 0 && output < (int)v.named.size() && FormulaIsField(g, &n, *v.named[output].second, depth + 1);
        return FormulaIsField(g, &n, v, depth + 1);
    }
    if (t == "attr") return n.text != "count" && n.text != "iteration";
    if (t == "random" || t == "rank" || t == "accumulate" || t == "index_table" || t == "weighted_random") return true;
    // a group's parameter is read as its formula name is: not a field here; a call giving it a field is checked where it
    // reaches a structural input (SetGroupBody, plan F3a)
    if (t == "param") return false;
    if (t == "at") {
        const InputSlot* s = n.In("index");
        return s && InputIsField(g, n, (int)(s - n.inputs.data()), depth);
    }
    if (!IsPureFunction(t)) return false;  // single values (time, macros, bounds, reduce, ...) and geometry
    for (int k = 0; k < (int)n.inputs.size(); k++)
        if (InputVisible(g, n, k) && InputIsField(g, n, k, depth)) return true;
    return false;
}

// does a field coming into this input make the node's outputs fields?
bool Propagates(const Graph& g, const Node& n, const std::string& input)
{
    if (n.type == "expr") return n.In(input) != nullptr;
    if (n.type == "at") return input == "index";
    (void)g;
    return IsPureFunction(n.type);
}

bool RequiresSingleValue(const InputDef* d) { return d && (d->structural || !d->field); }

// does the formula read the name (as a name, or its member p.y)?
bool ReadsName(const Expr& e, const std::string& name)
{
    if (e.kind == Expr::Name && e.text == name) return true;
    for (const auto& a : e.args)
        if (ReadsName(*a, name)) return true;
    for (const auto& a : e.named)
        if (ReadsName(*a.second, name)) return true;
    return false;
}

bool FormulaReadsName(const std::string& text, const std::string& name)
{
    std::unique_ptr<Expr> e;
    Diag d;
    return ParseExpr(text, &e, &d) && ReadsName(*e, name);
}

// following the outputs that would become fields (also into vector components): the first input that takes single
// values, as "grid.count_x cannot vary per element (through math)"; "" none. outputMap: a formula's outputs that stay.
std::string DownstreamFieldRefusal(const Graph& g, const Node& through, const std::vector<int>* outputMap = nullptr)
{
    std::vector<uint32_t> pending = {through.id};
    std::set<uint32_t> seen = {through.id};
    while (!pending.empty()) {
        const uint32_t from = pending.back();
        pending.pop_back();
        const auto feeds = [&](const Link& link) {
            if (link.from != from) return false;
            return !outputMap || from != through.id ||
                   (link.output >= 0 && link.output < (int)outputMap->size() && (*outputMap)[link.output] >= 0);
        };
        for (const Node& n : g.nodes) {
            for (int k = 0; k < (int)n.inputs.size(); k++) {
                const InputSlot& s = n.inputs[k];
                const bool whole = feeds(s.link) && LinkActive(g, n, k);
                const auto part = std::find_if(std::begin(s.part), std::end(s.part), feeds);
                if (!whole && part == std::end(s.part)) continue;
                if (RequiresSingleValue(InputDefOf(g, n, s.name))) {
                    const std::string suffix = whole ? "" : std::string(".") + "xyz"[part - std::begin(s.part)];
                    return n.type + "." + s.name + suffix + " cannot vary per element (through " + through.type + ")";
                }
                if (Propagates(g, n, s.name) && seen.insert(n.id).second) pending.push_back(n.id);
            }
        }
        // an Expression's value also goes by its name: into inputs' formulas and other Expressions' formulas
        const Node* source = g.Find(from);
        if (!source || source->type != "expr") continue;
        const std::string name = ExprName(*source);
        for (const Node& n : g.nodes) {
            if (n.id == from) continue;
            if (n.type == "expr") {
                Program p;
                Diag d;
                bool reads = !n.In(name) && ParseProgram(n.text + ";", &p, &d) && p.stmts.size() == 1 &&
                             p.stmts[0].value && ReadsName(*p.stmts[0].value, name);
                for (const InputSlot& s : n.inputs) reads = reads || (!s.link.from && FormulaReadsName(s.expr, name));
                if (reads && seen.insert(n.id).second) pending.push_back(n.id);
                continue;
            }
            for (int k = 0; k < (int)n.inputs.size(); k++) {
                const InputSlot& s = n.inputs[k];
                if (s.link.from || s.expr.empty() || !FormulaReadsName(s.expr, name)) continue;
                if (RequiresSingleValue(InputDefOf(g, n, s.name)))
                    return n.type + "." + s.name + " cannot vary per element (through " + name + ")";
                if (InputVisible(g, n, k) && Propagates(g, n, s.name) && seen.insert(n.id).second) pending.push_back(n.id);
            }
        }
    }
    return "";
}

bool Feeds(const Graph& g, uint32_t source, uint32_t target)
{
    std::vector<uint32_t> todo = {source};
    std::set<uint32_t> seen;
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        if (id == target) return true;
        if (!seen.insert(id).second) continue;
        const Node* node = g.Find(id);
        if (!node) continue;
        for (const InputSlot& s : node->inputs) {
            if (s.link.from) todo.push_back(s.link.from);
            for (const Link& part : s.part)
                if (part.from) todo.push_back(part.from);
        }
    }
    return false;
}

// A vector input's component named by `input` ("position.x").
struct PartRef {
    InputSlot* slot = nullptr;
    int axis = -1;
    const InputDef* def = nullptr;
};

bool ResolvePart(Graph& g, uint32_t id, const std::string& input, PartRef* r)
{
    Node* n = g.Find(id);
    if (!n) return false;
    std::string base;
    int axis = -1;
    if (!PartName(input, &base, &axis)) return false;
    InputSlot* s = n->In(base);
    const InputDef* d = InputDefOf(g, *n, base);
    if (!s || !d || axis >= d->dims) return false;
    if (n->type == "vmath") {
        if (!IsXYZ(MathInputType(g, *n, (int)(s - n->inputs.data())))) return false;
    } else if (!d->HasXYZComponents()) {
        return false;
    }
    *r = {s, axis, d};
    return true;
}

Link* InputLinkOf(Graph& g, Node& node, const std::string& input, PartRef& resolved)
{
    if (ResolvePart(g, node.id, input, &resolved)) return &resolved.slot->part[resolved.axis];
    resolved.slot = node.In(input);
    return resolved.slot ? &resolved.slot->link : nullptr;
}

std::string FieldConnectionRefusal(const Graph& g, uint32_t from, int output, const Node& to, const PartRef& target,
                                   const InputDef* def, const std::string& input)
{
    const Node* a = g.Find(from);
    if (!a || !IsFieldValue(g, *a, output, 0)) return "";
    if (RequiresSingleValue(def)) return input + " cannot vary per element";
    if (target.axis < 0 && !InputVisible(g, to, (int)(target.slot - to.inputs.data()))) return "";  // not read
    return Propagates(g, to, target.slot->name) ? DownstreamFieldRefusal(g, to) : "";
}

int FreeMacroK(const Graph& g, MacroKind kind)
{
    const uint32_t taken = UsedMacrosK(g, kind) | MacroNodeBitsOf(g, kind);
    const MacroDef& def = MacroDefFor(kind);
    const MacroSetting* settings = MacroSettings(g, kind);
    for (int k = 0; k < def.count; k++)
        if (!(taken >> k & 1) && settings[k].name.empty()) return k;
    return -1;
}

InputSlot NewExprInput(const std::string& name)
{
    InputSlot x;
    x.name = name;
    x.value = Value::F(0);
    MacroKind kind;
    if (MacroName(name, &kind) && IsMacro3(kind)) Convert(Value::F(0), MacroDefFor(kind).type, &x.value);
    return x;
}

}  // namespace

// ---- nodes and wires ----

bool IsField(const Graph& g, uint32_t node, int output)
{
    const Node* n = g.Find(node);
    return n && IsFieldValue(g, *n, output, 0);
}

bool InputIsField(const Graph& g, const Node& n, const std::string& input)
{
    const InputSlot* s = n.In(input);
    return s && InputIsField(g, n, (int)(s - n.inputs.data()), 0);
}

uint32_t AddNodeAt(Graph& g, const std::string& type, double x, double y, uint32_t owner, int lane)
{
    if (!DefFor(g, type) && !FindMathOpByCodeName(type)) return 0;
    if (type == "output" && g.OutputNode()) return 0;
    if (owner && !g.Find(owner)) return 0;
    // an Expression node is a value statement: its name is the whole code's, so it stays in the drawn body (the code
    // has no statements inside a Map, Iterate or Merge: plan F1 final review I4)
    if (type == "expr") owner = 0, lane = 0;
    MacroKind kind;
    uint32_t id = 0;
    if (MacroKindOfNode(type, &kind)) {
        // a new Macro node takes a free macro and names it, so the macros panel lists it
        const int k = FreeMacroK(g, kind);
        if (k < 0) return 0;
        MacroSettings(g, kind)[k].name = std::string(MacroDefFor(kind).label) + " " + std::to_string(k + 1);
        id = PlaceMacroNodeK(g, kind, k, x, y);
    } else {
        id = AddNode(g, type, x, y);
    }
    if (Node* n = g.Find(id)) n->owner = owner, n->lane = lane;
    // a container comes with its lanes (plan G2a review I2): Map and Iterate one, empty; Merge two of ident, as the
    // rack starts one (merge(ident, ident))
    if (Node* n = g.Find(id); n && (type == "map" || type == "iterate")) n->results.assign(1, 0);
    if (Node* n = g.Find(id); n && type == "merge") {
        std::vector<uint32_t> lanes;
        for (int k = 0; k < 2; ++k) {
            const uint32_t i = AddNode(g, "ident", x, y + 80.0 * (k + 1));
            g.Find(i)->owner = id, g.Find(i)->lane = k;
            lanes.push_back(i);
        }
        g.Find(id)->results = lanes;
    }
    return id;
}

bool RemoveNode(Graph& g, uint32_t id, bool tidyViewParts)
{
    if (!g.Find(id)) return false;
    // a container (Map, Iterate, Merge) takes what it holds with it
    std::set<uint32_t> gone = {id};
    for (bool again = true; again;) {
        again = false;
        for (const Node& n : g.nodes)
            if (n.owner && gone.count(n.owner) && gone.insert(n.id).second) again = true;
    }
    g.nodes.erase(std::remove_if(g.nodes.begin(), g.nodes.end(), [&](const Node& n) { return gone.count(n.id) > 0; }),
                  g.nodes.end());
    for (Node& n : g.nodes) {
        for (InputSlot& s : n.inputs) {
            if (gone.count(s.link.from)) s.link = {};
            for (Link& part : s.part)
                if (gone.count(part.from)) part = {};
        }
        for (uint32_t& r : n.results)
            if (gone.count(r)) r = 0;  // the lane gives nothing (not a node that is gone)
    }
    if (tidyViewParts) TidyViewParts(g);
    return true;
}

bool MoveNode(Graph& g, uint32_t id, double x, double y)
{
    Node* n = g.Find(id);
    if (!n) return false;
    n->x = x, n->y = y;
    return true;
}

Link* InputLink(Graph& g, uint32_t to, const std::string& input)
{
    Node* node = g.Find(to);
    PartRef resolved;
    return node ? InputLinkOf(g, *node, input, resolved) : nullptr;
}

bool Connect(Graph& g, uint32_t from, int output, uint32_t to, const std::string& input, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    const Node* a = g.Find(from);
    Node* b = g.Find(to);
    if (!a || !b || from == to) return no("no such node");
    if (!LinkAllowed(g, from, to)) return no("Can't connect across a Map, Iterate or Merge lane");
    PartRef target;
    Link* link = InputLinkOf(g, *b, input, target);
    if (!link) return no(b->type + " has no input " + input);
    if (output < 0 || output >= (int)OutputsOf(g, *a).size()) return no(a->type + " has no output " + std::to_string(output));
    const Type ot = OutputType(g, *a, output);
    if (target.axis >= 0) {
        // a wire into one component: the adapter
        if (!TypeFits(ot, Type::Float)) return no(std::string("type mismatch: ") + input + " wants a number, got " + TypeName(ot));
        if (Feeds(g, from, to)) return no("that would make a loop");
        const std::string refusal = FieldConnectionRefusal(g, from, output, *b, target, target.def, input);
        if (!refusal.empty()) return no(refusal);
        *link = {from, output, 0};
        target.slot->link = {};
        TidyViewParts(g);
        return true;
    }
    const InputDef* in = InputDefOf(g, *b, input);
    const Type it = in ? in->type : Type::Any;
    if (!TypeFits(ot, it)) return no(std::string("type mismatch: ") + input + " wants " + TypeName(it) + ", got " + TypeName(ot));
    if (ot != Type::Geometry) {
        const std::string r = LinkRefusal(g, to, input, ot);
        if (!r.empty()) return no(r);
    }
    if (Feeds(g, from, to)) return no("that would make a loop");
    if (ot != Type::Geometry) {
        const std::string refusal = FieldConnectionRefusal(g, from, output, *b, target, in, input);
        if (!refusal.empty()) return no(refusal);
    }
    *link = {from, output, 0};
    target.slot->expr.clear();
    for (Link& p : target.slot->part) p = {};  // a whole vector takes off the components' wires
    TidyViewParts(g);
    return true;
}

bool SupportsVectorRows(const Graph& g, const Node& n, int k)
{
    if (k < 0 || k >= (int)n.inputs.size() || n.type == "expr") return false;
    if (n.type == "vmath") return MathInputType(g, n, k) == Type::Vector;
    if (IsMathFamily(n.type)) return false;
    const InputDef* in = InputDefOf(g, n, n.inputs[k].name);
    return in && in->HasXYZComponents();
}

namespace {

bool ScalarType(Type t) { return t == Type::Float || t == Type::Int || t == Type::Bool; }

bool ScalarOutput(const Graph& g, const Node& n, int output, std::map<uint32_t, bool>& checked)
{
    const Type type = OutputType(g, n, output);
    if (type != Type::Any || n.type != "math") return ScalarType(type);
    // Math's operators are polymorphic: scalar operands give a scalar result
    const MathOpDef* m = MathOpOf(n);
    if (!m || m->arity > (int)n.inputs.size()) return false;
    const auto [result, firstVisit] = checked.emplace(n.id, false);
    if (!firstVisit) return result->second;
    for (int k = 0; k < m->arity; k++) {
        const InputSlot& s = n.inputs[k];
        if (HasAdapter(s)) return false;
        if (!s.link.from) {
            if (!ScalarType(s.value.type)) return false;
        } else {
            const Node* from = g.Find(s.link.from);
            if (!from || !ScalarOutput(g, *from, s.link.output, checked)) return false;
        }
    }
    return result->second = true;
}

}  // namespace

bool IsScalarOutput(const Graph& g, uint32_t node, int output)
{
    const Node* n = g.Find(node);
    if (!n || output < 0 || output >= (int)OutputsOf(g, *n).size()) return false;
    std::map<uint32_t, bool> checked;
    return OutputType(g, *n, output) != Type::Bool && ScalarOutput(g, *n, output, checked);
}

bool ShowsRows(const Graph& g, const Node& n, int k) { return SupportsVectorRows(g, n, k) && !n.inputs[k].link.from; }

bool SetMathOp(Graph& g, uint32_t id, const std::string& op, std::string* why)
{
    Node* n = g.Find(id);
    if (!n || !IsMathFamily(n->type)) {
        if (why) *why = "not a math node";
        return false;
    }
    const MathOpDef* next = FindMathOp(n->type, op);
    if (!next) {
        if (why) *why = n->type + " has no operation " + op;
        return false;
    }
    // an operator change can make a stored wire count again
    Node proposed = *n;
    proposed.text = op;
    if (IsFieldValue(g, proposed, 0, 0) && !IsField(g, id, 0)) {
        const std::string refusal = DownstreamFieldRefusal(g, *n);
        if (!refusal.empty()) {
            if (why) *why = refusal;
            return false;
        }
    }
    const MathOpDef* previous = MathOpOf(*n);
    for (int k = 0; k < next->arity && k < (int)n->inputs.size(); ++k) {
        InputSlot& s = n->inputs[k];
        if (s.link.from || HasAdapter(s)) continue;
        const Type type = next->inTypes[k];
        const bool wasVisible = previous && k < previous->arity;
        if (wasVisible ? type == previous->inTypes[k] : type == Type::Any || type == s.value.type) continue;
        s.value = Value{};
        if (type != Type::Any) s.value.type = type;
    }
    n->text = op;
    return true;
}

bool Disconnect(Graph& g, uint32_t to, const std::string& input)
{
    if (PartRef pr; ResolvePart(g, to, input, &pr)) {
        if (!pr.slot->part[pr.axis].from) return false;
        pr.slot->part[pr.axis] = {};
        TidyViewParts(g);
        return true;
    }
    Node* n = g.Find(to);
    InputSlot* s = n ? n->In(input) : nullptr;
    if (!s || (!s->link.from && !HasAdapter(*s))) return false;
    s->link = {};
    for (Link& p : s->part) p = {};
    TidyViewParts(g);
    return true;
}

bool SetRotationParts(InputSlot& input, const std::array<std::optional<double>, 3>& constants)
{
    if (std::none_of(constants.begin(), constants.end(), [](const auto& angle) { return angle.has_value(); })) return true;
    Vec3 angles = XYZComponents(input.value);
    double* axes[] = {&angles.x, &angles.y, &angles.z};
    bool hasWires = false;
    for (int axis = 0; axis < 3; ++axis) {
        if (constants[axis]) *axes[axis] = *constants[axis];
        else if (input.part[axis].from) *axes[axis] = 0, hasWires = true;
    }
    if (hasWires && !FitsRotationAdapter(angles.y, angles.z)) return false;
    input.value = Value::R(QuatXYZ(angles.x, angles.y, angles.z));
    for (int axis = 0; axis < 3; ++axis)
        if (constants[axis]) input.part[axis] = {};
    return true;
}

std::string LinkRefusal(const Graph& g, uint32_t id, const std::string& input, Type from)
{
    const Node* n = g.Find(id);
    if (!n) return "no such node";
    int k = -1;
    for (int i = 0; i < (int)n->inputs.size(); i++)
        if (n->inputs[i].name == input) k = i;
    Type want = MathInputType(g, *n, k);
    if (want == Type::Any)
        if (const InputDef* d = InputDefOf(g, *n, input)) want = d->type;
    if (TypeFits(from, want, MathInputType(g, *n, k) != Type::Any)) return "";
    const MathOpDef* m = MathOpOf(*n);
    return input + " of " + (m ? m->op : n->type) + " is a " + TypeName(want) + ": a " + TypeName(from) + " cannot go in";
}

bool ConnectExpression(Graph& g, uint32_t id, const std::string& input)
{
    Node* n = g.Find(id);
    if (!n) return false;
    PartRef pr;
    const bool part = ResolvePart(g, id, input, &pr);
    if (!part) {
        if (!n->In(input)) return false;
        const InputDef* d = InputDefOf(g, *n, input);
        if (d && (d->type == Type::Geometry || !d->choices.empty())) return false;
    }
    // a statement name no one has: <type>_<input>, then _2, _3, ...
    std::string base = n->type + "_" + AttrOfRow(input);  // a Set Attributes row @x: set_attr_x (D56)
    std::replace(base.begin(), base.end(), '.', '_');
    std::string name = base;
    for (int k = 2; ExprNamed(g, name) || FindUserGroup(g, name) || IsReservedName(name); k++) name = base + "_" + std::to_string(k);
    const double x = n->x - kNodeColumnStep, y = n->y;
    const uint32_t ex = AddNodeAt(g, "expr", x, y);  // in the drawn body (AddNodeAt)
    if (!ex) return false;
    g.Find(ex)->text = name + " = 0";
    if (part) {
        ResolvePart(g, id, input, &pr);
        pr.slot->part[pr.axis] = {ex, 0};
        pr.slot->link = {};
    } else {
        InputSlot* s = g.Find(id)->In(input);
        s->link = {ex, 0};
        s->expr.clear();
        for (Link& p : s->part) p = {};
    }
    TidyViewParts(g);
    return true;
}

// ---- values ----

bool SetConst(Graph& g, uint32_t id, const std::string& input, double v)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {
        if (!std::isfinite(v)) return false;
        v = CleanFloat(v);
        if (pr.slot->value.type == Type::Rotation && HasAdapter(*pr.slot)) {
            std::array<std::optional<double>, 3> constants{};
            constants[pr.axis] = v;
            return SetRotationParts(*pr.slot, constants);
        }
        SetXYZComponent(pr.slot->value, pr.axis, pr.def->structural ? (double)RoundHalfAway(v) : v);
        pr.slot->part[pr.axis] = {};
        pr.slot->expr.clear();
        return true;
    }
    Node* n = g.Find(id);
    InputSlot* s = n ? n->In(input) : nullptr;
    if (!s || !std::isfinite(v)) return false;
    v = CleanFloat(v);  // the decimal the edit stands for (a drag of 0.1 steps, a typed 0.1 + 0.2)
    const InputDef* d = InputDefOf(g, *n, input);
    if ((d && (d->type == Type::Xform || d->type == Type::Rotation)) ||
        MathInputType(g, *n, static_cast<int>(s - n->inputs.data())) == Type::Xform)
        return false;
    Value x = Value::F(v);
    if (d) {
        if (!d->choices.empty()) {
            const int64_t cnt = 1 + std::count(d->choices.begin(), d->choices.end(), '|');
            x = Value::I(std::clamp<int64_t>(RoundHalfAway(v), 0, cnt - 1));
        } else if (d->type == Type::Int || d->structural) {
            x = Value::I(RoundHalfAway(v));
        } else if (d->type == Type::Vector) {
            x = Value::V({v, v, v});
        } else if (d->type == Type::Bool) {
            x = Value::B(v != 0);
        }
    }
    s->value = x;
    s->link = {};
    s->expr.clear();
    for (Link& p : s->part) p = {};
    TidyViewParts(g);
    return true;
}

bool SetConstText(Graph& g, uint32_t id, const std::string& input, const std::string& text, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    Node* n = g.Find(id);
    PartRef pr;
    const bool part = ResolvePart(g, id, input, &pr);
    if (!n || (!n->In(input) && !part)) return no("no such input");
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(text, &e, &d)) return no("col " + std::to_string(d.pos.col) + ": " + d.msg);
    Value v;
    if (!FoldConst(*e, &v)) {
        // a formula: it stays in the input (design 05, D45-25)
        if (part) return no("write vec(...) in " + pr.slot->name + " for a formula");
        if (!CheckFormulaNames(g, *e, nullptr, why)) return false;
        const InputDef* def = InputDefOf(g, *n, input);
        if (FormulaIsField(g, nullptr, *e, 0)) {
            if (RequiresSingleValue(def)) return no(input + " cannot vary per element");
            const int k = static_cast<int>(n->In(input) - n->inputs.data());
            if (InputVisible(g, *n, k) && Propagates(g, *n, input)) {
                const std::string refusal = DownstreamFieldRefusal(g, *n);
                if (!refusal.empty()) return no(refusal);
            }
        }
        InputSlot* s = n->In(input);
        s->expr = PrintExpr(*e);
        s->link = {};
        for (Link& p : s->part) p = {};
        TidyViewParts(g);
        return true;
    }
    if (part) {
        if (IsXYZ(v.type) || v.type == Type::Xform || v.type == Type::Rotation) return no(input + " is one number");
        return SetConst(g, id, input, AsFloat(v)) || no("cannot set " + input);
    }
    const InputDef* def = InputDefOf(g, *n, input);
    if (IsXYZ(v.type) || v.type == Type::Xform || (def && def->type == Type::Rotation && v.type == Type::Rotation)) {
        InputSlot* s = n->In(input);
        Value c;
        if (def && !Convert(v, def->type, &c)) return no(std::string("type mismatch: ") + input + " wants " + TypeName(def->type));
        s->value = def ? c : v;
        if (s->value.type == Type::Vector) s->value.v = {CleanFloat(s->value.v.x), CleanFloat(s->value.v.y), CleanFloat(s->value.v.z)};
        s->link = {};
        s->expr.clear();
        for (Link& p : s->part) p = {};
        TidyViewParts(g);
        return true;
    }
    return SetConst(g, id, input, AsFloat(v)) || no("cannot set " + input);
}

// ---- Expression nodes ----

bool SetFormula(Graph& g, uint32_t exprNode, const std::string& written, std::string* why)
{
    // blank lines and spaces around the statement are not kept: the statement's name is the text's first word (ExprName)
    const size_t first = written.find_first_not_of(" \t\r\n");
    const std::string text = first == std::string::npos ? std::string() : written.substr(first, written.find_last_not_of(" \t\r\n") - first + 1);
    Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") {
        if (why) *why = "not an Expression node";
        return false;
    }
    const FormulaSockets s = ReadFormula(g, exprNode, text);
    if (!s.ok) {
        if (why) *why = "line " + std::to_string(s.error.pos.line) + " col " + std::to_string(s.error.pos.col) + ": " + s.error.msg;
        return false;
    }
    if (FindUserGroup(g, s.name) || IsReservedName(s.name)) {
        if (why) *why = "'" + s.name + "' is the name of a group, a node or a built-in";
        return false;
    }
    if (const Node* other = ExprNamed(g, s.name); other && other->id != exprNode) {
        if (why) *why = "'" + s.name + "' is another statement's name";
        return false;
    }
    // inputs: kept by name (their wire and value), new ones unwired, the others go; a new macro's input comes wired
    // (WireExprMacros, below)
    std::vector<InputSlot> inputs;
    for (const std::string& name : s.inputs) {
        if (const InputSlot* have = n->In(name)) inputs.push_back(*have);
        else if (!MacroName(name)) inputs.push_back(NewExprInput(name));
    }
    // the wires follow the output names that stay
    // (one output before and after: it stays, also when the statement's name changes)
    std::vector<int> outputMap;
    const std::vector<OutputDef> before = OutputsOf(g, *n);
    Program single;
    Diag none;
    const bool wasSingle = before.size() == 1 && ParseProgram(n->text + ";", &single, &none) && single.stmts.size() == 1 &&
                           single.stmts[0].value && single.stmts[0].value->kind != Expr::Tuple;
    const bool isSingle = !s.tuple;
    for (const OutputDef& out : before) {
        const auto it = std::find(s.outputs.begin(), s.outputs.end(), out.name);
        outputMap.push_back(it == s.outputs.end() ? -1 : (int)(it - s.outputs.begin()));
    }
    if (wasSingle && isSingle) outputMap = {0};
    // a formula that makes an output a field: refused when that field would reach an input of single values
    Node proposed = *n;
    proposed.inputs = inputs;
    proposed.text = text;
    for (int k = 0; k < (int)outputMap.size(); k++) {
        const int now = outputMap[k];
        if (now < 0 || !IsFieldValue(g, proposed, now, 0)) continue;
        const std::string refusal = DownstreamFieldRefusal(g, *n, &outputMap);
        if (!refusal.empty()) {
            if (why) *why = refusal;
            return false;
        }
        break;
    }
    n->inputs = std::move(inputs);
    // kept as "name = formula" (also when written "name=formula"): the code and the other readers take the name up to
    // the first space (G3b1 final review I1)
    const size_t eq = text.find('=');
    const size_t rhs = eq == std::string::npos ? std::string::npos : text.find_first_not_of(" \t\r\n", eq + 1);
    n->text = rhs == std::string::npos ? text : s.name + " = " + text.substr(rhs);
    WireExprMacros(g, exprNode);
    auto remapOutput = [&](Link& link) {
        if (link.from != exprNode) return;
        const int output = link.output >= 0 && link.output < (int)outputMap.size() ? outputMap[link.output] : -1;
        if (output < 0) link = {};
        else link.output = output;
    };
    for (Node& m : g.nodes)
        for (InputSlot& in : m.inputs) {
            remapOutput(in.link);
            for (Link& part : in.part) remapOutput(part);
        }
    TidyViewParts(g);  // a wire that now takes another output passes none of its reroutes
    return true;
}

bool WireExprMacros(Graph& g, uint32_t exprNode)
{
    const Node* n = g.Find(exprNode);
    if (!n || n->type != "expr") return false;
    const FormulaSockets fs = ReadFormula(g, exprNode, n->text);
    if (!fs.ok) return false;
    bool changed = false;
    int row = 0;
    for (const std::string& name : fs.inputs) {
        MacroKind kind;
        int k = 0;
        n = g.Find(exprNode);
        if (!MacroName(name, &kind, &k) || n->In(name)) continue;
        uint32_t m = FindOrphanMacroNode(g, *n, kind, k);
        if (!m) {
            const double x = n->x - kNodeColumnStep, y = n->y + 50.0 * row;  // a column left: no overlap
            const uint32_t owner = n->owner;
            const int lane = n->lane;
            m = PlaceMacroNodeK(g, kind, k, x, y);
            if (Node* placed = g.Find(m)) placed->owner = owner, placed->lane = lane;
        }
        row++;
        Node* e = g.Find(exprNode);
        InputSlot x = NewExprInput(name);
        x.link = {m, 0};
        // in the formula's order; inputs the formula does not name are kept as they were, after them
        std::vector<InputSlot> ins;
        for (const std::string& nm : fs.inputs) {
            if (nm == name) ins.push_back(x);
            else if (const InputSlot* have = e->In(nm)) ins.push_back(*have);
        }
        for (const InputSlot& have : e->inputs)
            if (std::find(fs.inputs.begin(), fs.inputs.end(), have.name) == fs.inputs.end()) ins.push_back(have);
        e->inputs = std::move(ins);
        changed = true;
    }
    return changed;
}

void WireAllExprMacros(Graph& g)
{
    std::vector<uint32_t> ids;
    for (const Node& n : g.nodes)
        if (n.type == "expr") ids.push_back(n.id);
    for (uint32_t id : ids) WireExprMacros(g, id);
    for (UserGroup& u : g.groups)
        if (u.body) {  // a body is shared: a copy of it
            auto b = std::make_shared<Graph>(*u.body);
            WireAllExprMacros(*b);
            u.body = b;
        }
}

// ---- macros ----

uint32_t PlaceMacroNode(Graph& g, bool isInt, int k, double x, double y)
{
    return PlaceMacroNodeK(g, ScalarMacroKind(isInt), k, x, y);
}

uint32_t PlaceMacroNodeK(Graph& g, MacroKind kind, int k, double x, double y)
{
    const MacroDef& def = MacroDefFor(kind);
    if (k < 0 || k >= def.count) return 0;
    const uint32_t id = AddNode(g, def.nodeType, x, y);
    g.Find(id)->setting = k + 1;
    return id;
}

}  // namespace dx5

namespace dx5 {

namespace {

// every name a formula reads (Name nodes), and the layer values it names (layer[k]; -2: any layer)
void NamesOf(const Expr& e, std::vector<std::string>* names, std::vector<int>* layers)
{
    if (e.kind == Expr::Name) names->push_back(e.text);
    if (layers && e.kind == Expr::Index && e.args.size() == 2 && e.args[0]->kind == Expr::Name && e.args[0]->text == "layer") {
        Value k;
        layers->push_back(EvalConst(*e.args[1], &k) ? (int)AsInt(k) : -2);
    }
    if (layers && e.kind == Expr::Call && (e.text == "layer_set" || e.text == "layer_range")) layers->push_back(-2);
    for (const auto& a : e.args) NamesOf(*a, names, layers);
    for (const auto& a : e.named) NamesOf(*a.second, names, layers);
}

void FormulaNames(const std::string& text, bool statement, std::vector<std::string>* names, std::vector<int>* layers)
{
    if (text.empty()) return;
    Diag d;
    if (statement) {
        Program p;
        if (ParseProgram(text + ";", &p, &d) && p.stmts.size() == 1 && p.stmts[0].value) NamesOf(*p.stmts[0].value, names, layers);
    } else {
        std::unique_ptr<Expr> e;
        if (ParseExpr(text, &e, &d)) NamesOf(*e, names, layers);
    }
}

// a Set Attributes' lines "@name = formula" (its text: design 03)
void SetLineNames(const Node& n, std::vector<std::string>* names, std::vector<int>* layers)
{
    const NodeDef* d = FindDef(n.type);
    if (!d || d->text != "sets") return;
    for (size_t at = 0; at < n.text.size();) {
        const size_t end = std::min(n.text.find('\n', at), n.text.size());
        const std::string line = n.text.substr(at, end - at);
        at = end + 1;
        const size_t eq = line.find(" = ");
        if (eq != std::string::npos) FormulaNames(line.substr(eq + 3), false, names, layers);
    }
}

// the Macro node of macro k+1 in the container (owner, lane), else a new one near (x, y)
uint32_t MacroNodeFor(Graph& g, MacroKind kind, int k, uint32_t owner, int lane, double x, double y)
{
    const char* type = MacroDefFor(kind).nodeType;
    for (const Node& n : g.nodes)
        if (n.type == type && n.setting == k + 1 && n.owner == owner && n.lane == lane) return n.id;
    const uint32_t m = PlaceMacroNodeK(g, kind, k, x - 160, y);
    if (Node* placed = g.Find(m)) placed->owner = owner, placed->lane = lane;
    return m;
}

}  // namespace

bool LinkMacro(Graph& g, uint32_t id, const std::string& input, bool isInt, int k)
{
    return LinkMacroK(g, id, input, ScalarMacroKind(isInt), k);
}

bool LinkMacroK(Graph& g, uint32_t id, const std::string& input, MacroKind kind, int k)
{
    const MacroDef& def = MacroDefFor(kind);
    if (k < 0 || k >= def.count) return false;
    Node* n = g.Find(id);
    if (!n) return false;
    const uint32_t owner = n->owner;
    const int lane = n->lane;
    const double x = n->x, y = n->y;
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {
        if (IsMacro3(kind)) return false;
        const uint32_t m = MacroNodeFor(g, kind, k, owner, lane, x, y);
        ResolvePart(g, id, input, &pr);  // the node list may have moved
        pr.slot->part[pr.axis] = {m, 0};
        pr.slot->link = {};
        pr.slot->expr.clear();
        TidyViewParts(g);
        return true;
    }
    if (!n->In(input)) return false;
    const InputDef* d = InputDefOf(g, *n, input);
    if (d && (!d->choices.empty() || d->type == Type::Geometry)) return false;
    if (!LinkRefusal(g, id, input, def.type).empty()) return false;
    const uint32_t m = MacroNodeFor(g, kind, k, owner, lane, x, y);
    InputSlot* s = g.Find(id)->In(input);
    s->link = {m, 0};
    s->expr.clear();
    for (Link& p : s->part) p = {};  // a whole wire takes the rows' off
    TidyViewParts(g);
    return true;
}

uint32_t UsedMacros(const Graph& g) { return UsedMacrosK(g, MacroKind::Float); }
uint32_t UsedIntMacros(const Graph& g) { return UsedMacrosK(g, MacroKind::Int); }

uint32_t UsedMacrosK(const Graph& g, MacroKind kind)
{
    const MacroDef& def = MacroDefFor(kind);
    uint32_t m = 0;
    auto read = [&](const std::vector<std::string>& names, const Node* skipInputsOf) {
        for (const std::string& s : names) {
            MacroKind readKind;
            int k = 0;
            if (MacroName(s, &readKind, &k) && readKind == kind && !(skipInputsOf && skipInputsOf->In(s))) m |= 1u << k;
        }
    };
    for (const Node& n : g.nodes) {
        if (n.type == "expr") {
            std::vector<std::string> names;
            FormulaNames(n.text, true, &names, nullptr);
            read(names, &n);  // a macro with an input of its own counts by that input's wire
        }
        {
            std::vector<std::string> names;
            SetLineNames(n, &names, nullptr);
            read(names, nullptr);
        }
        for (const InputSlot& s : n.inputs) {
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {
                const Node* f = l.from ? g.Find(l.from) : nullptr;
                if (f && f->type == def.nodeType && f->setting >= 1 && f->setting <= def.count) m |= 1u << (f->setting - 1);
            }
            if (!s.link.from && !s.expr.empty()) {
                std::vector<std::string> names;
                FormulaNames(s.expr, false, &names, nullptr);
                read(names, nullptr);
            }
        }
    }
    // the user's groups read them too (their rows must show in the Effect Controls)
    for (const UserGroup& u : g.groups)
        if (u.body) m |= UsedMacrosK(*u.body, kind);
    return m;
}

uint32_t MacroNodeBits(const Graph& g, bool isInt) { return MacroNodeBitsOf(g, ScalarMacroKind(isInt)); }

uint32_t MacroNodeBitsOf(const Graph& g, MacroKind kind)
{
    const MacroDef& def = MacroDefFor(kind);
    uint32_t mask = 0;
    for (const Node& n : g.nodes)
        if (n.type == def.nodeType && n.setting >= 1 && n.setting <= def.count) mask |= 1u << (n.setting - 1);
    return mask;
}

uint32_t UsedLayers(const Graph& g)
{
    const uint32_t all = (1u << kNumLayers) - 1;
    uint32_t m = 0;
    auto add = [&](const std::vector<int>& layers) {
        for (int k : layers) {
            if (k == -2) m = all;
            else if (k >= 0 && k < kNumLayers) m |= 1u << k;
        }
    };
    for (const Node& n : g.nodes) {
        // a Set Layer's value is a layer number (or a table of them), not a Layer node: every layer may be drawn
        if (n.type == "layer_set" || n.type == "set_layer") return all;
        if (n.type == "layer" && n.setting >= 0 && n.setting < kNumLayers) m |= 1u << n.setting;
        if (n.type == "layer_range") {
            const InputSlot* k = n.In("k");
            const InputSlot* c = n.In("count");
            if (!k || !c || k->link.from || c->link.from || !k->expr.empty() || !c->expr.empty()) return all;
            for (int64_t i = 0; i < AsInt(c->value); i++) add({(int)(AsInt(k->value) + i)});
        }
        std::vector<std::string> names;
        std::vector<int> layers;
        if (n.type == "expr") FormulaNames(n.text, true, &names, &layers);
        SetLineNames(n, &names, &layers);
        for (const InputSlot& s : n.inputs)
            if (!s.link.from) FormulaNames(s.expr, false, &names, &layers);
        add(layers);
    }
    for (const UserGroup& u : g.groups)
        if (u.body) m |= UsedLayers(*u.body);
    return m;
}

int FreeMacro(const Graph& g, bool isInt) { return FreeMacroK(g, ScalarMacroKind(isInt)); }

std::string ExposeRefusal(const Graph& g, MacroKind kind)
{
    return FreeMacroK(g, kind) < 0 ? "No free macro (clear the name of an unused macro to use it)" : "";
}

bool Expose(Graph& g, uint32_t id, const std::string& input, MacroWrite* write)
{
    if (PartRef pr; ResolvePart(g, id, input, &pr)) {  // one component
        if (pr.slot->part[pr.axis].from) return false;
        const bool isInt = pr.def->structural;
        const int k = FreeMacro(g, isInt);
        if (k < 0) return false;
        const double v = AsFloat(XYZComponent(pr.slot->value, pr.axis));
        const std::string label = InputLabel(*pr.def);
        const double lo = pr.def->softMin, hi = pr.def->softMax;
        if (!LinkMacro(g, id, input, isInt, k)) return false;
        MacroSetting& m = MacroSettings(g, ScalarMacroKind(isInt))[k];
        m.name = label + " " + char('X' + pr.axis);
        m.sliderMin = std::min(lo, v), m.sliderMax = std::max(hi, v);
        if (write) *write = {ScalarMacroKind(isInt), k, v};
        return true;
    }
    Node* n = g.Find(id);
    InputSlot* s = n ? n->In(input) : nullptr;
    const InputDef* d = n ? InputDefOf(g, *n, input) : nullptr;
    if (!s || !d || s->link.from || !s->expr.empty() || !d->choices.empty() || d->type == Type::Geometry ||
        d->type == Type::Bool || d->type == Type::Rotation || d->type == Type::Xform)
        return false;
    const InputDef def = *d;  // the table may move while nodes are added
    if (IsXYZ(def.type)) {
        if (HasAdapter(*s)) return false;
        const MacroKind kind = MacroKind::Float3;
        const int k = FreeMacroK(g, kind);
        Value value;
        if (k < 0 || !Convert(s->value, def.type, &value) || !LinkMacroK(g, id, input, kind, k)) return false;
        const Vec3 v = value.v;
        MacroSetting& m = MacroSettings(g, kind)[k];
        m.name = InputLabel(def);
        m.sliderMin = std::min({def.softMin, v.x, v.y, v.z});
        m.sliderMax = std::max({def.softMax, v.x, v.y, v.z});
        if (write) *write = {kind, k, 0, v};
        return true;
    }
    const bool isInt = def.type == Type::Int || def.structural;
    const int k = FreeMacro(g, isInt);
    if (k < 0) return false;
    const double v = AsFloat(s->value);
    if (!LinkMacro(g, id, input, isInt, k)) return false;
    MacroSetting& m = MacroSettings(g, ScalarMacroKind(isInt))[k];
    m.name = InputLabel(def);
    m.sliderMin = std::min(def.softMin, v), m.sliderMax = std::max(def.softMax, v);
    if (write) *write = {ScalarMacroKind(isInt), k, v};
    return true;
}

bool RenameMacro(Graph& g, bool isInt, int k, const std::string& name) { return RenameMacroK(g, ScalarMacroKind(isInt), k, name); }

bool RenameMacroK(Graph& g, MacroKind kind, int k, const std::string& name)
{
    if (k < 0 || k >= MacroDefFor(kind).count) return false;
    MacroSettings(g, kind)[k].name = name;
    return true;
}

bool SetMacroRange(Graph& g, bool isInt, int k, double lo, double hi) { return SetMacroRangeK(g, ScalarMacroKind(isInt), k, lo, hi); }

bool SetMacroRangeK(Graph& g, MacroKind kind, int k, double lo, double hi)
{
    if (k < 0 || k >= MacroDefFor(kind).count || !(lo < hi)) return false;
    MacroSetting& m = MacroSettings(g, kind)[k];
    m.sliderMin = lo, m.sliderMax = hi;
    return true;
}

std::vector<int> UnusedNamedMacros(const Graph& g, MacroKind kind)
{
    const uint32_t used = UsedMacrosK(g, kind) | MacroNodeBitsOf(g, kind);
    const MacroSetting* ms = MacroSettings(g, kind);
    std::vector<int> r;
    for (int k = 0; k < MacroDefFor(kind).count; k++)
        if (!(used >> k & 1) && !ms[k].name.empty()) r.push_back(k);
    return r;
}

uint32_t MacroColour(int macro)
{
    static const uint32_t palette[8] = {0xE0745A, 0xE3B341, 0x8DC255, 0x45BFB0, 0x5B9BE8, 0xA98BE8, 0xE57FB8, 0xB0B0B0};
    const int k = macro % 100;
    return palette[(std::max(1, k) - 1) % 8];
}

double MacroDefault(int k) { return k == 0 ? 5 : k == 1 || k == 2 ? 100 : 0; }
int64_t IntMacroDefault(int k) { return k == 0 ? 5 : 0; }
Vec3 Float3MacroDefault(int) { return {}; }

}  // namespace dx5

namespace dx5 {

namespace {

bool CanCopyNode(const Node& n) { return n.type != "output" && n.type != "param" && n.type != "group_output"; }

// the reroutes a link passes, from its last one back to its source
void ViaChainOf(const Graph& g, const Link& l, std::set<uint32_t>* out)
{
    for (uint32_t r = l.via; r && out->insert(r).second;) {
        const Reroute* x = g.FindReroute(r);
        r = x ? x->fromReroute : 0;
    }
}

}  // namespace

std::string CopyNodes(const Graph& g, const std::vector<uint32_t>& ids)
{
    std::set<uint32_t> picked(ids.begin(), ids.end());
    // a selected frame brings what it holds (its child frames too)
    std::set<uint32_t> frames;
    std::vector<uint32_t> pending = ids;
    for (size_t i = 0; i < pending.size(); ++i) {
        const Frame* frame = g.FindFrame(pending[i]);
        if (!frame || !frames.insert(frame->id).second) continue;
        for (uint32_t id : frame->nodes) picked.insert(id);
        for (const Frame& child : g.frames)
            if (child.parent == frame->id) pending.push_back(child.id);
    }
    // a container brings its inside
    for (bool grew = true; grew;) {
        grew = false;
        for (const Node& n : g.nodes)
            if (n.owner && picked.count(n.owner) && picked.insert(n.id).second) grew = true;
    }
    Graph clip;
    std::set<uint32_t> copied;
    std::set<std::string> types;
    for (const Node& n : g.nodes) {
        if (!picked.count(n.id) || !CanCopyNode(n)) continue;
        clip.nodes.push_back(n);
        copied.insert(n.id);
        types.insert(n.type);
    }
    if (clip.nodes.empty()) return {};
    // the user's groups they call (a pasted call needs the same group where it goes)
    for (const UserGroup& group : g.groups)
        if (types.count(group.name)) clip.groups.push_back(group);
    std::set<uint32_t> reroutes;
    for (Node& n : clip.nodes) {
        if (n.owner && !copied.count(n.owner)) n.owner = 0, n.lane = 0;
        for (uint32_t& r : n.results)
            if (!copied.count(r)) r = 0;
        for (InputSlot& in : n.inputs)
            for (Link* l : {&in.link, &in.part[0], &in.part[1], &in.part[2]}) {
                if (!copied.count(l->from)) *l = {};
                else ViaChainOf(g, *l, &reroutes);
            }
    }
    for (const Reroute& r : g.reroutes)
        if (reroutes.count(r.id)) clip.reroutes.push_back(r);
    for (const Frame& frame : g.frames) {
        if (!frames.count(frame.id)) continue;
        Frame f = frame;
        f.nodes.erase(std::remove_if(f.nodes.begin(), f.nodes.end(), [&](uint32_t id) { return !copied.count(id); }), f.nodes.end());
        f.reroutes.erase(std::remove_if(f.reroutes.begin(), f.reroutes.end(), [&](uint32_t id) { return !reroutes.count(id); }),
                         f.reroutes.end());
        if (!frames.count(f.parent)) f.parent = 0;
        clip.frames.push_back(f);
    }
    clip.nextId = g.nextId;
    return Serialize(clip);
}

namespace {
bool IsContainerType(const std::string& t) { return t == "map" || t == "iterate" || t == "merge"; }
bool Refuse(std::string* why, const char* text)
{
    if (why) *why = text;
    return false;
}
}  // namespace

bool SetLaneResult(Graph& g, uint32_t container, int lane, uint32_t node, std::string* why)
{
    if (why) why->clear();
    Node* c = g.Find(container);
    if (!c || !IsContainerType(c->type)) return Refuse(why, "not a Map, an Iterate or a Merge");
    if (lane < 0 || lane >= (int)c->results.size()) return Refuse(why, "no such lane");
    const Node* n = g.Find(node);
    if (!n || n->owner != container || n->lane != lane) return Refuse(why, "the result of a lane is a node in that lane");
    const auto outputs = OutputsOf(g, *n);
    if (outputs.empty() || OutputType(g, *n, 0) != Type::Geometry) return Refuse(why, "the result of a lane is geometry");
    c->results[(size_t)lane] = node;
    return true;
}

std::vector<uint32_t> PasteNodes(Graph& g, const std::string& text, double cx, double cy, std::string* why, uint32_t owner,
                                 int lane)
{
    if (why) why->clear();
    if (owner) {
        const Node* c = g.Find(owner);
        if (!c || !IsContainerType(c->type) || lane < 0 || lane >= (int)c->results.size()) {
            if (why) *why = "nodes are pasted into a Map, an Iterate or a Merge lane";
            return {};
        }
    } else {
        lane = 0;
    }
    Graph clip;
    if (text.empty() || !Parse(text, &clip, why)) return {};
    clip.nodes.erase(std::remove_if(clip.nodes.begin(), clip.nodes.end(), [](const Node& n) { return !CanCopyNode(n); }),
                     clip.nodes.end());
    if (clip.nodes.empty()) return {};
    for (const Node& n : clip.nodes)
        if (FindUserGroup(clip, n.type) && !FindUserGroup(g, n.type)) {
            if (why) *why = "group " + n.type + " is unavailable here";
            return {};
        }
    // centred at (cx, cy): the middle of the drawn body's nodes' box
    double minX = 0, maxX = 0, minY = 0, maxY = 0;
    bool any = false;
    for (const Node& n : clip.nodes) {
        if (n.owner) continue;
        if (!any) minX = maxX = n.x, minY = maxY = n.y, any = true;
        minX = std::min(minX, n.x), maxX = std::max(maxX, n.x);
        minY = std::min(minY, n.y), maxY = std::max(maxY, n.y);
    }
    const double dx = cx - (minX / 2 + maxX / 2), dy = cy - (minY / 2 + maxY / 2);
    if (!std::isfinite(dx) || !std::isfinite(dy)) {
        if (why) *why = "invalid paste position";
        return {};
    }
    std::map<uint32_t, uint32_t> newIds;
    std::vector<uint32_t> ids;
    auto fresh = [&](uint32_t old) {
        const uint32_t id = g.nextId++;
        newIds[old] = id;
        ids.push_back(id);
        return id;
    };
    for (const Node& n : clip.nodes) fresh(n.id);
    for (const Frame& f : clip.frames) fresh(f.id);
    for (const Reroute& r : clip.reroutes) fresh(r.id);
    auto remap = [&](uint32_t id) {
        const auto it = newIds.find(id);
        return it == newIds.end() ? 0u : it->second;
    };
    for (Node& n : clip.nodes) {
        n.id = remap(n.id);
        if (!n.owner) n.x += dx, n.y += dy;
        n.owner = remap(n.owner);
        // the pasted top nodes go where they are pasted; an Expression stays in the drawn body (AddNodeAt: review I1)
        if (!n.owner && n.type != "expr") n.owner = owner, n.lane = lane;
        for (uint32_t& r : n.results) r = remap(r);
        for (InputSlot& in : n.inputs)
            for (Link* l : {&in.link, &in.part[0], &in.part[1], &in.part[2]}) {
                const uint32_t from = remap(l->from);
                *l = from ? Link{from, l->output, remap(l->via)} : Link{};
            }
        g.nodes.push_back(std::move(n));
    }
    for (Frame& f : clip.frames) {
        f.id = remap(f.id);
        f.parent = remap(f.parent);
        for (uint32_t& id : f.nodes) id = remap(id);
        for (uint32_t& id : f.reroutes) id = remap(id);
        g.frames.push_back(std::move(f));
    }
    for (Reroute& r : clip.reroutes) {
        r.id = remap(r.id);
        r.x += dx, r.y += dy;
        r.fromNode = remap(r.fromNode);
        r.fromReroute = remap(r.fromReroute);
        r.toNode = remap(r.toNode);
        g.reroutes.push_back(std::move(r));
    }
    TidyViewParts(g);
    return ids;
}

}  // namespace dx5

namespace dx5 {

bool ApplyCode(Graph& g, const std::string& code, std::vector<Diag>* errors, std::vector<Diag>* notes)
{
    Graph out;
    if (!CodeToGraph(code, g, &out, errors, notes)) return false;
    WireAllExprMacros(out);
    out.revision = g.revision;
    g = std::move(out);
    return true;
}

namespace {

Preset FromCode(const char* code)
{
    Preset p;
    std::vector<Diag> e, n;
    CodeToGraph(code, Graph(), &p.graph, &e, &n);
    WireAllExprMacros(p.graph);
    return p;
}

}  // namespace

Preset DefaultPreset()
{
    // each copy's size by Macro 3 in percent: a Set Attributes, not the Scale unit (it widens the positions too, and a
    // preset is not nested in a map: design 08)
    // the macros as named values: nodes the node view shows, kept when the code is applied again (the user, 12/18)
    Preset p = FromCode("count = i1;\nspacing = m2;\ncopy_scale = m3;\n\n"
                        "grid(count_x: count, count_y: count, spacing_x: spacing, spacing_y: spacing)\n"
                        "  |> @{ @scale = @scale * (copy_scale / 100) };\n");
    p.graph.intMacros[0] = {"Count", 1, 50};
    p.graph.macros[1] = {"Spacing", 0, 400};
    p.graph.macros[2] = {"Scale", 0, 200};
    p.macros = {{MacroKind::Int, 0, (double)IntMacroDefault(0)}, {MacroKind::Float, 1, MacroDefault(1)},
                {MacroKind::Float, 2, MacroDefault(2)}};
    return p;
}

Preset CirclePreset()
{
    Preset p = FromCode("count = i1;\nradius = m2;\ncopy_scale = m3;\n\n"
                        "circle(count: count, radius: radius)\n  |> @{ @scale = @scale * (copy_scale / 100) };\n");
    p.graph.intMacros[0] = {"Count", 1, 100};
    p.graph.macros[1] = {"Radius", 0, 1000};
    p.graph.macros[2] = {"Scale", 0, 200};
    p.macros = {{MacroKind::Int, 0, 12}, {MacroKind::Float, 1, 300}, {MacroKind::Float, 2, 100}};
    return p;
}

const std::vector<PresetInfo>& Presets()
{
    static const std::vector<PresetInfo> list = {{"Grid", DefaultPreset}, {"Circle", CirclePreset}};
    return list;
}

namespace {

bool ScriptNum(const std::string& s, double* v)
{
    char* end = nullptr;
    *v = std::strtod(s.c_str(), &end);
    return !s.empty() && end == s.c_str() + s.size() && std::isfinite(*v);
}

}  // namespace

uint32_t ScriptNodeRef(const Graph& g, const std::string& ref, std::string* why)
{
    double v = 0;
    if (ScriptNum(ref, &v) && v >= 1 && g.Find((uint32_t)v)) return (uint32_t)v;
    uint32_t found = 0;
    int count = 0;
    for (const Node& n : g.nodes)
        if (n.type == ref) found = n.id, count++;
    if (count == 1) return found;
    if (why) *why = count > 1 ? "ambiguous: " + std::to_string(count) + " nodes of type " + ref : "no node " + ref;
    return 0;
}

bool RunScript(Graph& g, const std::string& script, std::vector<MacroWrite>* writes, std::string* error)
{
    std::map<std::string, uint32_t> alias;
    size_t pos = 0;
    int lineNo = 0;
    std::string code;
    bool inCode = false;
    while (pos < script.size()) {
        size_t e = script.find('\n', pos);
        if (e == std::string::npos) e = script.size();
        std::string line = script.substr(pos, e - pos);
        pos = e + 1;
        lineNo++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto fail = [&](const std::string& why) {
            if (error) *error = "script line " + std::to_string(lineNo) + ": " + why + " (" + line + ")";
            return false;
        };
        if (inCode) {
            if (line == "end") {
                std::vector<Diag> errs, notes;
                inCode = false;
                if (!ApplyCode(g, code, &errs, &notes))
                    return fail("code: line " + std::to_string(errs.empty() ? 0 : errs[0].pos.line) + ": " +
                                (errs.empty() ? "?" : errs[0].msg));
                code.clear();
            } else {
                code += line + "\n";
            }
            continue;
        }
        if (const size_t hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        std::vector<std::string> t;
        for (size_t i = 0; i < line.size();) {
            while (i < line.size() && line[i] == ' ') i++;
            if (i >= line.size()) break;
            size_t j = i;
            while (j < line.size() && line[j] != ' ') j++;
            t.push_back(line.substr(i, j - i));
            i = j;
        }
        if (t.empty()) continue;
        auto node = [&](const std::string& s, uint32_t* id) {
            if (auto it = alias.find(s); it != alias.end()) return *id = it->second, g.Find(*id) != nullptr;
            return (*id = ScriptNodeRef(g, s)) != 0;
        };
        auto tail = [&](size_t from) {
            std::string s;
            for (size_t i = from; i < t.size(); i++) s += (i > from ? " " : "") + t[i];
            return s;
        };
        const std::string& c = t[0];
        uint32_t a = 0, b = 0;
        double x = 0, y = 0;
        MacroKind kind;
        int k = 0;
        std::string why;
        if (c == "code") {
            inCode = true;
        } else if (c == "clear") {
            const uint32_t rev = g.revision;
            g = Graph();
            g.revision = rev;
        } else if (c == "preset" && t.size() >= 2) {
            bool found = false;
            for (const PresetInfo& pi : Presets())
                if (t[1] == pi.name) {
                    const uint32_t rev = g.revision;
                    Preset p = pi.make();
                    g = p.graph;
                    g.revision = rev;
                    if (writes) writes->insert(writes->end(), p.macros.begin(), p.macros.end());
                    found = true;
                }
            if (!found) return fail("no such preset");
        } else if (c == "add" && t.size() >= 4) {
            if (!ScriptNum(t[2], &x) || !ScriptNum(t[3], &y)) return fail("bad add");
            const uint32_t id = AddNodeAt(g, t[1], x, y);
            if (!id) return fail("cannot add");
            if (t.size() >= 6 && t[4] == "as") alias[t[5]] = id;
        } else if (c == "remove" && t.size() >= 2) {
            if (!node(t[1], &a) || !RemoveNode(g, a)) return fail("bad remove");
        } else if (c == "move" && t.size() >= 4) {
            if (!node(t[1], &a) || !ScriptNum(t[2], &x) || !ScriptNum(t[3], &y) || !MoveNode(g, a, x, y)) return fail("bad move");
        } else if (c == "wire" && t.size() >= 3) {
            if (!node(t[1], &a) || !node(t[2], &b)) return fail("bad wire");
            if (!Connect(g, a, 0, b, "geometry", &why)) return fail("cannot wire: " + why);
        } else if (c == "unwire" && t.size() >= 2) {
            if (!node(t[1], &a)) return fail("bad unwire");
            Disconnect(g, a, "geometry");
        } else if (c == "set" && t.size() >= 4) {
            if (!node(t[1], &a) || !ScriptNum(t[3], &x) || !SetConst(g, a, t[2], x)) return fail("bad set");
        } else if (c == "op" && t.size() >= 3) {
            if (!node(t[1], &a) || !SetMathOp(g, a, t[2], &why)) return fail("bad op: " + why);
        } else if (c == "formula" && t.size() >= 3) {
            if (!node(t[1], &a) || !SetFormula(g, a, tail(2), &why)) return fail("bad formula: " + why);
        } else if (c == "copygroup" && t.size() >= 2) {  // "Copy for Myself" (a built-in group's call)
            if (!node(t[1], &a) || !CopyGroupForSelf(g, a, nullptr)) return fail("bad copygroup");
        } else if (c == "connectexpr" && t.size() >= 3) {
            if (!node(t[1], &a) || !ConnectExpression(g, a, t[2])) return fail("bad connectexpr");
        } else if (c == "expr" && t.size() >= 4) {
            if (!node(t[1], &a) || !SetConstText(g, a, t[2], tail(3), &why)) return fail("bad expr: " + why);
        } else if (c == "link" && t.size() >= 4) {
            if (!node(t[1], &a) || !MacroName(t[3], &kind, &k) || !LinkMacroK(g, a, t[2], kind, k)) return fail("bad link");
        } else if (c == "unlink" && t.size() >= 3) {
            if (!node(t[1], &a) || !Disconnect(g, a, t[2])) return fail("bad unlink");
        } else if (c == "expose" && t.size() >= 3) {
            MacroWrite w;
            if (!node(t[1], &a) || !Expose(g, a, t[2], &w)) return fail("cannot expose");
            if (writes) writes->push_back(w);
        } else if (c == "name" && t.size() >= 2) {
            if (!MacroName(t[1], &kind, &k) || !RenameMacroK(g, kind, k, tail(2))) return fail("bad name");
        } else if (c == "range" && t.size() >= 4) {
            if (!MacroName(t[1], &kind, &k) || !ScriptNum(t[2], &x) || !ScriptNum(t[3], &y) || !SetMacroRangeK(g, kind, k, x, y))
                return fail("bad range");
        } else if (c == "value" && t.size() >= 3) {
            if (!MacroName(t[1], &kind, &k) || !ScriptNum(t[2], &x)) return fail("bad value");
            MacroWrite w{kind, k};
            if (IsMacro3(kind)) {
                double z = 0;
                if (t.size() != 5 || !ScriptNum(t[3], &y) || !ScriptNum(t[4], &z)) return fail("bad value: expected X Y Z");
                w.value3 = {x, y, z};
            } else {
                w.value = x;
            }
            if (writes) writes->push_back(w);
        } else {
            return fail("unknown command");
        }
    }
    if (inCode) {
        if (error) *error = "code without end";
        return false;
    }
    return true;
}

// ---- Set Attributes' rows (D56) ----

namespace {

Node* SetAttrNode(Graph& g, uint32_t node) { Node* n = g.Find(node); return n && n->type == "set_attr" ? n : nullptr; }

// a name a row can write (03): not the numbers, pick, the parent's or world values but world.position
bool WritableAttr(const std::string& a)
{
    if (a.empty() || !(std::isalpha((unsigned char)a[0]) || a[0] == '_')) return false;
    for (char c : a)
        if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.')) return false;
    if (a == "index" || a == "id" || a == "count" || a == "pick" || a == "iteration" || a == "L") return false;
    if (a.rfind("index.", 0) == 0 || a.rfind("count.", 0) == 0 || a.rfind("parent.", 0) == 0) return false;
    if (a.rfind("world.", 0) == 0 && a != "world.position") return false;
    return true;
}

}  // namespace

std::vector<std::string> AttrRowChoices(const Graph&, uint32_t)
{
    std::vector<std::string> out = {"x", "y", "z"};
    for (const BuiltinAttr& b : BuiltinAttrs()) out.push_back(b.name);
    out.push_back("world.position");
    out.push_back("conv");
    return out;
}

bool AddAttrRow(Graph& g, uint32_t node, std::string* why)
{
    Node* n = SetAttrNode(g, node);
    if (!n) return Refuse(why, "not a Set Attributes");
    for (const std::string& a : AttrRowChoices(g, node)) {
        if (n->In("@" + a)) continue;
        InputSlot row;
        row.name = "@" + a;
        if (const InputDef* d = InputDefOf(g, *n, row.name)) row.value = d->dflt;
        n->inputs.push_back(std::move(row));
        return true;
    }
    return Refuse(why, "every attribute has a row");
}

bool RemoveAttrRow(Graph& g, uint32_t node, const std::string& input)
{
    Node* n = SetAttrNode(g, node);
    if (!n || !IsAttrRow(input)) return false;
    for (auto it = n->inputs.begin(); it != n->inputs.end(); ++it)
        if (it->name == input) {
            n->inputs.erase(it);
            TidyViewParts(g);
            return true;
        }
    return false;
}

bool SetAttrRowOn(Graph& g, uint32_t node, const std::string& input, bool on, std::string* why)
{
    Node* n = SetAttrNode(g, node);
    InputSlot* s = n && IsAttrRow(input) ? n->In(input) : nullptr;
    if (!s) return Refuse(why, "no such row");
    s->off = !on;
    return true;
}

bool SetAttrRowName(Graph& g, uint32_t node, const std::string& input, const std::string& attr, std::string* why)
{
    Node* n = SetAttrNode(g, node);
    InputSlot* s = n && IsAttrRow(input) ? n->In(input) : nullptr;
    if (!s) return Refuse(why, "no such row");
    if (!WritableAttr(attr)) return Refuse(why, ("@" + attr + " cannot be written").c_str());
    const std::string name = "@" + attr;
    if (name == input) return true;
    if (n->In(name)) return Refuse(why, ("another row writes @" + attr).c_str());
    const InputDef* was = InputDefOf(g, *n, input);
    const InputDef* now = InputDefOf(g, *n, name);
    Graph trial = g;
    InputSlot& r = *trial.Find(node)->In(input);
    r.name = name;
    const bool sameType = was && now && was->type == now->type;
    if (!sameType && now) {
        if (!IsXYZ(now->type))
            for (Link& p : r.part) p = {};
        if (r.link.from) {
            const Link keep = r.link;
            r.link = {};
            if (CanConnect(trial, keep.from, keep.output, node, name)) r.link = keep;  // still fits
        }
    }
    // a constant stays (the user, 12/21), through the implicit conversion when the type changes (a number to
    // all three of a vector); with none (a vector to a number) the new attribute's default. After the parts
    // above: a vector whose part wires were dropped is a constant now too
    if (now && !r.link.from && r.expr.empty() && !HasAdapter(r)) {
        Value kept;
        r.value = Convert(r.value, now->type, &kept) ? kept : now->dflt;
    }
    TidyViewParts(trial);
    g = std::move(trial);
    return true;
}

}  // namespace dx5
