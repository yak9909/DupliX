// DupliX 2 (design v5, 8.2, 13): graph -> code, and comparing graphs. Geometry nodes are statements named by
// their keys; a value node used once whose key is the one the reader would give it is written inside the
// expression that uses it, other value nodes are statements of their own (a formula over elements as (e) => ...).
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <set>

#include "dxg5/lang.h"

namespace dx5 {

std::string GraphToCode(const Graph& g);
std::string ExprText(const Graph& g, uint32_t node, int output);
bool SameGraph(const Graph& a, const Graph& b, std::string* why);

namespace {

using Out = std::pair<uint32_t, int>;

bool IsGeoNode(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    return d && !d->outputs.empty() && d->outputs[0].type == Type::Geometry;
}

bool IsReaderType(const std::string& t)
{
    static const char* r[] = {"position", "rotation", "read_scale", "opacity", "source", "visible", "weight",
                              "index",    "id",       "count", "time",    "seed", "conv", "world_position", "world_rotation", "world_scale",
                              "read_pick"};
    for (const char* x : r)
        if (t == x) return true;
    return false;
}

std::string ConstText(const Value& v)
{
    switch (v.type) {
    case Type::Int: return std::to_string(v.i);
    case Type::Bool: return v.i ? "true" : "false";
    case Type::Vector: return "vec(" + Num(v.v.x) + ", " + Num(v.v.y) + ", " + Num(v.v.z) + ")";
    case Type::Rotation: return QuatText(v.q);
    case Type::Xform: return "affine()";
    case Type::Float: return Num(v.f);
    default: return "0";
    }
}

bool ValueEqual(const Value& a, const Value& b)
{
    const bool sa = a.type == Type::Float || a.type == Type::Int || a.type == Type::Bool;
    const bool sb = b.type == Type::Float || b.type == Type::Int || b.type == Type::Bool;
    if (sa && sb) return AsFloat(a) == AsFloat(b);
    if (a.type != b.type) return false;
    if (IsXYZ(a.type)) return a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z;
    if (a.type == Type::Xform) return std::equal(a.x, a.x + 16, b.x);
    if (a.type == Type::Rotation) return SameRotation(a.q, b.q, 1e-12);
    return true;
}

bool IsDefault(const NodeDef* d, const InputSlot& s)
{
    if (!d) return false;
    const int k = d->Input(s.name);
    return k >= 0 && !s.link.from && !HasAdapter(s) && ValueEqual(d->inputs[k].dflt, s.value) && d->inputs[k].dflt.type == s.value.type;
}

std::string Note(const Node& n, const std::string& indent = "")
{
    if (n.label.empty()) return "";
    std::string out;
    size_t start = 0;
    for (;;) {
        const size_t end = n.label.find('\n', start);
        out += indent + "// " + n.label.substr(start, end == std::string::npos ? end : end - start) + "\n";
        if (end == std::string::npos) return out;
        start = end + 1;
    }
}

class Printer {
public:
    explicit Printer(const Graph& g) : g_(g)
    {
        for (const Node& n : g.nodes)
            for (const InputSlot& s : n.inputs) {
                if (s.link.from) uses_[{s.link.from, s.link.output}]++, consumers_[s.link.from].push_back({n.id, s.name});
                for (int a = 0; a < 3; a++)  // a vector input's components (Rack design 6.6)
                    if (s.part[a].from)
                        uses_[{s.part[a].from, s.part[a].output}]++, consumers_[s.part[a].from].push_back({n.id, s.name + "." + char('x' + a)});
            }
    }

    std::string Code()
    {
        std::string out;
        for (const UserGroup& u : g_.groups) out += GroupCode(u);
        return out + Statements();
    }

    std::string SetBlockBody(const Node& n)
    {
        std::string prelude;
        return EachBody(n, &prelude);
    }

    // the statements in order; a chain of geometry nodes is one |> statement (design v5 20.5.2)
    std::string Statements()
    {
        FindChains();
        std::string out;
        for (uint32_t id : Order()) {
            if (absorbed_.count(id)) continue;
            auto c = chains_.find(id);
            out += c != chains_.end() ? ChainStatement(c->second) : Statement(*g_.Find(id));
        }
        return out;
    }

    // group name(params) { body; return ... } (design v5 12.1)
    static std::string GroupCode(const UserGroup& u)
    {
        if (!u.body) return "";
        std::string head = "group " + u.name + "(";
        for (size_t k = 0; k < u.def.inputs.size(); k++) {
            const InputDef& in = u.def.inputs[k];
            head += (k ? ", " : "") + in.name + ": " + TypeWord(in.type);
            if (in.type == Type::Geometry) continue;
            if (in.structural) head += " structural";
            head += " = " + ConstText(in.dflt);
        }
        head += ") {\n";
        Graph body = *u.body;
        Printer bp(body);
        bp.groupBody_ = true;
        std::string inner = bp.Statements();
        const Node* ret = nullptr;
        for (const Node& n : body.nodes)
            if (n.type == "group_output") ret = &n;
        if (ret) {
            inner += Note(*ret);
            if (ret->inputs.size() == 1 && (ret->inputs[0].name == "geometry" || ret->inputs[0].name == "value")) {
                inner += "return " + bp.Arg(*ret, ret->inputs[0], {0, 0}, "") + "\n";
            } else {
                std::string r = "return (";
                for (size_t k = 0; k < ret->inputs.size(); k++)
                    r += (k ? ", " : "") + ret->inputs[k].name + ": " + bp.Arg(*ret, ret->inputs[k], {0, 0}, "");
                inner += r + ")\n";
            }
        }
        std::string out = head;
        size_t a = 0;
        while (a < inner.size()) {
            size_t b = inner.find('\n', a);
            if (b == std::string::npos) b = inner.size();
            out += "  " + inner.substr(a, b - a) + "\n";
            a = b + 1;
        }
        return out + "}\n";
    }

    // the text of a value output as an expression (inline, even when it is a statement)
    std::string Inline(uint32_t node, int output, Out ctx)
    {
        const Node* n = g_.Find(node);
        return n ? InlineText(*n, output, ctx, "") : "0";
    }

private:
    const Graph& g_;
    std::map<Out, int> uses_;
    std::map<uint32_t, std::vector<std::pair<uint32_t, std::string>>> consumers_;
    std::map<Out, std::string> name_;

    // ---- chains (design v5 20.5.2) ----
    struct Chain {
        std::vector<uint32_t> stages;  // innermost first
        std::string head;
    };
    std::map<uint32_t, Chain> chains_;  // by the last stage
    std::set<uint32_t> absorbed_;       // the stages before the last (written inside its statement)

    int GeometryInputs(const Node& n) const
    {
        const NodeDef* d = DefFor(g_, n.type);
        int k = 0;
        if (d)
            for (const InputDef& in : d->inputs) k += in.type == Type::Geometry;
        return k;
    }

    bool Chainable(const Node& n) const
    {
        if (!IsGeoNode(g_, n) || IsParam(n) || n.type == "capture" || n.type == "output") return false;
        const std::vector<OutputDef> outs = OutputsOf(g_, n);
        return outs.size() == 1;
    }

    // "g" for key g_grid / g_grid_3 of type grid ("" if the key is not of that form)
    static std::string HeadOf(const std::string& key, const std::string& type)
    {
        const std::string mark = "_" + type;
        size_t at = key.rfind(mark);
        while (at != std::string::npos && at > 0) {
            const std::string rest = key.substr(at + mark.size());
            bool digits = rest.size() >= 2 && rest[0] == '_';
            for (size_t k = 1; digits && k < rest.size(); ++k) digits = std::isdigit((unsigned char)rest[k]) != 0;
            if (rest.empty() || digits) return key.substr(0, at);
            at = key.rfind(mark, at - 1);
        }
        return "";
    }

    void FindChains()
    {
        chains_.clear(), absorbed_.clear();
        std::map<uint32_t, uint32_t> next, prev;  // x feeds y's first geometry input and nothing else
        for (const Node& y : g_.nodes) {
            if (!Chainable(y)) continue;
            const NodeDef* d = DefFor(g_, y.type);
            const int gi = d ? d->FirstGeometryInput() : -1;
            const InputSlot* s = gi >= 0 ? y.In(d->inputs[gi].name) : nullptr;
            if (!s || !s->link.from || s->link.output != 0) continue;
            const Node* x = g_.Find(s->link.from);
            if (!x || !Chainable(*x) || Uses(x->id) != 1 || !x->label.empty()) continue;
            // merge and place take their inputs as positional arguments (design 02 "|>"; the reader's
            // ChainStages): a statement of their own, so `layers = merge(...)` names the Layers (design 05)
            if (GeometryInputs(y) >= 2 || GeometryInputs(*x) >= 2) continue;
            next[x->id] = y.id, prev[y.id] = x->id;
        }
        std::set<std::string> names;  // the keys (and the names value statements are written with)
        for (const Node& n : g_.nodes) names.insert(n.key), names.insert(Ident(n.key) ? n.key : IdentOf(n.key));
        std::set<std::string> heads;
        for (const Node& n : g_.nodes) {
            if (prev.count(n.id) || !next.count(n.id)) continue;
            std::vector<uint32_t> run;
            for (uint32_t id = n.id;; id = next[id]) {
                run.push_back(id);
                if (!next.count(id)) break;
            }
            // the run split into chains: from each start, the longest part that qualifies (a statement after a chain
            // that reads its result does not stop the chain from being written as one |> line)
            for (size_t i = 0; i < run.size();) {
                size_t j = run.size();
                Chain c;
                for (; j >= i + 2; --j) {
                    c.stages.assign(run.begin() + i, run.begin() + j);
                    if (Qualifies(c, heads)) break;
                }
                if (j < i + 2) {
                    ++i;
                    continue;
                }
                heads.insert(c.head);
                for (size_t k = 0; k + 1 < c.stages.size(); ++k) absorbed_.insert(c.stages[k]);
                chains_[c.stages.back()] = c;
                i = j;
            }
        }
    }

    // a chain is written as one |> line when its last key is <head>_<kind>[_n] and the head is free (20.5.2)
    bool Qualifies(Chain& c, const std::set<std::string>& heads) const
    {
        const Node& last = *g_.Find(c.stages.back());
        c.head = HeadOf(last.key, last.type);
        if (c.head.empty() || !Ident(c.head) || heads.count(c.head)) return false;
        for (const Node& m : g_.nodes) {  // the head is no other key or name (the chain's own stages aside)
            if (std::find(c.stages.begin(), c.stages.end(), m.id) != c.stages.end()) continue;
            if (m.key == c.head || (Ident(m.key) ? m.key : IdentOf(m.key)) == c.head) return false;
        }
        return true;
    }

    // head = a(...) |> b(...): kind#key where the key is not the rule's name or the kind is there twice
    std::string ChainStatement(const Chain& c)
    {
        std::map<std::string, int> kinds, seen;
        for (uint32_t id : c.stages) kinds[g_.Find(id)->type]++;
        std::string prelude;
        std::string s = c.head + " = ";
        for (size_t i = 0; i < c.stages.size(); ++i) {
            const Node& n = *g_.Find(c.stages[i]);
            const int k = ++seen[n.type];
            const std::string rule = c.head + "_" + n.type + (k > 1 ? "_" + std::to_string(k) : "");
            const std::string callee = n.key != rule || kinds[n.type] > 1 ? n.type + "#" + n.key : n.type;
            s += i ? " |> " : "";
            s += n.body ? EachCall(n, callee, i > 0, &prelude) : GeometryCall(n, callee, i > 0);
            name_[{n.id, 0}] = i + 1 == c.stages.size() ? c.head : n.key;
        }
        return prelude + Note(*g_.Find(c.stages.back())) + s + "\n";
    }

    bool IsMacro(const Node& n) const { return MacroKindOfNode(n.type); }
    bool IsParam(const Node& n) const { return n.type == "param" || n.type == "param_geo" || n.type == "group_output"; }
    bool groupBody_ = false;

    int Uses(uint32_t id) const
    {
        int u = 0;
        for (const auto& kv : uses_)
            if (kv.first.first == id) u += kv.second;
        return u;
    }

    // expr(...) { ... }: an Expression node with several outputs, a named output, or an unwired input (design v5 8.2)
    bool Block(const Node& n) const
    {
        if (n.type != "expr") return false;
        const std::vector<OutputDef> outs = OutputsOf(g_, n);
        if (outs.size() != 1 || outs[0].name != "value") return true;
        std::vector<FormulaLine> lines;
        Diag d;
        if (!ParseFormula(n.text, &lines, &d) || lines.size() != 1 || lines[0].name != "value") return true;
        if (n.text.find('=') != std::string::npos) {
            // "value = ..." written out, or a private line: a block
            for (const FormulaLine& l : lines)
                if (l.name[0] == '_') return true;
        }
        for (const InputSlot& s : n.inputs)
            if (!s.link.from) return true;
        return false;
    }

    static bool Ident(const std::string& k)
    {
        if (k.empty() || !(std::isalpha((unsigned char)k[0]) || k[0] == '_')) return false;
        for (char c : k)
            if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
        return true;
    }
    static std::string IdentOf(std::string k)
    {
        for (char& c : k)
            if (!(std::isalnum((unsigned char)c) || c == '_')) c = '_';
        if (k.empty() || std::isdigit((unsigned char)k[0])) k = "e_" + k;
        return k;
    }

    // a value node written inside the expression that uses it
    bool Inlined(const Node& n) const
    {
        if (!n.label.empty() || IsGeoNode(g_, n) || IsMacro(n) || n.type == "capture" || n.type == "separate_xyz" || Block(n) || IsParam(n))
            return false;
        auto c = consumers_.find(n.id);
        if (c == consumers_.end() || c->second.size() != 1) return false;
        const Node* user = g_.Find(c->second[0].first);
        if (!user || user->body) return false;
        return n.key == user->key + "." + c->second[0].second;
    }

    // ---- the named attributes known on a geometry output (for bare names vs attr("...")) ----
    std::set<std::string> AttrsAt(Out geo) const
    {
        std::set<std::string> a;
        std::set<uint32_t> seen;
        std::function<void(Out)> walk = [&](Out o) {
            const Node* n = g_.Find(o.first);
            if (!n || seen.count(n->id)) return;
            seen.insert(n->id);
            if (n->type == "store" && !n->text.empty()) a.insert(n->text);
            if (n->type == "grid") a.insert({"ix", "iy", "u", "v"});
            if (n->type == "circle") a.insert({"angle", "t", "normal"});
            if (n->type == "line") a.insert("t");
            if (n->body)
                for (const Node& inner : n->body->nodes)
                    if (inner.type == "store" && !inner.text.empty()) a.insert(inner.text);
            if (const InputSlot* s = n->In("geometry"))
                if (s->link.from) walk({s->link.from, s->link.output});
        };
        walk(geo);
        return a;
    }

    // ---- expressions ----
    std::string Arg(const Node&, const InputSlot& s, Out ctx, const std::string& lambda)
    {
        if (HasAdapter(s)) {  // the components' wires (Rack design 6.6)
            Value base = s.value;
            if (!IsXYZ(base.type) && base.type != Type::Rotation && !Convert(base, Type::Vector, &base)) base = Value::V({});
            std::string t = "vec(";
            for (int a = 0; a < 3; a++)
                t += (a ? ", " : "") +
                     (s.part[a].from ? Val({s.part[a].from, s.part[a].output}, ctx, lambda) + MacroNote(s.part[a]) : ConstText(XYZComponent(base, a)));
            return t + ")";
        }
        if (!s.link.from) return ConstText(s.value);
        return Val({s.link.from, s.link.output}, ctx, lambda);
    }

    std::string Val(Out o, Out ctx, const std::string& lambda)
    {
        const Node* n = g_.Find(o.first);
        if (!n) return "0";
        MacroKind kind;
        if (MacroKindOfNode(n->type, &kind)) return MacroCodeName(kind, n->setting - 1);
        auto nm = name_.find(o);
        if (nm != name_.end()) return nm->second;
        if (Inlined(*n)) return InlineText(*n, o.second, ctx, lambda);
        return n->key;
    }

    std::string MacroAnnotated(const InputSlot& s) { return MacroNote(s.link); }
    std::string MacroNote(const Link& l)
    {
        const Node* n = l.from ? g_.Find(l.from) : nullptr;
        MacroKind kind;
        if (!n || !MacroKindOfNode(n->type, &kind)) return "";
        const int k = n->setting - 1;
        if (k < 0 || k >= MacroDefFor(kind).count) return "";
        const MacroSetting& m = MacroSettings(g_, kind)[k];
        return m.name.empty() ? "" : " /*" + m.name + "*/";
    }

    static bool IsNumbering(const std::string& t) { return t == "index" || t == "count" || t == "rank" || t == "accumulate"; }
    static std::string RefText(const std::string& r) { return Ident(r) || r == "leaves" ? r : "\"" + r + "\""; }

    // level: / space: / within: / levels: (design v5 20.4)
    static std::vector<std::string> ScopeParts(const Node& n)
    {
        std::vector<std::string> p;
        if (IsNumbering(n.type)) {
            const size_t dots = n.level.find("..");
            if (n.setting == 1) p.push_back("within: parent");
            else if (n.setting == 2 && !n.level.empty()) p.push_back("level: " + RefText(n.level));
            else if (n.setting == 3 && dots != std::string::npos)
                p.push_back("levels: " + RefText(n.level.substr(0, dots)) + ".." + RefText(n.level.substr(dots + 2)));
            return p;
        }
        const size_t dots = n.level.find("..");
        if (n.type == "flatten" && dots != std::string::npos)
            p.push_back("levels: " + RefText(n.level.substr(0, dots)) + ".." + RefText(n.level.substr(dots + 2)));
        else if (!n.level.empty())
            p.push_back("level: " + RefText(n.level));
        if (!n.from.empty()) p.push_back("from: " + RefText(n.from));
        if (n.space == 1) p.push_back("space: world");
        return p;
    }
    static std::string Joined(const std::vector<std::string>& parts, const std::string& first = "")
    {
        std::string s = first;
        bool comma = !first.empty() && first.back() != '(';
        for (const std::string& p : parts) s += (comma ? ", " : "") + p, comma = true;
        return s;
    }

    // Leading wired geometry inputs are positional. The remaining arguments are named. `piped`: the first geometry
    // input is given by |> (not written).
    std::string Args(const Node& n, Out ctxOfFields, bool skipValueOfAt = false, bool piped = false)
    {
        const NodeDef* d = DefFor(g_, n.type);
        std::vector<std::string> parts;
        if (d) {
            bool positional = true, skip = piped;
            for (const InputDef& in : d->inputs) {
                if (skip && in.type == Type::Geometry) {
                    skip = false;
                    continue;
                }
                const InputSlot* s = n.In(in.name);
                if (in.type != Type::Geometry || !s || !s->link.from) {
                    positional = false;
                    continue;
                }
                const std::string name = GeoName({s->link.from, s->link.output});
                parts.push_back(positional ? name : in.name + ": " + name);
            }
        }
        if (d && d->text == "name") parts.push_back("\"" + (n.type == "weighted_random" ? TextPart(n.text, "") : n.text) + "\"");
        if (n.type == "weighted_random")
            for (const char* p : {"rows", "keys"})
                if (const std::string v = TextPart(WithoutDefaultKeys(n.text), p); !v.empty())
                    parts.push_back(std::string(p) + ": \"" + v + "\"");
        for (const InputSlot& s : n.inputs) {
            const int k = d ? d->Input(s.name) : -1;
            if (k >= 0 && d->inputs[k].type == Type::Geometry) continue;
            if (skipValueOfAt && s.name == "value") continue;
            if (IsDefault(d, s)) continue;
            Out ctx = ctxOfFields;
            if (k >= 0 && d->inputs[k].context == "make") ctx = {0, 0};
            parts.push_back(s.name + ": " + Arg(n, s, ctx, "") + MacroAnnotated(s));
        }
        if (n.type == "random" && n.salt) {
            char b[40];
            std::snprintf(b, sizeof(b), "salt: 0x%llx", (unsigned long long)n.salt);
            parts.push_back(b);
        }
        if (n.type == "reduce" && n.setting) parts.push_back(std::string("op: \"") + (n.setting == 1 ? "min" : n.setting == 2 ? "max" : "mean") + "\"");
        for (const std::string& p : ScopeParts(n)) parts.push_back(p);
        std::string s;
        for (size_t k = 0; k < parts.size(); k++) s += (k ? ", " : "") + parts[k];
        return s;
    }

    std::string GeometryCall(const Node& n, const std::string& callee, bool piped)
    {
        std::string prefix;
        const NodeDef* d = DefFor(g_, n.type);
        const int k = d ? d->PipeOnlyInput() : -1;
        if (!piped && k >= 0) {
            const InputSlot* s = n.In(d->inputs[k].name);
            if (s && s->link.from) {
                prefix = GeoName({s->link.from, s->link.output}) + " |> ";
                piped = true;
            }
        }
        return prefix + callee + "(" + Args(n, FieldCtx(n), false, piped) + ")";
    }

    Out FieldCtx(const Node& n) const
    {
        const InputSlot* s = n.In("geometry");
        return s && s->link.from ? Out{s->link.from, s->link.output} : Out{0, 0};
    }

    std::string InlineText(const Node& n, int output, Out ctx, const std::string& lambda)
    {
        const std::string& t = n.type;
        if (IsReaderType(t)) {
            // index(within: parent) etc. (design v5 20.4.4); world.position (20.4.2)
            if ((t == "index" || t == "count") && n.setting) return Joined(ScopeParts(n), t + "(") + ")";
            if (t.rfind("world_", 0) == 0 && lambda.empty()) return "world." + t.substr(6);
            const bool field = !(t == "count" || t == "time" || t == "seed");
            return (!lambda.empty() && field ? lambda + "." : "") + (t == "read_pick" || t == "read_scale" ? t.substr(5) : t);
        }
        if (t == "rank") {
            const InputSlot* v = n.In("value");
            return Joined(ScopeParts(n), "rank(" + (v ? Arg(n, *v, ctx, lambda) : std::string("0"))) + ")";
        }
        if (t == "attr") {
            if (!lambda.empty()) return lambda + "." + n.text;
            if (ctx.first && AttrsAt(ctx).count(n.text)) return n.text;
            return "attr(\"" + n.text + "\")";
        }
        if (t == "expr") {
            std::unique_ptr<Expr> e;
            Diag d;
            if (!ParseExpr(n.text, &e, &d)) return "0";
            Substitute(*e, n, ctx, lambda);
            return PrintExpr(*e);
        }
        if (IsMathFamily(t)) {
            const MathOpDef* m = MathOpOf(n);
            if (!m) return "0";
            std::string s = m->CodeName() + "(";
            std::string extra;
            for (int k = 0; k < (int)n.inputs.size(); k++) {
                const InputSlot& in = n.inputs[k];
                const bool active = LinkActive(g_, n, k);
                if (k < m->arity) {
                    InputSlot shown = in;
                    if (!active) shown.link = {};
                    s += (k ? ", " : "") + Arg(n, shown, ctx, lambda);
                    if (!active) extra += ", _" + in.name + ": " + Arg(n, in, ctx, lambda);
                } else if (in.link.from || !(in.value.type == Type::Float && in.value.f == 0)) {
                    // a hidden input keeps its wire and value (design v5 6.2, 13)
                    extra += ", _" + in.name + ": " + Arg(n, in, ctx, lambda);
                }
            }
            if (m->arity == 0 && !extra.empty()) extra = extra.substr(2);
            return s + extra + ")";
        }
        if (t == "random") {
            char b[48];
            std::snprintf(b, sizeof(b), "random(salt: 0x%llx)", (unsigned long long)n.salt);
            return n.salt ? b : "random()";
        }
        if (t == "at") {
            const InputSlot* v = n.In("value");
            const Out h = FieldCtx(n);
            const Node* vn = v && v->link.from ? g_.Find(v->link.from) : nullptr;
            const InputSlot* idx = n.In("index");
            const std::string i = idx ? Arg(n, *idx, ctx, lambda) : "0";
            const std::string scope = Joined(ScopeParts(n), ",");  // ", level: ..." or ","
            const std::string more = scope.size() > 1 ? scope.substr(1) : "";
            if (vn && Inlined(*vn) && (IsReaderType(vn->type) || (vn->type == "attr" && AttrsAt(h).count(vn->text))))
                return "at(" + GeoName(h) + ", " + i + more + ")." + (vn->type == "attr" ? vn->text : vn->type);
            return "at(" + GeoName(h) + ", " + i + ", value: " + (v ? Arg(n, *v, h, "") : "0") + more + ")";
        }
        if (t == "accumulate") {
            const InputSlot* v = n.In("value");
            return Joined(ScopeParts(n), "accumulate(" + (v ? Arg(n, *v, ctx, lambda) : std::string("0"))) + ")";
        }
        if (t == "index_table" || t == "weighted_random") return t + "(" + Args(n, ctx) + ")";
        if (t == "combine_xyz") {
            std::string s = "combine_xyz(";
            for (const char* name : {"x", "y", "z"}) {
                const InputSlot& in = *n.In(name);
                s += (s.back() == '(' ? "" : ", ") + in.name + ": " + Arg(n, in, ctx, lambda) + MacroAnnotated(in);
            }
            return s + ")";
        }
        if (t == "separate_xyz") {
            const InputSlot& in = *n.In("vector");
            const std::string call = "separate_xyz(" + Arg(n, in, ctx, lambda) + MacroAnnotated(in) + ")";
            const NodeDef* d = DefFor(g_, t);
            return output >= 0 && output < (int)d->outputs.size() ? call + "." + d->outputs[output].name : call;
        }
        if (t == "affine" || t == "decompose") {
            std::string s = t + "(" + Args(n, ctx) + ")";
            if (t == "decompose") {
                const NodeDef* def = DefFor(g_, t);
                if (output >= 0 && output < (int)def->outputs.size()) s += "." + def->outputs[output].name;
            }
            return s;
        }
        if (t == "bounds" || t == "reduce" || t == "layer_set") {
            const NodeDef* d = DefFor(g_, t);
            std::string s = t + "(" + Args(n, FieldCtx(n)) + ")";
            if (t == "bounds" && d && output < (int)d->outputs.size()) s += "." + d->outputs[output].name;
            return s;
        }
        if (t == "capture") return n.key;
        return n.key;
    }

    void Substitute(Expr& e, const Node& n, Out ctx, const std::string& lambda)
    {
        if (e.kind == Expr::Name) {
            if (const InputSlot* s = n.In(e.text)) {
                const std::string text = Arg(n, *s, ctx, lambda);
                std::unique_ptr<Expr> r;
                Diag d;
                if (ParseExpr(text, &r, &d)) e = std::move(*r);
                return;
            }
            if (!lambda.empty() && IsField(e.text, ctx)) {
                auto base = std::make_unique<Expr>();
                base->kind = Expr::Name, base->text = lambda;
                e.kind = Expr::Member;
                e.args.clear();
                e.args.push_back(std::move(base));
            }
            return;
        }
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name && e.args[0]->text == "parent") return;
        if (e.kind == Expr::Call && e.text == "attr" && e.args.size() == 1 && e.args[0]->kind == Expr::Str) {
            const std::string name = e.args[0]->text;
            if (!lambda.empty()) {
                auto base = std::make_unique<Expr>();
                base->kind = Expr::Name, base->text = lambda;
                e.kind = Expr::Member, e.text = name;
                e.args.clear();
                e.args.push_back(std::move(base));
            } else if (ctx.first && AttrsAt(ctx).count(name)) {
                e.kind = Expr::Name, e.text = name;
                e.args.clear();
            }
            return;
        }
        for (auto& a : e.args) Substitute(*a, n, ctx, lambda);
        for (auto& a : e.named) Substitute(*a.second, n, ctx, lambda);
    }

    bool IsField(const std::string& name, Out) const
    {
        if (name == "true" || name == "false" || name == "count" || name == "time" || name == "seed") return false;
        if (name.size() >= 2 && (name[0] == 'm' || name[0] == 'i') && std::isdigit((unsigned char)name[1])) return false;
        return true;
    }

    // a formula over elements (written as (e) => ... in a variable)
    bool FieldNode(const Node& n) const
    {
        const std::string& t = n.type;
        if (t == "count") return n.setting != 0;
        if (IsReaderType(t)) return !(t == "time" || t == "seed");
        if (t == "attr" || t == "random" || t == "at" || t == "accumulate" || t == "rank") return true;
        if (IsMacro(n) || t == "bounds" || t == "reduce" || t == "layer_set") return false;
        if (t == "expr") {
            std::unique_ptr<Expr> e;
            Diag d;
            if (!ParseExpr(n.text, &e, &d)) return false;
            bool f = false;
            std::function<void(const Expr&)> walk = [&](const Expr& x) {
                if (x.kind == Expr::Name) {
                    if (const InputSlot* s = n.In(x.text)) {
                        if (s->link.from && g_.Find(s->link.from)) f |= FieldNode(*g_.Find(s->link.from)) || g_.Find(s->link.from)->type == "capture";
                    } else if (IsField(x.text, {0, 0})) {
                        f = true;
                    }
                }
                if (x.kind == Expr::Member && x.args[0]->kind == Expr::Name && x.args[0]->text == "parent") f = true;
                if (x.kind == Expr::Call && (x.text == "attr" || x.text == "random")) f = true;
                for (const auto& a : x.args) walk(*a);
            };
            walk(*e);
            return f;
        }
        if (IsMathFamily(t) || t == "combine_xyz" || t == "separate_xyz") {
            for (int k = 0; k < (int)n.inputs.size(); k++) {
                const InputSlot& s = n.inputs[k];
                if (s.link.from && LinkActive(g_, n, k) && g_.Find(s.link.from)) {
                    const Node& m = *g_.Find(s.link.from);
                    if (FieldNode(m) || m.type == "capture") return true;
                }
                for (const Link& part : s.part)
                    if (const Node* m = g_.Find(part.from); m && (FieldNode(*m) || m->type == "capture")) return true;
            }
            return false;
        }
        return false;
    }

    std::string GeoName(Out o)
    {
        auto it = name_.find(o);
        if (it != name_.end()) return it->second;
        const Node* n = g_.Find(o.first);
        return n ? n->key : "?";
    }

    // ---- statements ----
    std::vector<uint32_t> Order()
    {
        // top-level statements: geometry nodes, values not written inline (not macros)
        std::vector<uint32_t> todo;
        for (const Node& n : g_.nodes) {
            if (n.type == "param" || n.type == "param_geo") name_[{n.id, 0}] = n.text;
            if ((!IsMacro(n) || !n.label.empty()) && !Inlined(n) && !IsParam(n)) todo.push_back(n.id);
        }
        // dependencies through inlined nodes
        std::map<uint32_t, std::set<uint32_t>> deps;
        std::set<uint32_t> stmt(todo.begin(), todo.end());
        std::function<void(uint32_t, std::set<uint32_t>&, std::set<uint32_t>&)> collect = [&](uint32_t id, std::set<uint32_t>& out,
                                                                                              std::set<uint32_t>& seen) {
            if (seen.count(id)) return;
            seen.insert(id);
            const Node* n = g_.Find(id);
            if (!n) return;
            for (const InputSlot& s : n->inputs)
                for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {  // with a vector's components
                    if (!l.from) continue;
                    const Node* m = g_.Find(l.from);
                    if (!m) continue;
                    if (stmt.count(m->id)) out.insert(m->id);
                    else if (!IsMacro(*m)) collect(m->id, out, seen);
                }
        };
        for (uint32_t id : todo) {
            std::set<uint32_t> d, seen;
            collect(id, d, seen);
            d.erase(id);
            deps[id] = d;
        }
        std::vector<uint32_t> order;
        std::set<uint32_t> done;
        while (order.size() < todo.size()) {
            uint32_t best = 0;
            for (uint32_t id : todo) {
                if (done.count(id)) continue;
                bool ready = true;
                for (uint32_t d : deps[id]) ready &= done.count(d) > 0;
                if (!ready) continue;
                const Node* a = g_.Find(id);
                const Node* b = best ? g_.Find(best) : nullptr;
                // the output last; otherwise top to bottom, left to right, then by id
                auto rank = [](const Node* x) { return std::make_tuple(x->type == "output", x->y, x->x, x->id); };
                if (!b || rank(a) < rank(b)) best = id;
            }
            if (!best) {  // a loop: write the rest in any order
                for (uint32_t id : todo)
                    if (!done.count(id)) order.push_back(id), done.insert(id);
                break;
            }
            order.push_back(best);
            done.insert(best);
        }
        return order;
    }

    std::string Statement(const Node& n)
    {
        if (n.body) {
            std::string prelude;
            const std::string call = EachCall(n, n.type, false, &prelude);
            name_[{n.id, 0}] = n.key;
            return prelude + Note(n) + n.key + " = " + call + "\n";
        }
        return Note(n) + NodeStatement(n);
    }

    std::string NodeStatement(const Node& n)
    {
        const std::string& t = n.type;
        if (t == "output") return "output(" + Args(n, FieldCtx(n)) + ")\n";
        MacroKind macro;
        if (MacroKindOfNode(t, &macro)) return n.key + " = " + MacroCodeName(macro, n.setting - 1) + "\n";
        if (t == "capture") {
            const InputSlot* gi = n.In("geometry");
            const InputSlot* v = n.In("value");
            const Out in = gi && gi->link.from ? Out{gi->link.from, gi->link.output} : Out{0, 0};
            const std::string gname = GeoName(in);
            name_[{n.id, 1}] = n.key;
            if (in.first && uses_[in] == 1) {
                name_[{n.id, 0}] = gname;
                const Node* vn = v && v->link.from ? g_.Find(v->link.from) : nullptr;
                if (vn && Inlined(*vn) && (IsReaderType(vn->type) || (vn->type == "attr" && AttrsAt(in).count(vn->text))))
                    return n.key + " = " + gname + "." + (vn->type == "attr" ? vn->text : vn->type) + "\n";
                return n.key + " = " + gname + ".(" + (v ? Arg(n, *v, in, "") : "0") + ")\n";
            }
            name_[{n.id, 0}] = n.key + "_g";
            return n.key + "_g, " + n.key + " = capture(" + gname + ", value: " + (v ? Arg(n, *v, in, "") : "0") + ")\n";
        }
        if (IsGeoNode(g_, n)) {
            name_[{n.id, 0}] = n.key;
            if (const UserGroup* u = FindUserGroup(g_, n.type))
                if (u->def.outputs.size() > 1)
                    for (size_t k = 0; k < u->def.outputs.size(); k++) name_[{n.id, (int)k}] = n.key + "." + u->def.outputs[k].name;
            return n.key + " = " + GeometryCall(n, n.type, false) + "\n";
        }
        if (Block(n)) {
            const std::string name = Ident(n.key) ? n.key : IdentOf(n.key);
            const std::vector<OutputDef> outs = OutputsOf(g_, n);
            for (size_t k = 0; k < outs.size(); k++)
                name_[{n.id, (int)k}] = outs.size() == 1 && outs[0].name == "value" ? name : name + "." + outs[k].name;
            std::string args;
            for (const InputSlot& s : n.inputs) {
                const std::string v = Arg(n, s, {0, 0}, "");
                const Node* src = s.link.from ? g_.Find(s.link.from) : nullptr;
                if (src && IsMacro(*src) && v == s.name) continue;  // m3 wired to Macro 3: the formula's own m3 (Rack design 5)
                args += (args.empty() ? "" : ", ") + s.name + ": " + v;
            }
            std::vector<FormulaLine> lines;
            Diag d;
            std::string body;
            if (ParseFormula(n.text, &lines, &d))
                for (const FormulaLine& l : lines) body += "  " + l.name + " = " + PrintExpr(*l.expr) + "\n";
            else
                body = "  // " + n.text + "\n";
            return name + " = expr" + (args.empty() ? std::string("") : "(" + args + ")") + " {\n" + body + "}\n";
        }
        // a value statement
        const NodeDef* d = DefFor(g_, t);
        // a value node's key may be written as an identifier of its own (design v5 11: its key is not its ids')
        const std::string nm = Ident(n.key) ? n.key : IdentOf(n.key);
        if ((t == "decompose" || t == "separate_xyz") && d) {
            for (size_t k = 0; k < d->outputs.size(); ++k)
                name_[{n.id, (int)k}] = nm + "." + d->outputs[k].name;
            if (t == "separate_xyz") return nm + " = " + InlineText(n, -1, {0, 0}, "") + "\n";
            return nm + " = decompose(" + Args(n, {0, 0}) + ")\n";
        }
        for (size_t k = 0; d && k < d->outputs.size(); k++) name_[{n.id, (int)k}] = nm;
        // the output the variable names (bounds(...).center): the one used
        int used = 0;
        for (const auto& kv : uses_)
            if (kv.first.first == n.id) used = kv.first.second;
        const bool formula = t == "expr" || IsReaderType(t) || t == "attr" || IsMathFamily(t);
        if (formula && FieldNode(n)) return nm + " = (e) => " + InlineText(n, used, {0, 0}, "e") + "\n";
        return nm + " = " + InlineText(n, used, {0, 0}, "") + "\n";
    }

    // ---- each ----
    std::string EachCall(const Node& n, const std::string& callee, bool piped, std::string* prelude)
    {
        const std::string body = EachBody(n, prelude);
        std::string head = callee;
        if (!n.level.empty()) head += "(level: " + RefText(n.level) + ")";
        if (!piped) head += " " + GeoName(FieldCtx(n));
        return head + " {\n" + body + "}";
    }

    std::string EachBody(const Node& n, std::string* prelude)
    {
        Printer body(*n.body);
        for (const Node& port : n.body->nodes) {
            if (port.type != "param" && port.type != "param_geo") continue;
            if (port.text == "geometry") continue;
            const InputSlot* s = n.In(port.text);
            if (!s) continue;
            const Node* source = g_.Find(s->link.from);
            const Out ctx = FieldCtx(n);
            std::string value = Arg(n, *s, ctx, "");
            if (!Ident(value) || !source || IsMacro(*source)) {
                const std::string base = IdentOf(port.text);
                std::string alias = base;
                for (int i = 2; g_.FindKey(alias) || writtenAliases_.count(alias); ++i) alias = base + "_" + std::to_string(i);
                writtenAliases_.insert(alias);
                bool field = false;
                for (const Link& link : s->part)
                    if (const Node* component = g_.Find(link.from)) field |= FieldNode(*component);
                if (field) value = "(e) => " + Arg(n, *s, ctx, "e");
                *prelude += alias + " = " + value + "\n";
                value = alias;
            }
            body.name_[{port.id, 0}] = value;
        }
        return body.EachStatements();
    }

    std::set<std::string> writtenAliases_;

    std::string EachStatements()
    {
        std::vector<const Node*> chain;
        Out o{0, 0};
        for (const Node& ret : g_.nodes)
            if (ret.type == "group_output")
                if (const InputSlot* s = ret.In("geometry")) o = {s->link.from, s->link.output};
        std::set<uint32_t> seen;
        while (o.first && seen.insert(o.first).second) {
            const Node* n = g_.Find(o.first);
            if (!n || n->type == "param_geo") break;
            chain.push_back(n);
            const InputSlot* gi = n->In("geometry");
            o = gi && gi->link.from ? Out{gi->link.from, gi->link.output} : Out{0, 0};
        }
        std::reverse(chain.begin(), chain.end());
        using Branch = std::pair<uint32_t, bool>;
        using BranchPath = std::vector<Branch>;
        // The lowerer wires each Set to its captured conditions, with AND for nested ifs and NOT for else.
        std::map<uint32_t, BranchPath> selections, parents;
        for (const Node* n : chain) {
            const InputSlot* selection = n->In("selection");
            if (!selection || !selection->link.from) continue;
            BranchPath path;
            if (!ReadEachSelection(selection->link, &path, 0)) continue;
            selections[n->id] = path;
            for (size_t i = 0; i < path.size(); ++i)
                parents.emplace(path[i].first, BranchPath(path.begin(), path.begin() + i));
        }

        std::string s;
        BranchPath open;
        auto indent = [&]() { return std::string(2 * (open.size() + 1), ' '); };
        auto closeTo = [&](size_t depth) {
            while (open.size() > depth) {
                open.pop_back();
                s += indent() + "}\n";
            }
        };
        auto align = [&](const BranchPath& target) {
            size_t common = 0;
            while (common < open.size() && common < target.size() && open[common] == target[common]) ++common;
            if (common < open.size() && common < target.size() && open[common].first == target[common].first) {
                closeTo(common + 1);
                open.pop_back();
                s += indent() + "} else {\n";
                open.push_back(target[common]);
            } else {
                closeTo(common);
            }
        };

        Out cur = o;
        for (const Node* n : chain) {
            if (n->type == "capture" && n->text.empty()) {
                if (auto it = parents.find(n->id); it != parents.end()) align(it->second);
                EmitEachDependencies(*n, indent(), &s);
                const InputSlot* value = n->In("value");
                s += Note(*n, indent()) + indent() + "if " + (value ? Arg(*n, *value, cur, "") : "false") + " {\n";
                open.emplace_back(n->id, true);
            } else {
                if (n->type != "capture") align(selections[n->id]);
                EmitEachDependencies(*n, indent(), &s);
                s += Note(*n, indent()) + indent() + InnerLine(*n, cur);
            }
            cur = {n->id, 0};
        }
        closeTo(0);
        return s;
    }

    bool ReadEachSelection(Link link, std::vector<std::pair<uint32_t, bool>>* path, size_t depth) const
    {
        const Node* n = g_.Find(link.from);
        if (!n || depth >= g_.nodes.size()) return false;
        if (n->type == "capture" && n->text.empty() && link.output == 1) {
            path->emplace_back(n->id, true);
            return true;
        }
        if (n->type != "boolmath" || link.output != 0) return false;
        const InputSlot* a = n->In("a");
        if (!a) return false;
        const size_t start = path->size();
        if (!ReadEachSelection(a->link, path, depth + 1)) return false;
        if (n->text == "not" && path->size() == start + 1) {
            path->back().second = !path->back().second;
            return true;
        }
        const InputSlot* b = n->In("b");
        return n->text == "and" && b && ReadEachSelection(b->link, path, depth + 1);
    }

    void EmitEachDependencies(const Node& n, const std::string& indent, std::string* text)
    {
        std::set<Out> seen;
        std::function<void(Out)> emit = [&](Out output) {
            const Node* src = g_.Find(output.first);
            if (!src || !seen.insert(output).second || name_.count(output) || IsParam(*src) || IsMacro(*src) ||
                IsGeoNode(g_, *src) || src->type == "capture") return;
            for (const InputSlot& s : src->inputs)
                for (const Link& link : {s.link, s.part[0], s.part[1], s.part[2]})
                    if (link.from) emit({link.from, link.output});
            if (Inlined(*src)) return;
            std::string local = IdentOf(src->key);
            while (writtenAliases_.count(local)) local += "_";
            writtenAliases_.insert(local);
            *text += Note(*src, indent) + indent + local + " = (e) => " + InlineText(*src, output.second, {0, 0}, "e") + "\n";
            name_[output] = local;
        };
        for (const InputSlot& s : n.inputs) {
            if (s.name == "selection") continue;  // Written by the enclosing if.
            for (const Link& link : {s.link, s.part[0], s.part[1], s.part[2]})
                if (link.from) emit({link.from, link.output});
        }
    }

    std::string InnerLine(const Node& n, Out ctx)
    {
        const std::string& t = n.type;
        if (t == "capture") {
            const std::string local = n.text.empty() ? n.key : n.text;
            name_[{n.id, 1}] = local;
            const InputSlot* v = n.In("value");
            return local + " = " + (v ? Arg(n, *v, ctx, "") : "0") + "\n";
        }
        if (t == "store") {
            const InputSlot* v = n.In("value");
            return "store(\"" + n.text + "\", " + (v ? Arg(n, *v, ctx, "") : "0") + ")\n";
        }
        if (t == "pick") {
            const InputSlot* v = n.In("value");
            return "pick = " + (v ? Arg(n, *v, ctx, "") : "0") + "\n";
        }
        if (t.rfind("set_", 0) == 0 && t != "set_conv") {
            const std::string attr = t.substr(4);
            const InputSlot* v = n.In(attr);
            return attr + " = " + (v ? Arg(n, *v, ctx, "") : "0") + "\n";
        }
        return "// " + t + " cannot be written inside each\n";
    }
};

// Folds an Expression node into the Expression that is its only user (they then read as one formula).
Graph Normalized(const Graph& graph)
{
    Graph g = graph;
    for (bool changed = true; changed;) {
        changed = false;
        for (Node& user : g.nodes) {
            if (user.type != "expr") continue;
            for (size_t k = 0; k < user.inputs.size(); k++) {
                InputSlot s = user.inputs[k];
                const Node* src = s.link.from ? g.Find(s.link.from) : nullptr;
                if (!src || src->type != "expr") continue;
                int uses = 0;
                for (const Node& n : g.nodes)
                    for (const InputSlot& x : n.inputs) uses += x.link.from == src->id;
                if (uses != 1) continue;
                std::unique_ptr<Expr> outer, inner;
                Diag d;
                if (!ParseExpr(user.text, &outer, &d) || !ParseExpr(src->text, &inner, &d)) continue;
                const Node srcCopy = *src;
                std::function<void(Expr&)> sub = [&](Expr& e) {
                    if (e.kind == Expr::Name && e.text == s.name) {
                        std::unique_ptr<Expr> c;
                        ParseExpr(srcCopy.text, &c, &d);
                        e = std::move(*c);
                        return;
                    }
                    for (auto& a : e.args) sub(*a);
                };
                sub(*outer);
                user.text = PrintExpr(*outer);
                user.inputs.erase(user.inputs.begin() + (long)k);
                for (const InputSlot& x : srcCopy.inputs) user.inputs.push_back(x);
                g.nodes.erase(std::remove_if(g.nodes.begin(), g.nodes.end(), [&](const Node& n) { return n.id == srcCopy.id; }), g.nodes.end());
                changed = true;
                break;
            }
            if (changed) break;
        }
    }
    // an input wired from a Macro or a Position-like node is that name in the formula (the writer writes m1, the
    // reader reads it in place: design v5 13)
    auto uses = [&](uint32_t id) {
        int u = 0;
        for (const Node& n : g.nodes)
            for (const InputSlot& x : n.inputs) u += (x.link.from == id) + (x.part[0].from == id) + (x.part[1].from == id) + (x.part[2].from == id);
        return u;
    };
    auto rename = [](Node& n, const std::map<std::string, std::string>& to) {
        std::vector<FormulaLine> lines;
        Diag d;
        if (!ParseFormula(n.text, &lines, &d)) return;
        std::string text;
        for (const FormulaLine& l : lines) {
            std::unique_ptr<Expr> c;
            ParseExpr(PrintExpr(*l.expr), &c, &d);
            std::function<void(Expr&)> sub = [&](Expr& e) {
                if (e.kind == Expr::Name) {
                    auto it = to.find(e.text);
                    if (it != to.end()) e.text = it->second;
                }
                if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name && e.args[0]->text == "parent") return;
                for (auto& a : e.args) sub(*a);
                for (auto& a : e.named) sub(*a.second);
            };
            if (c) sub(*c);
            if (!text.empty()) text += "\n";
            const std::string body = c ? PrintExpr(*c) : PrintExpr(*l.expr);
            text += lines.size() == 1 && l.name == "value" ? body : l.name + " = " + body;
        }
        n.text = text;
    };
    for (Node& n : g.nodes) {
        if (n.type != "expr") continue;
        std::map<std::string, std::string> to;
        for (size_t k = 0; k < n.inputs.size();) {
            const InputSlot& in = n.inputs[k];
            const Node* src = in.link.from ? g.Find(in.link.from) : nullptr;
            std::string name;
            MacroKind kind;
            if (src && MacroKindOfNode(src->type, &kind)) name = MacroCodeName(kind, src->setting - 1);
            else if (src && IsReaderType(src->type) && in.link.output == 0) name = src->type == "read_pick" || src->type == "read_scale" ? src->type.substr(5) : src->type;
            if (name.empty()) {
                k++;
                continue;
            }
            to[in.name] = name;
            n.inputs.erase(n.inputs.begin() + (long)k);
        }
        if (!to.empty()) rename(n, to);
    }
    for (bool again = true; again;) {
        again = false;
        for (size_t k = 0; k < g.nodes.size(); k++) {
            const Node& n = g.nodes[k];
            if ((MacroKindOfNode(n.type) || IsReaderType(n.type)) && !uses(n.id)) {
                g.nodes.erase(g.nodes.begin() + (long)k);
                again = true;
                break;
            }
        }
    }
    // an Expression's inputs are named by where they first appear (their names are not compared)
    for (Node& n : g.nodes) {
        if (n.type != "expr") continue;
        const FormulaSockets fs = ReadFormula(n.text);
        std::map<std::string, std::string> to;
        int k = 0;
        for (const std::string& name : fs.inputs) to[name] = "_i" + std::to_string(++k);
        for (InputSlot& in : n.inputs) {
            auto it = to.find(in.name);
            if (it != to.end()) in.name = it->second;
        }
        rename(n, to);
    }
    // Each inlet is compared by its first-use position on both sides of the body boundary.
    for (Node& n : g.nodes) {
        if (!n.body) continue;
        auto body = std::make_shared<Graph>(*n.body);
        for (size_t i = 1; i < body->inlets.size(); ++i) {
            InputDef& def = body->inlets[i];
            const std::string old = def.name, name = "@in" + std::to_string(i);
            if (InputSlot* slot = n.In(old)) slot->name = name;
            for (Node& p : body->nodes)
                if ((p.type == "param" || p.type == "param_geo") && p.text == old) p.text = p.key = name;
            def.name = name;
        }
        n.body = std::move(body);
    }
    // value nodes are named by where they are used (their keys are not compared: design v5 13)
    std::map<uint32_t, std::string> canon;
    auto valueNode = [&](const Node& n) {
        return !IsGeoNode(g, n) && n.type != "output" && n.type != "each" && n.type != "group_output" && n.type != "param" &&
               n.type != "param_geo";
    };
    for (const Node& n : g.nodes)
        if (!valueNode(n)) canon[n.id] = n.key;
    for (size_t round = 0; round <= g.nodes.size(); round++) {
        bool changed = false;
        for (const Node& user : g.nodes) {
            auto cu = canon.find(user.id);
            if (cu == canon.end()) continue;
            for (const InputSlot& in : user.inputs) {
                const Node* src = in.link.from ? g.Find(in.link.from) : nullptr;
                if (!src || !valueNode(*src)) continue;
                const std::string c = cu->second + "." + in.name;
                auto have = canon.find(src->id);
                if (have == canon.end() || c < have->second) {
                    canon[src->id] = c;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    for (Node& n : g.nodes) {
        auto c = canon.find(n.id);
        n.key = c != canon.end() ? c->second : "~" + n.key;
    }
    // formulas in one written form
    for (Node& n : g.nodes) {
        if (n.type != "expr") continue;
        rename(n, {});
    }
    return g;
}

}  // namespace

std::string GraphToCode(const Graph& g)
{
    Printer p(g);
    return p.Code();
}

std::string SetBlockBodyCode(const Graph& g, const Node& block)
{
    return block.body ? Printer(g).SetBlockBody(block) : std::string{};
}

std::string ExprText(const Graph& g, uint32_t node, int output)
{
    Printer p(g);
    return p.Inline(node, output, {0, 0});
}

bool SameGraph(const Graph& a0, const Graph& b0, std::string* why)
{
    const Graph a = Normalized(a0), b = Normalized(b0);
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    // the user's groups: the same names, inputs, outputs and bodies
    if (a0.groups.size() != b0.groups.size()) return fail("group count");
    for (size_t k = 0; k < a0.groups.size(); k++) {
        const UserGroup &x = a0.groups[k], &y = b0.groups[k];
        if (x.name != y.name) return fail("group " + x.name + " vs " + y.name);
        if (x.def.inputs.size() != y.def.inputs.size() || x.def.outputs.size() != y.def.outputs.size()) return fail("group " + x.name + ": its inputs or outputs");
        for (size_t i = 0; i < x.def.inputs.size(); i++) {
            const InputDef &p = x.def.inputs[i], &q = y.def.inputs[i];
            if (p.name != q.name || p.type != q.type || p.structural != q.structural || !ValueEqual(p.dflt, q.dflt))
                return fail("group " + x.name + ": input " + p.name);
        }
        for (size_t i = 0; i < x.def.outputs.size(); i++)
            if (x.def.outputs[i].name != y.def.outputs[i].name) return fail("group " + x.name + ": output " + x.def.outputs[i].name);
        std::string w;
        if (!x.body || !y.body || !SameGraph(*x.body, *y.body, &w)) return fail("group " + x.name + ": " + w);
    }
    if (a.nodes.size() != b.nodes.size())
        return fail("node count " + std::to_string(a.nodes.size()) + " vs " + std::to_string(b.nodes.size()));
    auto keyOf = [](const Graph& g, uint32_t id) {
        const Node* n = g.Find(id);
        return n ? n->key : std::string();
    };
    for (const Node& x : a.nodes) {
        const Node* y = b.FindKey(x.key);
        if (!y) return fail("no node " + x.key);
        if (x.type != y->type) return fail(x.key + ": type " + x.type + " vs " + y->type);
        if (x.text != y->text) return fail(x.key + ": text '" + x.text + "' vs '" + y->text + "'");
        if (x.setting != y->setting || x.salt != y->salt) return fail(x.key + ": setting or salt");
        if (x.from != y->from) return fail(x.key + ": from");
        if (x.level != y->level || x.space != y->space) return fail(x.key + ": level '" + x.level + "' vs '" + y->level + "' or space");
        if (bool(x.body) != bool(y->body)) return fail(x.key + ": body");
        if (x.body) {
            std::string w;
            if (!SameGraph(*x.body, *y->body, &w)) return fail(x.key + ": " + w);
        }
        for (const InputSlot& s : x.inputs) {
            const InputSlot* t = y->In(s.name);
            if (!t) return fail(x.key + ": no input " + s.name);
            if (s.link.from || t->link.from) {
                if (keyOf(a, s.link.from) != keyOf(b, t->link.from) || s.link.output != t->link.output)
                    return fail(x.key + "." + s.name + ": wired from " + keyOf(a, s.link.from) + " vs " + keyOf(b, t->link.from));
            } else if (!ValueEqual(s.value, t->value)) {
                return fail(x.key + "." + s.name + ": " + ConstText(s.value) + " vs " + ConstText(t->value));
            }
            for (int ax = 0; ax < 3; ax++)  // a vector's components (Rack design 6.6)
                if (keyOf(a, s.part[ax].from) != keyOf(b, t->part[ax].from) || s.part[ax].output != t->part[ax].output)
                    return fail(x.key + "." + s.name + "." + char('x' + ax) + ": wired from " + keyOf(a, s.part[ax].from) + " vs " +
                                keyOf(b, t->part[ax].from));
        }
        if (x.inputs.size() != y->inputs.size()) return fail(x.key + ": input count");
    }
    return true;
}

}  // namespace dx5
