// DupliX 2 (design 05 "書き出し"): the graph as code in the fixed form. Statements: the groups (those they call
// first, then by name), the value statements (those they read first, then by position), a blank line, the body. The
// body's chain has one unit per line, each after `  |> `; a merge's lanes are one per line, four columns in from the
// merge, and its `)` is under the merge. Arguments are named, in the table's order, and left out when they are the
// default. Geometry used in two places is `shared_<n>`; units wired to nothing are `unused_<n>` (plan E, decision 3
// for the merges).
#include <memory>
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>

#include "dxg6/lang.h"

namespace dx5 {

namespace {

bool SameValue(const Value& a, const Value& b)
{
    if (a.type != b.type) return false;
    switch (a.type) {
    case Type::Float: return a.f == b.f;
    case Type::Int:
    case Type::Bool: return a.i == b.i;
    case Type::Vector: return a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z;
    case Type::Rotation: return SameRotation(a.q, b.q, 0);
    case Type::Xform: return std::equal(a.x, a.x + 16, b.x);
    default: return true;
    }
}

// a constant as code; `keepFloat`: a Float shows a point (where the type comes from the text: Any inputs, defaults)
std::string ConstText(const Value& v, bool keepFloat)
{
    switch (v.type) {
    case Type::Float: {
        std::string s = Num(v.f);
        if (keepFloat && s.find_first_of(".eE") == std::string::npos) s += ".0";
        return s;
    }
    case Type::Int: return std::to_string(v.i);
    case Type::Bool: return v.i ? "true" : "false";
    case Type::Vector: return "vec(" + Num(v.v.x) + ", " + Num(v.v.y) + ", " + Num(v.v.z) + ")";
    case Type::Rotation: return "quat(" + Num(v.q.w) + ", " + Num(v.q.x) + ", " + Num(v.q.y) + ", " + Num(v.q.z) + ")";
    default: return "";
    }
}

std::string Comments(const std::string& label, const std::string& indent)
{
    std::string s;
    for (size_t at = 0; at <= label.size() && !label.empty();) {
        const size_t end = std::min(label.find('\n', at), label.size());
        s += indent + "// " + label.substr(at, end - at) + "\n";
        at = end + 1;
    }
    return s;
}

bool GivesGeometry(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    return d && !d->outputs.empty() && (d->outputs[0].type == Type::Geometry || d->outputs[0].type == Type::Layer);
}

// the node wired into n's first geometry input (0: none)
uint32_t Upstream(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    const int k = d ? d->FirstGeometryInput() : -1;
    const InputSlot* s = k >= 0 ? n.In(d->inputs[k].name) : nullptr;
    return s ? s->link.from : 0;
}

bool IsSourceNode(const Node& n) { return n.type == "layer" || n.type == "layer_range"; }

class Writer {
public:
    Writer(const Graph& g, bool top, std::set<std::string>* taken) : g_(g), top_(top), taken_(taken)
    {
        for (const Node& n : g_.nodes) byId_.emplace(n.id, &n);  // Graph::Find walks the list (final review minor 4)
        Count();
    }
    const Node* Find(uint32_t id) const
    {
        auto it = byId_.find(id);
        return it == byId_.end() ? nullptr : it->second;
    }

    // statements made while writing: name -> text (shared_ groups, value_ statements)
    std::map<std::string, std::string> extraGroups, extraValues;

    std::string Chain(uint32_t end, bool multiline, size_t col)
    {
        std::vector<const Node*> units;
        std::string head;
        for (const Node* x = Find(end); x && units.size() <= g_.nodes.size();) {
            if (x->id != end && shared_.count(x->id)) {
                head = SharedName(x->id) + "()";
                break;
            }
            units.push_back(x);
            if (IsCandidateMerge(*x)) break;  // what it receives is written in its lanes
            const uint32_t up = Upstream(g_, *x);
            x = up ? Find(up) : nullptr;
        }
        std::reverse(units.begin(), units.end());
        std::string s = head;
        for (size_t k = 0; k < units.size(); k++) {
            const bool first = s.empty();
            if (multiline && !first) s += "\n" + Comments(units[k]->label, "  ") + "  |> ";
            else if (!first) s += " |> ";
            const size_t at = multiline ? (first ? col : 5) : 0;
            s += Unit(*units[k], multiline, at);
        }
        return s;
    }

    std::string Value(uint32_t id, int output)
    {
        const Node* n = Find(id);
        if (!n) return "0";
        if (auto v = valueName_.find(id); v != valueName_.end()) return v->second;
        const std::string& t = n->type;
        if (t == "expr") {
            const std::vector<OutputDef> outs = OutputsOf(g_, *n);
            const std::string name = n->text.substr(0, n->text.find(' '));
            if (outs.size() > 1 && output >= 0 && output < (int)outs.size()) return name + "." + outs[output].name;
            return name;
        }
        if (t == "attr") return "@" + n->text;
        if (t == "time" || t == "random_seed" || t == "origin") return t;
        if (t == "param") return n->text;
        MacroKind kind;
        if (MacroKindOfNode(t, &kind)) return MacroCodeName(kind, std::max(0, n->setting - 1));
        if (IsMathFamily(t)) {
            const MathOpDef* m = MathOpOf(*n);
            if (!m) return "0";
            std::string s = m->CodeName() + "(";
            static const char* names[3] = {"a", "b", "c"};
            for (int k = 0; k < 3; k++) {
                const InputSlot* in = n->In(names[k]);
                if (!in) continue;
                if (k < m->arity) s += (k ? ", " : "") + Arg(*n, *in, true);
                else if (in->link.from) s += std::string(", _") + names[k] + ": " + Arg(*n, *in, true);
            }
            return s + ")";
        }
        if (t == "combine_xyz") {
            return "vec(" + Arg(*n, *n->In("x"), false) + ", " + Arg(*n, *n->In("y"), false) + ", " + Arg(*n, *n->In("z"), false) + ")";
        }
        if (t == "separate_xyz") return "(" + Arg(*n, *n->In("vector"), false) + ")." + char('x' + std::clamp(output, 0, 2));
        // reading another geometry: the formula's form, the geometry first (`this` when unwired) and the value always
        // (its default differs from the formula's), bounds with its output as a member (final review minor 3)
        if (t == "at" || t == "bounds" || t == "reduce") {
            const InputSlot* gs = n->In("geometry");
            std::string s = t + "(" + (gs && gs->link.from ? Chain(gs->link.from, false, 0) : std::string("this"));
            if (t == "at") s += ", " + Arg(*n, *n->In("index"), false);
            const InputDef* vd = InputDefOf(g_, *n, "value");
            s += ", " + Arg(*n, *n->In("value"), vd && vd->type == Type::Any);
            if (t == "reduce" && n->setting) s += ", op: " + std::to_string(n->setting);
            s += ")";
            if (t == "bounds") s += output == 0 ? ".min" : output == 1 ? ".max" : ".center";
            return s;
        }
        // the tables as strings first (final review I4): index_table("0 1", …), weighted_random("3 1", rows: "0 1-2", …)
        if (t == "index_table" || t == "weighted_random") {
            std::string s = t + "(\"" + TextPart(n->text, "") + "\"";
            if (t == "weighted_random")
                for (const char* part : {"rows", "keys"})
                    if (const std::string v = TextPart(WithoutDefaultKeys(n->text), part); !v.empty())
                        s += std::string(", ") + part + ": \"" + v + "\"";
            const std::string rest = Args(*n);
            return s + (rest.empty() ? "" : ", " + rest) + ")";
        }
        // other value nodes: their function with the arguments that are not the default
        return t + "(" + Args(*n) + ")";
    }

    // an Expression node's statement: its inputs folded into its formula's names (design 05 "往復の決まり", plan F1):
    // a Macro node's wire is the bare macro, an attribute's read its @name, another Expression its name, an unwired
    // input its value; a wire from anything else is written as that value (a value statement when used twice)
    std::string ExprStatement(const Node& n)
    {
        if (n.inputs.empty()) return n.text + ";";
        Program p;
        Diag d;
        if (!ParseProgram(n.text + ";", &p, &d) || p.stmts.size() != 1 || !p.stmts[0].value) return n.text + ";";
        std::function<void(std::unique_ptr<Expr>&)> fold = [&](std::unique_ptr<Expr>& x) {
            if (x->kind == Expr::Name)
                if (const InputSlot* in = n.In(x->text)) {
                    std::unique_ptr<Expr> with;
                    if (ParseExpr(Arg(n, *in, false), &with, &d)) x = std::move(with);
                    return;
                }
            for (auto& a : x->args) fold(a);
            for (auto& a : x->named) fold(a.second);
        };
        fold(p.stmts[0].value);
        return p.stmts[0].name + " = " + PrintExpr(*p.stmts[0].value) + ";";
    }

    // one call on one line (UnitCode)
    std::string OneUnit(const Node& n) { return Unit(n, false, 0); }
    // one input's value (InputCode)
    std::string OneArg(const Node& n, const InputSlot& in)
    {
        const InputDef* d = InputDefOf(g_, n, in.name);
        return Arg(n, in, d && d->type == Type::Any);
    }

private:
    const Graph& g_;
    bool top_;
    std::set<std::string>* taken_;
    std::map<uint32_t, int> geoUses_, valueUses_;
    std::set<uint32_t> shared_;
    std::map<uint32_t, std::string> sharedName_, valueName_;
    std::unordered_map<uint32_t, const Node*> byId_;

    void Count()
    {
        for (const Node& n : g_.nodes) {
            const NodeDef* d = DefFor(g_, n.type);
            for (const InputSlot& s : n.inputs) {
                const int k = d ? d->Input(s.name) : -1;
                const bool geo = k >= 0 && d->inputs[k].type == Type::Geometry;
                if (s.link.from) (geo ? geoUses_ : valueUses_)[s.link.from]++;
                for (const Link& p : s.part)
                    if (p.from) valueUses_[p.from]++;
            }
        }
        if (!top_) return;
        for (const Node& n : g_.nodes) {
            // geometry used twice, or what a candidate merge gives its lanes, unless it is a group call that receives
            // nothing (written again in each place, read back as one node)
            auto plainCall = [&](const Node& x) {
                const NodeDef* d = DefFor(g_, x.type);
                return d && d->group && !Upstream(g_, x);
            };
            if (geoUses_[n.id] >= 2 && !plainCall(n)) shared_.insert(n.id);
            if (IsCandidateMerge(n))
                if (const Node* x = Find(Upstream(g_, n)); x && !plainCall(*x)) shared_.insert(x->id);
            // an operation used in two places: a value statement
            if (IsMathFamily(n.type) && valueUses_[n.id] >= 2) valueName_[n.id] = Fresh("value_");
        }
        // ValueBody takes the entry out and puts it back: walk a copy (G3b2 final review P1)
        const std::map<uint32_t, std::string> names(valueName_.begin(), valueName_.end());
        for (const auto& kv : names) extraValues[kv.second] = kv.second + " = " + ValueBody(kv.first) + ";";
    }

    std::string ValueBody(uint32_t id)
    {
        const std::string name = valueName_[id];
        valueName_.erase(id);
        const std::string s = Value(id, 0);
        valueName_[id] = name;
        return s;
    }

    std::string Fresh(const std::string& prefix)
    {
        for (int k = 1;; k++) {
            const std::string s = prefix + std::to_string(k);
            if (!taken_->count(s)) {
                taken_->insert(s);
                return s;
            }
        }
    }

    std::string SharedName(uint32_t id)
    {
        auto it = sharedName_.find(id);
        if (it != sharedName_.end()) return it->second;
        const std::string name = Fresh("shared_");
        sharedName_[id] = name;
        shared_.erase(id);  // its own definition writes it in full
        extraGroups[name] = name + " = () => " + Chain(id, true, name.size() + 9) + ";";
        shared_.insert(id);
        return name;
    }

    // an input's value as code: a wire's value, a formula, or a constant
    std::string Arg(const Node& n, const InputSlot& in, bool keepFloat)
    {
        if (in.link.from) return Value(in.link.from, in.link.output);
        if (!in.expr.empty()) return in.expr;
        std::string base = ConstText(in.value, keepFloat);
        if (HasAdapter(in)) {
            // a vector with wired components: vec(x, y, z)
            const Vec3 c = XYZComponents(in.value);
            const double d[3] = {c.x, c.y, c.z};
            std::string s = "vec(";
            for (int a = 0; a < 3; a++)
                s += (a ? ", " : "") + (in.part[a].from ? Value(in.part[a].from, in.part[a].output) : Num(d[a]));
            return s + ")";
        }
        (void)n;
        return base;
    }

    bool IsDefault(const Node& n, const InputSlot& in) const
    {
        if (in.link.from || !in.expr.empty() || HasAdapter(in)) return false;
        const InputDef* d = InputDefOf(g_, n, in.name);
        return d && SameValue(in.value, d->dflt);
    }

    // the named arguments that are not the default, in the table's order (not the geometry received)
    std::string Args(const Node& n)
    {
        const NodeDef* d = DefFor(g_, n.type);
        if (!d) return "";
        std::string s;
        auto add = [&](const std::string& a) { s += (s.empty() ? "" : ", ") + a; };
        if (n.type == "map" && !n.level.empty()) add("level: " + n.level);
        if (n.type == "flatten" && !n.level.empty()) add("levels: " + n.level);
        const int first = d->FirstGeometryInput();
        for (int k = 0; k < (int)d->inputs.size(); k++) {
            const InputDef& def = d->inputs[k];
            const InputSlot* in = n.In(def.name);
            if (!in) continue;
            if (def.type == Type::Geometry) {
                if (k != first && in->link.from) add(def.name + ": " + Chain(in->link.from, false, 0));
                continue;
            }
            if (IsDefault(n, *in)) continue;
            add(def.name + ": " + Arg(n, *in, def.type == Type::Any));
        }
        return s;
    }

    std::string Unit(const Node& n, bool multiline, size_t col)
    {
        const std::string& t = n.type;
        if (t == "layer") return n.setting < 0 ? "layer" : "layer[" + std::to_string(n.setting) + "]";
        if (t == "merge") return Merge(n, multiline, col);
        if (t == "set_attr") {
            // D56: the rows (inputs "@<attribute>") in order; a row turned off is a comment line, so a block with one is
            // written over lines (the rows two columns in from the `}`, which sits under the unit's `|>`)
            std::vector<std::pair<std::string, bool>> rows;
            bool anyOff = false;
            for (const InputSlot& in : n.inputs)
                if (IsAttrRow(in.name)) {
                    rows.push_back({in.name + " = " + Arg(n, in, false), in.off});
                    anyOff = anyOff || in.off;
                }
            std::string block;
            if (!anyOff) {
                block = "@{ ";
                for (size_t k = 0; k < rows.size(); k++) block += (k ? "; " : "") + rows[k].first;
                block += " }";
            } else {
                const std::string close(col >= 3 ? col - 3 : 0, ' '), in = close + "  ";
                block = "@{\n";
                for (const auto& [row, off] : rows) block += in + (off ? "// " + row : row + ";") + "\n";
                block += close + "}";
            }
            const InputSlot* sel = n.In("selection");
            if (!sel || IsDefault(n, *sel)) return block;
            return "set_attr(selection: " + Arg(n, *sel, false) + ", " + block + ")";
        }
        std::string args = Args(n);
        if ((t == "map" || t == "iterate") && !n.results.empty() && n.results[0])
            args += (args.empty() ? "" : ", ") + Chain(n.results[0], false, 0);
        return t + "(" + args + ")";
    }

    std::string Merge(const Node& n, bool multiline, size_t col)
    {
        const uint32_t x = n.fan ? 0 : Upstream(g_, n);
        std::vector<std::string> lanes;
        for (uint32_t r : n.results) {
            std::string chain = r ? Chain(r, false, 0) : "";
            if (x) {
                // the lane starts with what the merge gives, unless it starts with a source
                const Node* st = Find(r);
                for (size_t steps = 0; st && Upstream(g_, *st) && steps <= g_.nodes.size(); ++steps) st = Find(Upstream(g_, *st));
                if (!(st && IsSourceNode(*st))) {
                    const Node* xn = Find(x);
                    const std::string xs = shared_.count(x) ? SharedName(x) + "()" : (xn ? Unit(*xn, false, 0) : "");
                    chain = chain.empty() ? xs : xs + " |> " + chain;
                }
            }
            lanes.push_back(chain);
        }
        if (!multiline) {
            std::string s = "merge(";
            for (size_t k = 0; k < lanes.size(); k++) s += (k ? ", " : "") + lanes[k];
            return s + ")";
        }
        std::string s = "merge(\n";
        for (size_t k = 0; k < lanes.size(); k++)
            s += std::string(col + 4, ' ') + lanes[k] + (k + 1 < lanes.size() ? ",\n" : "\n");
        return s + std::string(col, ' ') + ")";
    }
};

// does text s call `name(`?
// the names a text calls (`name(`), in name order (final review minor 4: once per text, not once per group)
std::set<std::string> CalledNames(const std::string& s)
{
    auto ident = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    std::set<std::string> out;
    for (size_t at = 0; at < s.size();) {
        if (!ident(s[at])) {
            ++at;
            continue;
        }
        size_t end = at;
        while (end < s.size() && ident(s[end])) ++end;
        if (end < s.size() && s[end] == '(') out.insert(s.substr(at, end - at));
        at = end;
    }
    return out;
}

// value statements' names a text reads
void NamesIn(const std::string& text, std::set<std::string>* out)
{
    std::unique_ptr<Expr> e;
    Diag d;
    const size_t eq = text.find(" = ");
    if (eq == std::string::npos || !ParseExpr(text.substr(eq + 3), &e, &d)) return;
    std::function<void(const Expr&)> walk = [&](const Expr& x) {
        if (x.kind == Expr::Name) out->insert(x.text);
        for (const auto& a : x.args) walk(*a);
        for (const auto& a : x.named) walk(*a.second);
        for (const auto& a : x.sets) walk(*a.second);
    };
    walk(*e);
}

std::string GroupText(const UserGroup& u, std::set<std::string>* taken)
{
    std::string params;
    for (const InputDef& p : u.params) {
        if (p.type == Type::Geometry) continue;
        params += (params.empty() ? "" : ", ") + p.name + ": " + ConstText(p.dflt, true);
    }
    const std::string head = u.name + " = (" + params + ") => ";
    if (!u.body) return head + "layer;";
    Writer w(*u.body, false, taken);
    return head + w.Chain(u.result, true, head.size()) + ";";
}

}  // namespace

std::string GraphToCode(const Graph& source)
{
    // what the body draws (from the Output, through wires and lane results)
    std::set<uint32_t> reached;
    std::function<void(uint32_t)> reach = [&](uint32_t id) {
        const Node* n = source.Find(id);
        if (!n || !reached.insert(id).second) return;
        for (const InputSlot& s : n->inputs) {
            if (s.link.from) reach(s.link.from);
            for (const Link& p : s.part)
                if (p.from) reach(p.from);
        }
        for (uint32_t r : n->results) reach(r);
    };
    if (const Node* out = source.OutputNode()) reach(out->id);
    // a unit left unwired inside a container (a lane's former result: G2a M5) is written as unused_<n> and read back in
    // the drawn body; its chain is cut where it reaches a unit the body draws (that unit is written in its lane, which
    // the code cannot name from outside), so nothing is written twice. One writer over that copy writes everything.
    Graph g = source;
    for (Node& n : g.nodes)
        if (n.owner && !reached.count(n.id))
            for (InputSlot& s : n.inputs)
                if (s.link.from && reached.count(s.link.from))
                    if (const Node* f = source.Find(s.link.from); f && GivesGeometry(source, *f)) s.link = {};

    std::set<std::string> taken;
    for (const UserGroup& u : g.groups) taken.insert(u.name);
    for (const Node& n : g.nodes)
        if (n.type == "expr") taken.insert(n.text.substr(0, n.text.find(' ')));
    Writer w(g, true, &taken);

    // the body
    std::string body;
    if (const Node* out = g.OutputNode()) {
        const InputSlot* in = out->In("geometry");
        body = Comments(out->label, "") + (in && in->link.from ? w.Chain(in->link.from, true, 0) : std::string("layer")) + ";\n";
    }
    // units wired to nothing: unused_<n>, the ends ordered by position. A lane's result is wired (Node::results): a
    // container drawn by nothing is one end with its lanes (G3b2 final review C1)
    std::set<uint32_t> wired;  // the nodes some input is wired from (counted once: final review minor 4)
    for (const Node& m : g.nodes) {
        for (const InputSlot& s : m.inputs)
            if (s.link.from) wired.insert(s.link.from);
        for (uint32_t r : m.results) wired.insert(r);
    }
    std::vector<const Node*> ends;
    for (const Node& n : g.nodes) {
        if (n.type == "expr" || n.type == "output" || reached.count(n.id) || !GivesGeometry(g, n)) continue;
        if (!wired.count(n.id)) ends.push_back(&n);
    }
    std::sort(ends.begin(), ends.end(), [](const Node* a, const Node* b) {
        if (a->x != b->x) return a->x < b->x;
        if (a->y != b->y) return a->y < b->y;
        return a->type < b->type;
    });
    std::map<std::string, std::string> groups;
    int unusedCount = 0;
    for (const Node* e : ends) {
        std::string name;
        do name = "unused_" + std::to_string(++unusedCount);
        while (taken.count(name));
        taken.insert(name);
        groups[name] = name + " = () => " + w.Chain(e->id, true, name.size() + 9) + ";";
    }
    for (const UserGroup& u : g.groups) groups[u.name] = GroupText(u, &taken);
    for (const auto& kv : w.extraGroups) groups[kv.first] = kv.second;

    // the groups: those a group calls before it, then by name
    std::string text;
    std::set<std::string> written;
    std::function<void(const std::string&)> group = [&](const std::string& name) {
        if (written.count(name) || !groups.count(name)) return;
        written.insert(name);
        const std::string& s = groups.at(name);
        for (const std::string& other : CalledNames(s))
            if (other != name) group(other);
        text += s + "\n";
    };
    for (const auto& kv : groups) group(kv.first);

    // the value statements: those a statement reads before it, then by position
    struct Stmt {
        std::string name, text, label;
        double x = 0, y = 0;
    };
    std::vector<Stmt> stmts;
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.owner == 0) stmts.push_back({n.text.substr(0, n.text.find(' ')), w.ExprStatement(n), n.label, n.x, n.y});
    for (const auto& kv : w.extraValues) stmts.push_back({kv.first, kv.second, "", 1e300, 0});
    std::sort(stmts.begin(), stmts.end(), [](const Stmt& a, const Stmt& b) {
        if (a.x != b.x) return a.x < b.x;
        if (a.y != b.y) return a.y < b.y;
        return a.name < b.name;
    });
    std::set<std::string> done;
    std::function<void(size_t)> value = [&](size_t k) {
        if (done.count(stmts[k].name)) return;
        done.insert(stmts[k].name);
        std::set<std::string> reads;
        NamesIn(stmts[k].text.substr(0, stmts[k].text.size() - 1), &reads);
        for (size_t j = 0; j < stmts.size(); j++)
            if (j != k && reads.count(stmts[j].name)) value(j);
        text += Comments(stmts[k].label, "") + stmts[k].text + "\n";
    };
    for (size_t k = 0; k < stmts.size(); k++) value(k);

    if (!text.empty() && !body.empty()) text += "\n";
    return text + body;
}

std::string UnitCode(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    std::set<std::string> taken;
    for (const UserGroup& u : g.groups) taken.insert(u.name);
    for (const Node& x : g.nodes)
        if (x.type == "expr") taken.insert(x.text.substr(0, x.text.find(' ')));
    Writer w(g, true, &taken);
    return w.OneUnit(*n);
}

std::string InputCode(const Graph& g, uint32_t node, const std::string& input)
{
    const Node* n = g.Find(node);
    const InputSlot* in = n ? n->In(input) : nullptr;
    if (!in) return "";
    std::set<std::string> taken;
    for (const UserGroup& u : g.groups) taken.insert(u.name);
    for (const Node& x : g.nodes)
        if (x.type == "expr") taken.insert(x.text.substr(0, x.text.find(' ')));
    Writer w(g, true, &taken);
    return w.OneArg(*n, *in);
}

}  // namespace dx5
