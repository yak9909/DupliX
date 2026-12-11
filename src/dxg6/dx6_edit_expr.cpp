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

}  // namespace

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

}  // namespace dx5
