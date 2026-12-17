// DupliX 2 (design 05 "Expression ノード"; plan F3b): an Expression node expanded into nodes, nodes collapsed into
// one, an Expression opened and closed. From src/dxg5/dx5_edit.cpp (ExpandExpression, CollapseToExpression) and
// src/dxg5/dx5_edit_groups.cpp (OpenExpression, CloseExpression).
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"

namespace dx5 {

namespace {

std::string StatementName(const Node& n) { return n.type == "expr" ? n.text.substr(0, n.text.find(' ')) : std::string(); }

const Node* StatementNamed(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (StatementName(n) == name) return &n;
    return nullptr;
}

void NamesOf(const Expr& e, std::set<std::string>* names)
{
    if (e.kind == Expr::Name) names->insert(e.text);
    for (const auto& a : e.args) NamesOf(*a, names);
    for (const auto& a : e.named) NamesOf(*a.second, names);
    for (const auto& a : e.sets) NamesOf(*a.second, names);
}

bool ParseFormula(const std::string& text, std::unique_ptr<Expr>* e)
{
    Diag d;
    return ParseExpr(text, e, &d);
}

// a node's Set Attributes lines' formulas, and (for an Expression) its own formula
std::vector<std::string> OtherFormulas(const Node& n)
{
    std::vector<std::string> out;
    const NodeDef* def = FindDef(n.type);
    if (def && def->text == "sets")
        for (size_t at = 0; at < n.text.size();) {
            const size_t end = std::min(n.text.find('\n', at), n.text.size());
            const std::string line = n.text.substr(at, end - at);
            at = end + 1;
            if (const size_t eq = line.find(" = "); eq != std::string::npos) out.push_back(line.substr(eq + 3));
        }
    if (n.type == "expr")
        if (const size_t eq = n.text.find(" = "); eq != std::string::npos) out.push_back(n.text.substr(eq + 3));
    return out;
}

// Who reads statement `name`: inputs whose formula is just the name (or name.out), with the output they read. False
// when it is read any other way (inside a formula, a Set Attributes line, another Expression).
struct NameUse {
    uint32_t node;
    std::string input;
    int output;
};
bool NameUses(const Graph& g, const Node& statement, std::vector<NameUse>* uses)
{
    const std::string name = StatementName(statement);
    const std::vector<OutputDef> outs = OutputsOf(g, statement);
    for (const Node& n : g.nodes) {
        if (n.id == statement.id) continue;
        for (const InputSlot& s : n.inputs) {
            if (s.link.from || s.expr.empty()) continue;
            std::unique_ptr<Expr> e;
            if (!ParseFormula(s.expr, &e)) continue;
            std::set<std::string> names;
            NamesOf(*e, &names);
            if (!names.count(name)) continue;
            if (n.type == "expr" && n.In(name)) continue;  // its own input of that name
            if (e->kind == Expr::Name && outs.size() == 1) {
                uses->push_back({n.id, s.name, 0});
                continue;
            }
            if (e->kind == Expr::Member && e->args[0]->kind == Expr::Name && e->args[0]->text == name) {
                int k = -1;
                for (int i = 0; i < (int)outs.size(); i++)
                    if (outs[i].name == e->text) k = i;
                if (k >= 0) {
                    uses->push_back({n.id, s.name, k});
                    continue;
                }
            }
            return false;
        }
        for (const std::string& f : OtherFormulas(n)) {
            std::unique_ptr<Expr> e;
            std::set<std::string> names;
            if (ParseFormula(f, &e)) NamesOf(*e, &names);
            if (names.count(name) && !(n.type == "expr" && n.In(name))) return false;
        }
    }
    return true;
}

// a value a formula's part gives: a constant, or a node's output
struct Piece {
    bool constant = false;
    Value v;
    Link link;
};

// Builds the nodes of formula trees into g, in (view, lane), left of (x, y). `ex` is the Expression whose inputs and
// whose own name are read (nullptr: none). False for a part nodes cannot say.
class NodeBuilder {
public:
    NodeBuilder(Graph& g, const Node* ex, uint32_t view, int lane, double x, double y)
        : g_(g), ex_(ex ? *ex : Node()), hasEx_(ex != nullptr), view_(view), lane_(lane), x_(x), y_(y) {}

    // names read from a node of the graph being built (an opened Expression's Group Inputs), before anything else
    std::map<std::string, Link> named;

    bool Build(const Expr& x, int depth, Piece* out)
    {
        switch (x.kind) {
        case Expr::Num: out->constant = true; return EvalConst(x, &out->v);
        case Expr::Name: return Name(x.text, depth, out);
        case Expr::Attr: return Attribute(x.text, depth, out);
        case Expr::Member: return Member(x, depth, out);
        case Expr::Unary: return Op(x.text == "-" ? "neg" : "not", x, depth, out);
        case Expr::Binary: {
            static const std::map<std::string, std::string> ops = {
                {"+", "add"}, {"-", "sub"}, {"*", "mul"}, {"/", "div"}, {"%", "mod"}, {"**", "pow"}, {"==", "eq"},
                {"!=", "ne"}, {"<", "lt"},  {"<=", "le"}, {">", "gt"},  {">=", "ge"}, {"&&", "and"}, {"||", "or"}};
            auto it = ops.find(x.text);
            return it != ops.end() && Op(it->second, x, depth, out);
        }
        case Expr::Cond: return Op("switch", x, depth, out);
        case Expr::Call: return Call(x, depth, out);
        default: return false;
        }
    }

private:
    uint32_t Add(const std::string& type, int depth)
    {
        const uint32_t id = AddNode(g_, type, x_ - kNodeColumnStep * (depth + 1), y_ + 60.0 * row_++, view_, lane_);
        return g_.Find(id) ? id : 0;
    }

    void SetIn(uint32_t id, const std::string& input, const Piece& p)
    {
        InputSlot* s = g_.Find(id)->In(input);
        if (!s) return;
        if (p.constant) {
            const InputDef* d = InputDefOf(g_, *g_.Find(id), input);
            Value c;
            s->value = d && d->type != Type::Any && Convert(p.v, d->type, &c) ? c : p.v;
        } else {
            s->link = p.link;
        }
    }

    bool Name(const std::string& n, int depth, Piece* out)
    {
        if (n == "true" || n == "false") {
            out->constant = true, out->v = Value::B(n == "true");
            return true;
        }
        if (auto it = named.find(n); it != named.end()) {
            out->link = it->second;
            return true;
        }
        if (hasEx_)
            if (const InputSlot* s = ex_.In(n)) {
                if (s->link.from) out->link = s->link;
                else if (!s->expr.empty()) return false;  // a formula in the Expression's input
                else out->constant = true, out->v = s->value;
                return true;
            }
        MacroKind kind;
        int k = 0;
        if (MacroName(n, &kind, &k)) {
            const char* type = MacroDefFor(kind).nodeType;
            for (const Node& m : g_.nodes)
                if (m.type == type && m.setting == k + 1 && m.owner == view_ && m.lane == lane_) {
                    out->link = {m.id, 0};
                    return true;
                }
            const uint32_t m = PlaceMacroNodeK(g_, kind, k, x_ - kNodeColumnStep * (depth + 1), y_ + 60.0 * row_++);
            if (Node* placed = g_.Find(m)) placed->owner = view_, placed->lane = lane_;
            out->link = {m, 0};
            return m != 0;
        }
        if (n == "time" || n == "random_seed" || n == "origin") {
            out->link = {Add(n, depth), 0};
            return out->link.from != 0;
        }
        if (const Node* st = StatementNamed(g_, n); st && (!hasEx_ || st->id != ex_.id)) {
            out->link = {st->id, 0};
            return true;
        }
        return false;
    }

    bool Attribute(const std::string& path, int depth, Piece* out)
    {
        const uint32_t id = Add("attr", depth);
        if (!id) return false;
        g_.Find(id)->text = path;
        out->link = {id, 0};
        return true;
    }

    bool Member(const Expr& x, int depth, Piece* out)
    {
        const Expr& base = *x.args[0];
        // an attribute's path (@world.position): the Attribute reads it all, but a last .x .y .z is a component
        std::string path;
        for (const Expr* b = &x; b; b = b->kind == Expr::Member ? b->args[0].get() : nullptr) {
            if (b->kind == Expr::Attr) {
                path = b->text + path;
                break;
            }
            if (b->kind != Expr::Member) {
                path.clear();
                break;
            }
            path = "." + b->text + path;
        }
        const bool component = x.text == "x" || x.text == "y" || x.text == "z";
        if (!path.empty() && !component) return Attribute(path, depth, out);
        // another statement's output read from an opened Expression's Group Input (p.scale: final review I4)
        if (base.kind == Expr::Name)
            if (auto it = named.find(base.text + "." + x.text); it != named.end()) {
                out->link = it->second;
                return true;
            }
        // a statement's output (p.y)
        if (base.kind == Expr::Name)
            if (const Node* st = StatementNamed(g_, base.text); st && !(hasEx_ && ex_.In(base.text))) {
                const std::vector<OutputDef> outs = OutputsOf(g_, *st);
                for (int k = 0; k < (int)outs.size(); k++)
                    if (outs[k].name == x.text && outs.size() > 1) {
                        out->link = {st->id, k};
                        return true;
                    }
            }
        if (!component) return false;
        Piece v;
        if (!Build(base, depth + 1, &v)) return false;
        const uint32_t id = Add("separate_xyz", depth);
        if (!id) return false;
        SetIn(id, "vector", v);
        out->link = {id, x.text[0] - 'x'};
        return true;
    }

    bool Op(const std::string& op, const Expr& x, int depth, Piece* out)
    {
        const MathOpDef* m = FindMathOpByCodeName("math_" + op);
        if (!m || m->arity != (int)x.args.size()) return false;
        const uint32_t id = Add(m->CodeName(), depth);
        if (!id) return false;
        static const char* names[3] = {"a", "b", "c"};
        for (size_t k = 0; k < x.args.size(); k++) {
            Piece a;
            if (!Build(*x.args[k], depth + 1, &a)) return false;
            SetIn(id, names[k], a);
        }
        out->link = {id, 0};
        return true;
    }

    bool Call(const Expr& x, int depth, Piece* out)
    {
        if (x.text == "vec" && x.args.size() == 3 && x.named.empty()) {
            const uint32_t id = Add("combine_xyz", depth);
            if (!id) return false;
            static const char* xyz[3] = {"x", "y", "z"};
            for (int k = 0; k < 3; k++) {
                Piece a;
                if (!Build(*x.args[k], depth + 1, &a)) return false;
                SetIn(id, xyz[k], a);
            }
            out->link = {id, 0};
            return true;
        }
        if ((x.text == "sep_x" || x.text == "sep_y" || x.text == "sep_z") && x.args.size() == 1) {
            Piece a;
            if (!Build(*x.args[0], depth + 1, &a)) return false;
            const uint32_t id = Add("separate_xyz", depth);
            if (!id) return false;
            SetIn(id, "vector", a);
            out->link = {id, x.text[4] - 'x'};
            return true;
        }
        if (x.text == "random" && x.args.empty()) {
            const uint32_t id = Add("random", depth);
            if (!id) return false;
            for (const auto& a : x.named) {
                Value v;
                if (a.first != "seed" || !EvalConst(*a.second, &v)) return false;
                SetIn(id, "seed", {true, v, {}});
            }
            out->link = {id, 0};
            return true;
        }
        if (!x.named.empty()) return false;
        return Op(x.text, x, depth, out);
    }

    Graph& g_;
    Node ex_;
    bool hasEx_;
    uint32_t view_;
    int lane_;
    double x_, y_;
    int row_ = 0;
};

// the Expression's output formulas (one per output)
bool OutputFormulas(const Node& ex, std::vector<std::unique_ptr<Expr>>* outs)
{
    Program p;
    Diag d;
    if (!ParseProgram(ex.text + ";", &p, &d) || p.stmts.size() != 1 || !p.stmts[0].value) return false;
    Expr& v = *p.stmts[0].value;
    if (v.kind == Expr::Tuple)
        for (auto& part : v.named) outs->push_back(std::move(part.second));
    else
        outs->push_back(std::move(p.stmts[0].value));
    return true;
}

// a constant as a formula
std::string ConstFormula(const Value& v)
{
    switch (v.type) {
    case Type::Int: return std::to_string(v.i);
    case Type::Bool: return v.i ? "true" : "false";
    case Type::Vector: return "vec(" + Num(v.v.x) + ", " + Num(v.v.y) + ", " + Num(v.v.z) + ")";
    default: return Num(AsFloat(v));
    }
}

bool FormulaNode(const std::string& t)
{
    MacroKind kind;
    return (IsMathFamily(t) && t != "xform") || t == "combine_xyz" || t == "separate_xyz" || t == "attr" || t == "random" ||
           t == "time" || t == "random_seed" || t == "origin" || t == "expr" || t == "param" || MacroKindOfNode(t, &kind);
}

// The formula of a set of nodes' output: the nodes in `inside` are written out, a wire from any other node goes through
// `outside` (its name in the formula; "" refuses).
class FormulaWriter {
public:
    FormulaWriter(const Graph& g, const std::set<uint32_t>& inside, std::function<std::string(const Link&)> outside)
        : g_(g), inside_(inside), outside_(std::move(outside)) {}

    bool ok = true;

    std::string Output(const Node& n, int output)
    {
        const std::string& t = n.type;
        MacroKind kind;
        if (MacroKindOfNode(t, &kind)) return MacroCodeName(kind, std::max(0, n.setting - 1));
        if (t == "attr") return "@" + n.text;
        if (t == "param") return n.text;
        if (t == "time" || t == "random_seed" || t == "origin") return t;
        if (t == "random") {
            const InputSlot* s = n.In("seed");
            if (s && s->link.from) return Fail();
            if (s && !s->expr.empty()) return Fail();  // a Seed's formula (final review I2)
            const int64_t seed = s ? AsInt(s->value) : 0;
            return seed ? "random(seed: " + std::to_string(seed) + ")" : "random()";
        }
        if (t == "combine_xyz") return "vec(" + Slot(n, "x") + ", " + Slot(n, "y") + ", " + Slot(n, "z") + ")";
        if (t == "separate_xyz") return "(" + Slot(n, "vector") + ")." + char('x' + std::clamp(output, 0, 2));
        if (t == "expr") {
            std::vector<std::unique_ptr<Expr>> outs;
            if (!OutputFormulas(n, &outs) || output < 0 || output >= (int)outs.size()) return Fail();
            std::map<std::string, std::string> to;
            for (const InputSlot& s : n.inputs) to[s.name] = Slot(n, s.name);
            std::function<void(std::unique_ptr<Expr>&)> walk = [&](std::unique_ptr<Expr>& x) {
                if (x->kind == Expr::Name)
                    if (auto it = to.find(x->text); it != to.end()) {
                        std::unique_ptr<Expr> r;
                        if (ParseFormula(it->second, &r)) x = std::move(r);
                        else ok = false;
                        return;
                    }
                for (auto& a : x->args) walk(a);
                for (auto& a : x->named) walk(a.second);
            };
            walk(outs[output]);
            return "(" + PrintExpr(*outs[output]) + ")";
        }
        const MathOpDef* m = MathOpOf(n);
        if (!m) return Fail();
        static const std::map<std::string, std::string> ops = {
            {"add", "+"}, {"sub", "-"}, {"mul", "*"}, {"div", "/"}, {"mod", "%"}, {"pow", "**"}, {"eq", "=="},
            {"ne", "!="}, {"lt", "<"},  {"le", "<="}, {"gt", ">"},  {"ge", ">="}, {"and", "&&"}, {"or", "||"}};
        static const char* names[3] = {"a", "b", "c"};
        std::vector<std::string> a;
        for (int k = 0; k < m->arity && k < 3; k++) a.push_back(Slot(n, names[k]));
        const std::string op = m->family == "vmath" && m->op == "scale" ? "mul" : m->op;
        if (auto it = ops.find(op); it != ops.end() && a.size() == 2) return "(" + a[0] + " " + it->second + " " + a[1] + ")";
        if (op == "neg" && a.size() == 1) return "(-" + a[0] + ")";
        if (op == "not" && a.size() == 1) return "(!" + a[0] + ")";
        if (op == "switch" && a.size() == 3) return "(" + a[0] + " ? " + a[1] + " : " + a[2] + ")";
        std::string s = op + "(";
        for (size_t k = 0; k < a.size(); k++) s += (k ? ", " : "") + a[k];
        return s + ")";
    }

    std::string Slot(const Node& n, const std::string& input)
    {
        const InputSlot* s = n.In(input);
        if (!s) return Fail();
        if (HasAdapter(*s)) return Fail();
        if (!s->link.from) {
            if (!s->expr.empty()) return "(" + s->expr + ")";
            // a negative number keeps its brackets (-2 ** i is -(2 ** i): final review I1)
            const std::string c = ConstFormula(s->value);
            return !c.empty() && c[0] == '-' ? "(" + c + ")" : c;
        }
        const Node* f = g_.Find(s->link.from);
        if (!f) return Fail();
        if (inside_.count(f->id)) return Output(*f, s->link.output);
        const std::string name = outside_(s->link);
        return name.empty() ? Fail() : name;
    }

private:
    std::string Fail()
    {
        ok = false;
        return "0";
    }

    const Graph& g_;
    const std::set<uint32_t>& inside_;
    std::function<std::string(const Link&)> outside_;
};

// the name a formula reads a wire's source by ("" when it has none)
std::string SourceName(const Graph& g, const Link& l)
{
    const Node* n = g.Find(l.from);
    if (!n) return "";
    const std::string& t = n->type;
    if (t == "expr") {
        const std::vector<OutputDef> outs = OutputsOf(g, *n);
        const std::string name = StatementName(*n);
        if (outs.size() > 1) return l.output >= 0 && l.output < (int)outs.size() ? name + "." + outs[l.output].name : "";
        return name;
    }
    if (t == "attr") return "@" + n->text;
    if (t == "time" || t == "random_seed" || t == "origin") return t;
    MacroKind kind;
    if (MacroKindOfNode(t, &kind) && n->setting >= 1) return MacroCodeName(kind, n->setting - 1);
    return "";
}

bool NameFree(const Graph& g, const std::string& n)
{
    return !IsReservedName(n) && !FindUserGroup(g, n) && !StatementNamed(g, n) && n != "seed" && n != "geometry";
}

}  // namespace

bool CollapseToExpression(Graph& g, const std::vector<uint32_t>& nodes)
{
    std::set<uint32_t> S(nodes.begin(), nodes.end());
    if (S.empty()) return false;
    for (uint32_t id : S) {
        const Node* n = g.Find(id);
        if (!n || !FormulaNode(n->type) || n->type == "param") return false;
        if (n->type == "expr") {
            std::vector<NameUse> uses;
            if (!NameUses(g, *n, &uses) || !uses.empty()) return false;  // read by name: the name would go
        }
    }
    // the outputs used outside, in order (one output of the formula each), and who uses them
    struct Use {
        uint32_t node;
        std::string input;
        int axis, exit;
    };
    std::vector<std::pair<uint32_t, int>> exits;
    std::vector<std::string> exitNames;
    std::vector<Use> uses;
    double x = 0, y = 0;
    for (const Node& n : g.nodes) {
        if (S.count(n.id)) continue;
        for (const InputSlot& s : n.inputs)
            for (int axis = -1; axis < 3; axis++) {
                const Link& l = axis < 0 ? s.link : s.part[axis];
                if (!l.from || !S.count(l.from)) continue;
                const Node* f = g.Find(l.from);
                if (l.output != 0 && f->type != "separate_xyz" && f->type != "expr") return false;
                const auto source = std::make_pair(l.from, l.output);
                auto it = std::find(exits.begin(), exits.end(), source);
                if (it == exits.end()) {
                    exits.push_back(source);
                    exitNames.push_back(s.name);
                    if (exits.size() == 1) x = f->x, y = f->y;
                    it = exits.end() - 1;
                }
                uses.push_back({n.id, s.name, axis, (int)(it - exits.begin())});
            }
    }
    if (exits.empty()) return false;
    // the sources outside: by name, else an input in1, in2, ... wired from a body node
    std::vector<std::pair<std::string, Link>> inputs;
    bool unwirable = false;
    auto outside = [&](const Link& l) -> std::string {
        const std::string name = SourceName(g, l);
        if (!name.empty()) return name;
        for (const auto& in : inputs)
            if (in.second.from == l.from && in.second.output == l.output) return in.first;
        const Node* f = g.Find(l.from);
        if (!f || f->owner != 0) {
            unwirable = true;  // a body Expression cannot be wired from inside a container
            return "";
        }
        std::string nm;
        for (int k = (int)inputs.size() + 1;; k++) {
            nm = "in" + std::to_string(k);
            if (NameFree(g, nm)) break;
        }
        inputs.push_back({nm, {l.from, l.output, 0}});
        return nm;
    };
    FormulaWriter write(g, S, outside);
    std::vector<std::string> formulas;
    for (const auto& e : exits) {
        std::string f = write.Output(*g.Find(e.first), e.second);
        std::unique_ptr<Expr> parsed;
        if (!write.ok || unwirable || !ParseFormula(f, &parsed)) return false;
        formulas.push_back(PrintExpr(*parsed));
    }
    // the statement: `position = …`, or `e = (position: …, scale: …)`
    auto freeName = [&](const std::string& want) {
        std::string nm = want.empty() ? "value" : want;
        for (int k = 2; !NameFree(g, nm) || std::any_of(S.begin(), S.end(), [&](uint32_t id) { return StatementName(*g.Find(id)) == nm; });
             k++)
            nm = (want.empty() ? "value" : want) + "_" + std::to_string(k);
        return nm;
    };
    std::string text;
    if (exits.size() == 1) {
        text = freeName(exitNames[0]) + " = " + formulas[0];
    } else {
        std::set<std::string> taken;
        std::string parts;
        for (size_t k = 0; k < exits.size(); k++) {
            std::string nm = exitNames[k];
            for (int j = 2; taken.count(nm); j++) nm = exitNames[k] + "_" + std::to_string(j);
            taken.insert(nm);
            parts += (k ? ", " : "") + nm + ": " + formulas[k];
        }
        text = freeName("e") + " = (" + parts + ")";
    }

    Graph trial = g;
    for (uint32_t id : S) RemoveNode(trial, id, false);
    const uint32_t ex = AddNodeAt(trial, "expr", x, y);
    std::string why;
    if (!ex || !SetFormula(trial, ex, text, &why)) return false;
    for (const auto& in : inputs)
        if (InputSlot* s = trial.Find(ex)->In(in.first)) s->link = in.second;
    for (const Use& u : uses) {
        InputSlot* s = trial.Find(u.node)->In(u.input);
        Link& l = u.axis < 0 ? s->link : s->part[u.axis];
        l = {ex, u.exit, 0};
    }
    TidyViewParts(trial);
    g = std::move(trial);
    return true;
}

bool ExpandExpression(Graph& g, uint32_t exprNode)
{
    const Node* e0 = g.Find(exprNode);
    if (!e0 || e0->type != "expr") return false;
    const Node ex = *e0;
    std::vector<std::unique_ptr<Expr>> formulas;
    if (!OutputFormulas(ex, &formulas)) return false;
    std::vector<NameUse> byName;
    if (!NameUses(g, ex, &byName)) return false;
    // where it is used: one view
    struct WireUse {
        uint32_t node;
        std::string input;
        int axis, output;
    };
    std::vector<WireUse> wires;
    std::set<std::pair<uint32_t, int>> views;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs)
            for (int axis = -1; axis < 3; axis++) {
                const Link& l = axis < 0 ? s.link : s.part[axis];
                if (l.from != exprNode) continue;
                wires.push_back({n.id, s.name, axis, l.output});
                views.insert({n.owner, n.lane});
            }
    for (const NameUse& u : byName) views.insert({g.Find(u.node)->owner, g.Find(u.node)->lane});
    if (views.size() > 1) return false;
    const uint32_t view = views.empty() ? 0 : views.begin()->first;
    const int lane = views.empty() ? 0 : views.begin()->second;

    Graph trial = g;
    NodeBuilder build(trial, &ex, view, lane, ex.x, ex.y);
    std::vector<Piece> roots(formulas.size());
    for (size_t k = 0; k < formulas.size(); k++)
        if (!build.Build(*formulas[k], 0, &roots[k])) return false;
    auto give = [&](InputSlot& s, int axis, const Piece& p) {
        Link& l = axis < 0 ? s.link : s.part[axis];
        if (p.constant) {
            l = {};
            if (axis >= 0) SetXYZComponent(s.value, axis, AsFloat(p.v));
            else s.value = p.v;
        } else {
            l = {p.link.from, p.link.output, 0};
        }
    };
    for (const WireUse& w : wires) {
        if (w.output < 0 || w.output >= (int)roots.size()) continue;
        give(*trial.Find(w.node)->In(w.input), w.axis, roots[w.output]);
    }
    for (const NameUse& u : byName) {
        InputSlot& s = *trial.Find(u.node)->In(u.input);
        s.expr.clear();
        give(s, -1, roots[u.output]);
    }
    RemoveNode(trial, exprNode);
    g = std::move(trial);
    return true;
}

bool OpenExpression(const Graph& g, uint32_t exprNode, Graph* inside)
{
    const Node* ex = g.Find(exprNode);
    if (!ex || ex->type != "expr") return false;
    std::vector<std::unique_ptr<Expr>> formulas;
    if (!OutputFormulas(*ex, &formulas)) return false;
    Graph in;
    in.groups = g.groups;
    NodeBuilder build(in, nullptr, 0, 0, 0, 0);
    // a Group Input per input (a macro's input is its Macro node) and per other statement read
    std::set<std::string> names;
    for (const auto& f : formulas) NamesOf(*f, &names);
    double y = 0;
    auto groupInput = [&](const std::string& name) {
        const uint32_t id = AddNode(in, "param", -4.0 * kNodeColumnStep, y);
        in.Find(id)->text = name;
        build.named[name] = {id, 0};
        y += NodeCardHeight(1) + kNodeRowHeight;
    };
    for (const InputSlot& s : ex->inputs)
        if (!MacroName(s.name)) groupInput(s.name);
    // another statement: one Group Input, or one per output read (p.scale) when it has several
    std::set<std::string> members;
    std::function<void(const Expr&)> scan = [&](const Expr& x) {
        if (x.kind == Expr::Member && x.args[0]->kind == Expr::Name && !ex->In(x.args[0]->text))
            if (const Node* st = StatementNamed(g, x.args[0]->text); st && OutputsOf(g, *st).size() > 1)
                members.insert(x.args[0]->text + "." + x.text);
        for (const auto& a : x.args) scan(*a);
        for (const auto& a : x.named) scan(*a.second);
    };
    for (const auto& f : formulas) scan(*f);
    for (const std::string& m : members) groupInput(m);
    for (const std::string& n : names)
        if (const Node* st = StatementNamed(g, n);
            !ex->In(n) && st && n != StatementName(*ex) && OutputsOf(g, *st).size() == 1)
            groupInput(n);
    const std::vector<OutputDef> outs = OutputsOf(g, *ex);
    double oy = 0;
    for (size_t k = 0; k < formulas.size() && k < outs.size(); k++) {
        Piece root;
        if (!build.Build(*formulas[k], 0, &root)) return false;
        const uint32_t o = AddNode(in, "expr_output", kNodeColumnStep, oy);
        oy += NodeCardHeight(1) + 2 * kNodeRowHeight;
        Node& on = *in.Find(o);
        on.text = outs[k].name;
        if (root.constant) on.In("value")->value = root.v;
        else on.In("value")->link = root.link;
    }
    *inside = std::move(in);
    return true;
}

bool CloseExpression(Graph& g, uint32_t exprNode, const Graph& inside, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    const Node* ex = g.Find(exprNode);
    if (!ex || ex->type != "expr") return no("not an Expression node");
    {
        // an inside that only moved is the formula as written
        Graph fresh;
        auto placeless = [](Graph x) {
            for (Node& n : x.nodes) n.x = n.y = 0;
            return Serialize(x);
        };
        if (OpenExpression(g, exprNode, &fresh) && placeless(fresh) == placeless(inside)) return true;
    }
    std::set<uint32_t> nodes;
    std::vector<const Node*> outputs;
    for (const Node& n : inside.nodes) {
        if (n.type == "expr_output") outputs.push_back(&n);
        else if (FormulaNode(n.type) && n.type != "expr") nodes.insert(n.id);
        else return no(n.type + " cannot be in a formula");
    }
    if (outputs.empty()) return no("an Expression needs an output");
    FormulaWriter write(inside, nodes, [](const Link&) { return std::string(); });
    std::vector<std::string> formulas, names;
    for (const Node* o : outputs) {
        const std::string f = write.Slot(*o, "value");
        std::unique_ptr<Expr> parsed;
        if (!write.ok || !ParseFormula(f, &parsed)) return no("the nodes inside do not make a formula");
        formulas.push_back(PrintExpr(*parsed));
        names.push_back(o->text);
    }
    const std::string oldName = StatementName(*ex);
    std::vector<std::string> oldOuts;
    for (const OutputDef& o : OutputsOf(g, *ex)) oldOuts.push_back(o.name);
    std::string text;
    if (outputs.size() == 1) {
        text = oldOuts.size() > 1 ? oldName + " = (" + names[0] + ": " + formulas[0] + ")" : names[0] + " = " + formulas[0];
    } else {
        text = oldName + " = (";
        for (size_t k = 0; k < outputs.size(); k++) text += (k ? ", " : "") + names[k] + ": " + formulas[k];
        text += ")";
    }
    // a renamed name: the inputs reading it alone follow it by a wire; a formula reading it refuses
    const bool renamed = (outputs.size() == 1 ? names[0] != oldName : names != oldOuts);
    std::vector<NameUse> uses;
    std::vector<int> to;
    if (renamed) {
        if (!NameUses(g, *ex, &uses)) return no("'" + oldName + "' is read inside a formula: it cannot be renamed here");
        for (const NameUse& u : uses) {
            int k = -1;
            if (oldOuts.size() == 1 && names.size() == 1) k = 0;
            else if (u.output >= 0 && u.output < (int)oldOuts.size())
                for (int i = 0; i < (int)names.size(); i++)
                    if (names[i] == oldOuts[u.output]) k = i;
            if (k < 0) return no("an output read by name is gone");
            to.push_back(k);
        }
    }
    Graph trial = g;
    if (!SetFormula(trial, exprNode, text, why)) return false;
    for (size_t k = 0; k < uses.size(); k++) {
        InputSlot& s = *trial.Find(uses[k].node)->In(uses[k].input);
        s.expr.clear();
        s.link = {exprNode, to[k], 0};
    }
    TidyViewParts(trial);
    g = std::move(trial);
    return true;
}

bool ExpandFieldFormula(Graph& g, uint32_t node, const std::string& input, std::string* why, bool groupBody)
{
    auto refuse = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    const Node* n = g.Find(node);
    const InputSlot* s = n ? n->In(input) : nullptr;
    if (!s || s->expr.empty()) return refuse("this field has no formula");
    std::string text = s->expr;
    text.erase(0, text.find_first_not_of(" \t\n"));
    text.erase(text.find_last_not_of(" \t\n") + 1);
    Graph trial = g;
    // a macro alone: a named value reading it (`circle_count = i2`), its Macro node wired in. A Macro node wired straight
    // into the field is written `count: i2` and reads back into the field (the user, 12/18: a value statement is a node)
    MacroKind kind;
    int k = 0;
    const bool macroAlone = MacroName(text, &kind, &k);
    if (macroAlone && groupBody) {
        // a group's body holds no named value: the Macro node itself (the code writes it back into the field)
        trial.Find(node)->In(input)->expr.clear();
        if (!LinkMacroK(trial, node, input, kind, k)) return refuse("that macro cannot go into this field");
        g = std::move(trial);
        return true;
    }
    // an Expression with the formula, then its operation nodes where they can say it
    if (!ConnectExpression(trial, node, input)) return refuse("this field cannot take nodes");
    const uint32_t ex = trial.Find(node)->In(input)->link.from;
    const std::string& was = trial.Find(ex)->text;
    if (!SetFormula(trial, ex, was.substr(0, was.find(' ')) + " = " + text, why)) return false;
    // a group's parameter the formula reads: from its Group Input node, as the field read it (final review C1)
    if (groupBody)
        for (const InputSlot& in : std::vector<InputSlot>(trial.Find(ex)->inputs)) {
            if (in.link.from) continue;
            for (const Node& p : trial.nodes)
                if (p.type == "param" && p.text == in.name) {
                    std::string reason;
                    if (!Connect(trial, p.id, 0, ex, in.name, &reason)) return refuse("a parameter of the group cannot be wired here");
                    break;
                }
        }
    if (macroAlone) {
        g = std::move(trial);
        return true;
    }
    Graph expanded = trial;
    if (ExpandExpression(expanded, ex)) trial = std::move(expanded);
    else if (groupBody) return refuse("this formula has a function nodes cannot say, and a group's body holds no Expression");
    g = std::move(trial);
    return true;
}

}  // namespace dx5
