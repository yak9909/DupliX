// DupliX 2 (design v5, 4.2, 5.1, 8, 9, 11): code -> graph. A call is a node, an argument a wire; an expression
// made of operators, math functions and input values (attributes, macros, time, variables) is one Expression node.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

#include "dxg5/eval_internal.h"
#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/viewparts.h"
#include "dxg5/xform.h"

namespace dx5 {

namespace {

struct Ref {
    uint32_t node = 0;
    int output = 0;
    Type type = Type::Float;
    bool field = false;
    bool constant = false;
    Value value;
    bool fromFormula = false;  // a formula or an attribute read (not a node call): may not go in a variable bare
    bool geo() const { return type == Type::Geometry; }
};

const char* kReaders[] = {"position", "rotation", "scale", "opacity", "source", "visible", "weight", "pick",
                          "index",    "id",       "count", "time",    "seed", "conv",
                          "world_position", "world_rotation", "world_scale"};
bool IsReader(const std::string& s)
{
    for (const char* r : kReaders)
        if (s == r) return true;
    return false;
}
Type ReaderType(const std::string& s, bool* field)
{
    *field = !(s == "count" || s == "time" || s == "seed");
    if (const BuiltinAttr* b = FindBuiltin(s)) return b->type;
    if (s == "time") return Type::Float;
    if (s == "conv") return Type::Xform;
    if (s == "world_position" || s == "world_scale") return Type::Vector;
    if (s == "world_rotation") return Type::Rotation;
    return Type::Int;  // index, id, count, seed
}

Value Dummy(Type t)
{
    switch (t) {
    case Type::Int: return Value::I(1);
    case Type::Bool: return Value::B(true);
    case Type::Vector: return Value::V({1, 1, 1});
    case Type::Rotation: return Value::R(Quat{});
    case Type::Xform: return Value::X(Mat4{});
    default: return Value::F(1);
    }
}

// attr("name"): how a formula reads a named attribute (design v5 8.3, 16 4)
std::unique_ptr<Expr> AttrCall(const std::string& name, Pos p)
{
    auto c = std::make_unique<Expr>();
    c->kind = Expr::Call, c->pos = p, c->text = "attr";
    auto s = std::make_unique<Expr>();
    s->kind = Expr::Str, s->pos = p, s->text = name;
    c->args.push_back(std::move(s));
    return c;
}

bool IsAttrCall(const Expr& e) { return e.kind == Expr::Call && e.text == "attr" && e.args.size() == 1 && e.args[0]->kind == Expr::Str && e.named.empty(); }

std::unique_ptr<Expr> Clone(const Expr& e)
{
    auto c = std::make_unique<Expr>();
    c->kind = e.kind, c->pos = e.pos, c->text = e.text, c->key = e.key, c->eachBody = e.eachBody;
    for (const auto& a : e.args) c->args.push_back(Clone(*a));
    for (const auto& a : e.named) c->named.emplace_back(a.first, Clone(*a.second));
    return c;
}

// the named attributes known on a geometry (design v5 4.2 (5)), with their types
using Attrs = std::map<std::string, Type>;

const Attrs& GroupAttrs(const std::string& type)
{
    static const std::map<std::string, Attrs> m = {
        {"grid", {{"ix", Type::Int}, {"iy", Type::Int}, {"u", Type::Float}, {"v", Type::Float}}},
        {"circle", {{"angle", Type::Float}, {"t", Type::Float}, {"normal", Type::Vector}}},
        {"line", {{"t", Type::Float}}},
    };
    static const Attrs none;
    auto it = m.find(type);
    return it == m.end() ? none : it->second;
}

struct Env {
    const Attrs* attrs = nullptr;  // the named attributes of the geometry a field here is evaluated over
    std::string lambda;            // inside (e) => ...: the parameter's name
};

struct EachBody {
    std::string key;
    Ref cur;  // the chain inside so far
    std::map<std::string, Ref> locals;
    Ref selection;
    bool hasSelection = false;
    int counter = 0;
};

class Lowerer {
public:
    Lowerer(const Graph& prev, std::vector<Diag>* errs, std::vector<Diag>* notes) : prev_(prev), errs_(errs), notes_(notes) {}

    bool Run(const Program& p, Graph* out)
    {
        // the user's groups first (design v5 12.1): in the order written, each may use only the ones before it
        for (const Stmt& s : p.stmts)
            if (s.kind == Stmt::Group) programGroups_.insert(s.names[0]);
        for (const Stmt& s : p.stmts)
            if (s.kind == Stmt::Group && !DefineGroup(s)) return false;
        if (!CheckPipes(p.stmts)) return false;
        AssignKeys(p.stmts);
        for (const Stmt& s : p.stmts) {
            if (s.kind == Stmt::Group) continue;
            if (!Top(s)) return false;
        }
        if (!ValidateReferences()) return false;
        Finish();
        *out = g_;
        return true;
    }

    // A user's group: its body lowered on its own (it sees its parameters only, and the groups before it).
    bool DefineGroup(const Stmt& s)
    {
        LabelStatement(0, s);
        const std::string& name = s.names[0];
        if (ReservedName(name)) return Err(s.pos, "a group cannot be named " + name + ": the name is taken by a node, a function or a formula");
        if (FindUserGroup(g_, name)) return Err(s.pos, "the group " + name + " is defined twice");
        static const Graph none;
        const UserGroup* old = FindUserGroup(prev_, name);
        const Graph& prevBody = old && old->body ? *old->body : none;
        Lowerer sub(prevBody, errs_, notes_);
        sub.g_.groups = g_.groups;
        sub.programGroups_ = programGroups_;
        sub.groupName_ = name;
        Graph body;
        NodeDef def;
        if (!sub.RunUserGroup(s, &body, &def)) {
            failed_ = true;
            return false;
        }
        body.groups = g_.groups;
        for (size_t i = 0; i < body.nodes.size(); ++i)
            if (body.nodes[i].type == "expr") WireExprMacros(body, body.nodes[i].id);
        CarryViewParts(prevBody, &body);
        UserGroup u;
        u.name = name;
        u.body = std::make_shared<Graph>(std::move(body));
        u.def = def;
        g_.groups.push_back(u);
        return true;
    }

    bool RunUserGroup(const Stmt& s, Graph* out, NodeDef* def)
    {
        inGroup_ = true, userGroup_ = true;
        std::vector<InputDef> ins;
        std::map<std::string, uint32_t> paramNode;
        std::string geoParam;
        for (const Param& prm : s.params) {
            Type t = WordType(prm.type);
            if (t == Type::Any && !prm.type.empty() && prm.type != "any")
                return Err(prm.pos, "unknown type '" + prm.type + "'");
            Value dflt = t == Type::Xform ? Value::X(Mat4{}) : Value::F(0);
            if (prm.dflt) {
                Value v;
                if (!EvalConst(*prm.dflt, &v)) return Err(prm.pos, "a parameter's default must be a number");
                dflt = v;
                if (prm.type.empty()) t = v.type;
            }
            if (t == Type::Any) t = Type::Float;
            if (t != Type::Geometry) {
                Value c;
                if (Convert(dflt, t, &c)) dflt = c;
            }
            InputDef in;
            in.name = prm.name, in.type = t, in.dflt = t == Type::Geometry ? Value{} : dflt, in.structural = prm.structural;
            in.softMin = 0, in.softMax = 100;
            ins.push_back(in);
            if (t == Type::Geometry && geoParam.empty()) geoParam = prm.name;
            const bool geo = t == Type::Geometry;
            const uint32_t id = NewNode(geo ? "param_geo" : "param", prm.name);
            g_.Find(id)->text = prm.name;
            paramNode[prm.name] = id;
            if (geo) {
                geoAttrs_[{id, 0}] = {};
                Bind(prm.name, Ref{id, 0, Type::Geometry});
            } else {
                Bind(prm.name, Ref{id, 0, t, false});  // single until known: structural ones are found after
            }
        }
        if (!CheckPipes(s.body)) return false;
        AssignKeys(s.body);
        for (const Stmt& b : s.body)
            if (!Top(b)) return false;
        const Node* ret = nullptr;
        for (const Node& n : g_.nodes)
            if (n.type == "group_output") ret = &n;
        if (!ret) return Err(s.pos, "a group must return something: return g");
        // a parameter that reaches a structural input (through value nodes) is structural (design v5 12)
        std::set<uint32_t> structural;
        std::function<void(uint32_t)> up = [&](uint32_t id) {
            if (!structural.insert(id).second) return;
            const Node* n = g_.Find(id);
            if (!n) return;
            for (const InputSlot& in : n->inputs)
                if (in.link.from) {
                    const Node* f = g_.Find(in.link.from);
                    if (f && !IsGeoType(*f)) up(in.link.from);
                }
        };
        for (const Node& n : g_.nodes) {
            const NodeDef* d = DefFor(g_, n.type);
            if (!d) continue;
            for (const InputSlot& in : n.inputs) {
                const int k = d->Input(in.name);
                if (k >= 0 && d->inputs[k].structural && in.link.from) up(in.link.from);
            }
        }
        for (InputDef& in : ins) {
            if (in.type == Type::Geometry) continue;
            if (structural.count(paramNode[in.name])) in.structural = true;
            if (in.structural && in.type == Type::Float) {
                in.type = Type::Int;
                in.dflt = Value::I(AsInt(in.dflt));
            }
            in.field = !in.structural;
            in.context = in.structural ? "" : (geoParam.empty() ? "make" : geoParam);
        }
        std::vector<OutputDef> outs;
        for (const InputSlot& in : ret->inputs) {
            const Node* f = in.link.from ? g_.Find(in.link.from) : nullptr;
            Type t = f ? OutputType(g_, *f, in.link.output) : Type::Float;
            if (f && IsGeoType(*f)) t = Type::Geometry;
            outs.push_back({in.name, t, t != Type::Geometry});
        }
        *def = UserGroupDef(s.names[0], ins, outs);
        if (!ValidateReferences()) return false;
        Finish();
        *out = g_;
        return true;
    }

    // A group's definition (design v5 6.1, 12): its parameters are param / param_geo nodes, `return` feeds an
    // output node.
    bool RunGroup(const Program& p, Graph* out, std::string* name)
    {
        if (p.stmts.size() != 1 || p.stmts[0].kind != Stmt::Group) return Err(Pos{}, "a group's code is one group { }");
        const Stmt& s = p.stmts[0];
        *name = s.names[0];
        inGroup_ = true;
        const NodeDef* def = FindDef(*name);
        for (const Param& prm : s.params) {
            const bool geo = prm.type == "geometry";
            // whether the parameter takes a field: the group's declared input (a structural one never does)
            const int di = def ? def->Input(prm.name) : -1;
            const bool field = di >= 0 ? def->inputs[di].field : !prm.structural;
            const uint32_t id = NewNode(geo ? "param_geo" : "param", prm.name);
            g_.Find(id)->text = prm.name;
            Type t = WordType(prm.type);
            if (t == Type::Any) t = Type::Float;
            if (geo) {
                geoAttrs_[{id, 0}] = {};
                Bind(prm.name, Ref{id, 0, Type::Geometry});
            } else {
                Ref r{id, 0, t, field};
                Bind(prm.name, r);
            }
        }
        if (!CheckPipes(s.body)) return false;
        AssignKeys(s.body);
        for (const Stmt& b : s.body)
            if (!Top(b)) return false;
        if (!g_.OutputNode()) return Err(s.pos, "a group must return its geometry");
        if (!ValidateReferences()) return false;
        Finish();
        *out = g_;
        return true;
    }

private:
    const Graph& prev_;
    std::vector<Diag>* errs_;
    std::vector<Diag>* notes_;
    Graph g_;
    std::map<std::string, Ref> vars_;
    std::vector<std::pair<std::string, Pos>> pickSources_;
    std::vector<std::pair<std::string, Pos>> numberingLevels_;
    std::map<std::pair<uint32_t, int>, Attrs> geoAttrs_;
    EachBody each_;
    Lowerer* enclosing_ = nullptr;
    std::vector<InputSlot> inletSlots_;
    bool failed_ = false;
    bool inGroup_ = false;
    bool userGroup_ = false;
    std::string groupName_;                 // inside a user's group: its name
    std::set<std::string> programGroups_;   // the groups the code defines (to tell recursion from a typo)

    const NodeDef* Def(const std::string& name) const { return DefFor(g_, name); }
    bool IsGeoType(const Node& n) const
    {
        const std::vector<OutputDef> o = OutputsOf(g_, n);
        return !o.empty() && o[0].type == Type::Geometry;
    }

    bool Err(Pos p, const std::string& m)
    {
        if (!failed_ && errs_) errs_->push_back({p, m});
        failed_ = true;
        return false;
    }
    void Note(Pos p, const std::string& m)
    {
        if (notes_) notes_->push_back({p, m});
    }

    uint32_t NewNode(const std::string& type, const std::string& key)
    {
        return AddNode(g_, type, key, 0, 0);
    }

    Attrs AttrsOf(const Ref& r) const
    {
        auto it = geoAttrs_.find({r.node, r.output});
        return it == geoAttrs_.end() ? Attrs{} : it->second;
    }

    uint32_t MacroNode(MacroKind kind, int k)
    {
        const std::string key = MacroCodeName(kind, k);
        const char* type = MacroDefFor(kind).nodeType;
        if (const Node* n = g_.FindKey(key))
            if (n->type == type && n->setting == k + 1) return n->id;
        return PlaceMacroNodeK(g_, kind, k, 0, 0);
    }

    // ---- names ----
    const Ref* Var(const std::string& name)
    {
        auto local = each_.locals.find(name);
        if (local != each_.locals.end()) return &local->second;
        auto bound = vars_.find(name);
        if (bound != vars_.end()) return &bound->second;
        const Ref* outer = enclosing_ ? enclosing_->Var(name) : nullptr;
        if (!outer) return nullptr;

        // The body reads the value at the point where it uses the inlet.
        const Ref source = *outer;
        std::string inlet = name;
        for (size_t suffix = 2; std::any_of(g_.inlets.begin(), g_.inlets.end(), [&](const InputDef& in) { return in.name == inlet; });
             ++suffix) inlet = name + "_" + std::to_string(suffix);
        InputDef def;
        def.name = inlet, def.type = source.type, def.field = source.field;
        def.softMin = 0, def.softMax = 100;
        if (source.field) def.context = "geometry";
        if (source.constant) def.dflt = source.value;
        else if (source.type == Type::Rotation) def.dflt = Value::R(Quat{});
        else if (source.type == Type::Xform) def.dflt = Value::X(Mat4{});
        else Convert(Value::F(0), source.type, &def.dflt);
        g_.inlets.push_back(def);
        InputSlot slot;
        slot.name = inlet, slot.value = def.dflt, slot.link = {source.node, source.output};
        inletSlots_.push_back(slot);

        const uint32_t id = NewNode(source.geo() ? "param_geo" : "param", inlet);
        g_.Find(id)->text = inlet;
        if (source.geo()) geoAttrs_[{id, 0}] = enclosing_->AttrsOf(source);
        return &vars_.emplace(name, Ref{id, 0, source.type, source.field}).first->second;
    }

    // Type of a name inside a formula; false if unknown. `input` is set when it reads a variable (an input).
    bool NameType(const std::string& s, const Env& env, Type* t, bool* field, bool* input, Pos pos)
    {
        *input = false;
        if (const Ref* r = Var(s)) {
            if (r->geo()) return Err(pos, "'" + s + "' is a geometry, not a value");
            *t = r->type, *field = r->field, *input = true;
            return true;
        }
        if (s == "true" || s == "false") return *t = Type::Bool, *field = false, true;
        MacroKind kind;
        if (MacroName(s, &kind)) return *t = MacroDefFor(kind).type, *field = false, true;
        if (IsReader(s)) {
            *t = ReaderType(s, field);
            if (!env.lambda.empty() && *field)
                return Err(pos, "inside (" + env.lambda + ") => write " + env.lambda + "." + s);
            return true;
        }
        if (env.attrs) {
            auto a = env.attrs->find(s);
            if (a != env.attrs->end()) {
                if (!env.lambda.empty()) return Err(pos, "inside (" + env.lambda + ") => write " + env.lambda + "." + s);
                *t = a->second, *field = true;
                return true;
            }
        }
        return Err(pos, "unknown name '" + s + "'");
    }

    bool Pure(const Expr& e, const Env& env)
    {
        switch (e.kind) {
        case Expr::Num:
        case Expr::Name: return true;
        case Expr::Unary:
        case Expr::Binary:
        case Expr::Cond:
            for (const auto& a : e.args)
                if (!Pure(*a, env)) return false;
            return true;
        case Expr::Call:
            if (!env.lambda.empty() && e.args.size() == 1 && e.named.empty() && e.args[0]->kind == Expr::Name &&
                e.args[0]->text == env.lambda && Var(e.text))
                return true;  // p(e)
            if (!IsMathFunction(e.text) || !e.named.empty()) return false;
            for (const auto& a : e.args)
                if (!Pure(*a, env)) return false;
            return true;
        case Expr::Member:
            if (e.args[0]->kind == Expr::Name && (e.args[0]->text == "parent" || e.args[0]->text == env.lambda)) return true;
            if (e.text == "x" || e.text == "y" || e.text == "z") return Pure(*e.args[0], env);
            return false;
        default: return false;
        }
    }

    // ---- values ----
    // Rewrites a pure formula for an Expression node: variables become inputs, node calls inside become inputs
    // _1, _2, ...; returns the static type.
    struct Formula {
        uint32_t node = 0;
        std::map<std::string, Ref> inputs;
        int next = 1;
        bool field = false;
        bool names = false;
    };

    // A part that is a node of its own (a node call, a member of one, a string, a lambda), not a formula to go into.
    bool Atomic(const Expr& e, const Env& env)
    {
        if (IsAttrCall(e)) return false;
        switch (e.kind) {
        case Expr::Num:
        case Expr::Name:
        case Expr::Unary:
        case Expr::Binary:
        case Expr::Cond: return false;
        case Expr::Call:
            if (!env.lambda.empty() && e.args.size() == 1 && e.named.empty() && e.args[0]->kind == Expr::Name &&
                e.args[0]->text == env.lambda && Var(e.text))
                return false;
            return !(IsMathFunction(e.text) && e.named.empty());
        case Expr::Member:
            if (e.args[0]->kind == Expr::Name && (e.args[0]->text == "parent" || e.args[0]->text == env.lambda)) return false;
            if (e.args[0]->kind == Expr::Call && e.args[0]->text == "separate_xyz") return true;
            return !(e.text == "x" || e.text == "y" || e.text == "z");
        default: return true;
        }
    }

    bool Rewrite(const Expr& e, const Env& env, const std::string& key, Formula& f, std::unique_ptr<Expr>* out, Type* type)
    {
        if (Atomic(e, env)) {
            const std::string in = "_" + std::to_string(f.next++);
            Ref r;
            if (!Value_(e, key + "." + in, env, &r)) return false;
            if (r.geo()) return Err(e.pos, "a geometry cannot be used in a formula");
            f.names = true;
            f.field |= r.field;
            *type = r.type;
            if (r.constant) {
                // a constant from a node-free call (cannot happen for impure, but keep it exact)
                auto c = std::make_unique<Expr>();
                c->kind = Expr::Num, c->pos = e.pos, c->text = r.value.type == Type::Int ? std::to_string(r.value.i) : Num(AsFloat(r.value));
                *out = std::move(c);
                return true;
            }
            f.inputs[in] = r;
            auto n = std::make_unique<Expr>();
            n->kind = Expr::Name, n->pos = e.pos, n->text = in;
            *out = std::move(n);
            return true;
        }
        auto c = std::make_unique<Expr>();
        c->kind = e.kind, c->pos = e.pos, c->text = e.text;
        switch (e.kind) {
        case Expr::Num:
            *type = NumberValue(e.text).type;
            *out = std::move(c);
            return true;
        case Expr::Name: {
            bool field = false, input = false;
            if (!NameType(e.text, env, type, &field, &input, e.pos)) return false;
            if (input) f.inputs[e.text] = *Var(e.text);
            if (e.text != "true" && e.text != "false") f.names = true;
            f.field |= field;
            if (!input && !IsReader(e.text) && !MacroName(e.text) && e.text != "true" && e.text != "false") {
                *out = AttrCall(e.text, e.pos);
                return true;
            }
            *out = std::move(c);
            return true;
        }
        case Expr::Member: {
            const Expr& b = *e.args[0];
            if (b.kind == Expr::Name && b.text == env.lambda && !env.lambda.empty()) {
                // e.position -> position (the formula is read where it is used)
                bool field = true;
                *type = IsReader(e.text) ? ReaderType(e.text, &field) : (env.attrs && env.attrs->count(e.text) ? env.attrs->at(e.text) : Type::Any);
                f.field |= field, f.names = true;
                if (!IsReader(e.text)) {
                    *out = AttrCall(e.text, e.pos);
                    return true;
                }
                c->kind = Expr::Name;
                *out = std::move(c);
                return true;
            }
            if (b.kind == Expr::Name && (b.text == "parent" || (b.text == "world" && IsReader("world_" + e.text)))) {
                bool field = true;
                *type = b.text == "world" ? ReaderType("world_" + e.text, &field) : Type::Any;
                f.field = true, f.names = true;
                c->args.push_back(Clone(b));
                *out = std::move(c);
                return true;
            }
            if (b.kind == Expr::Name) {
                Ref o;
                if (const Ref* v = Var(b.text))
                    if (ExprOutput(*v, e.text, &o) || GroupOutput(*v, e.text, &o)) {
                        const std::string in = b.text + "_" + e.text;
                        f.inputs[in] = o;
                        f.field |= o.field, f.names = true;
                        *type = o.type;
                        c->kind = Expr::Name, c->text = in;
                        *out = std::move(c);
                        return true;
                    }
            }
            std::unique_ptr<Expr> a;
            Type at;
            if (!Rewrite(b, env, key, f, &a, &at)) return false;
            if (!IsXYZ(at) && at != Type::Any) return Err(e.pos, "." + e.text + " needs a float3");
            *type = Type::Float;
            c->args.push_back(std::move(a));
            *out = std::move(c);
            return true;
        }
        case Expr::Call:
            if (e.text == "quat") {
                Value v;
                if (!EvalConst(e, &v)) return Err(e.pos, "quat needs four constant components and nonzero length");
                *type = v.type;
                *out = Clone(e);
                return true;
            }
            if (IsAttrCall(e)) {
                *type = env.attrs && env.attrs->count(e.args[0]->text) ? env.attrs->at(e.args[0]->text) : Type::Any;
                f.field = true, f.names = true;
                *out = Clone(e);
                return true;
            }
            if (!env.lambda.empty() && Var(e.text) && e.args.size() == 1 && e.args[0]->kind == Expr::Name && e.args[0]->text == env.lambda) {
                // p(e): the function in p, read here
                c->kind = Expr::Name;
                f.inputs[e.text] = *Var(e.text);
                f.field |= Var(e.text)->field, f.names = true;
                *type = Var(e.text)->type;
                *out = std::move(c);
                return true;
            }
            [[fallthrough]];
        default: {
            std::vector<Value> dummies;
            for (const auto& a : e.args) {
                std::unique_ptr<Expr> r;
                Type t;
                if (!Rewrite(*a, env, key, f, &r, &t)) return false;
                dummies.push_back(Dummy(t));
                c->args.push_back(std::move(r));
            }
            const std::string op = e.kind == Expr::Call ? e.text : e.kind == Expr::Cond ? "switch" : OpName(e.text, e.kind == Expr::Unary);
            Value res;
            std::string err;
            if (!MathOp(op, dummies.data(), (int)dummies.size(), &res, &err)) return Err(e.pos, err);
            *type = res.type;
            *out = std::move(c);
            return true;
        }
        }
    }

    // r.<name> where r is a group or a Decompose node.
    bool GroupOutput(const Ref& v, const std::string& name, Ref* r) const
    {
        if (v.constant || !v.node) return false;
        const Node* n = g_.Find(v.node);
        if (!n || (n->type != "decompose" && n->type != "separate_xyz" && !FindUserGroup(g_, n->type))) return false;
        const std::vector<OutputDef> outs = OutputsOf(g_, *n);
        for (size_t k = 0; k < outs.size(); k++)
            if (outs[k].name == name) {
                *r = v;
                r->output = (int)k, r->type = n->type == "separate_xyz" ? v.type : outs[k].type, r->constant = false;
                r->field = (n->type == "decompose" || n->type == "separate_xyz") ? v.field : outs[k].field;
                return true;
            }
        return false;
    }

    // v.<name> where v is an Expression node with an output of that name (design v5 8.3)
    bool ExprOutput(const Ref& v, const std::string& name, Ref* r) const
    {
        if (v.constant || !v.node) return false;
        const Node* n = g_.Find(v.node);
        if (!n || n->type != "expr") return false;
        const std::vector<OutputDef> outs = OutputsOf(g_, *n);
        for (size_t k = 0; k < outs.size(); k++)
            if (outs[k].name == name) {
                *r = v;
                r->output = (int)k;
                return true;
            }
        return false;
    }

    // expr(k: 3) { x = ...; y = ... }: one Expression node (design v5 8.3). The arguments are its inputs; names in the
    // lines are the arguments, the fixed list, attr("..."), the earlier lines, the statements' variables (wired in
    // as inputs) or the named attributes known here (read as attr("...")); anything else is an error.
    bool ExprBlock(const Expr& e, const std::string& key, const Env& env, Ref* r)
    {
        const Expr* body = nullptr;
        std::vector<Pos> starts;  // where each line of the body starts in the code
        for (const auto& a : e.named) {
            if (a.first == "{}") body = a.second.get();
            if (a.first == "{}pos") {
                const std::string& t = a.second->text;
                for (size_t k = 0; k < t.size();) {
                    size_t c = t.find(',', k);
                    if (c == std::string::npos) c = t.size();
                    const std::string one = t.substr(k, c - k);
                    const size_t colon = one.find(':');
                    if (colon != std::string::npos) starts.push_back({std::atoi(one.c_str()), std::atoi(one.c_str() + colon + 1)});
                    k = c + 1;
                }
            }
        }
        if (!body) return Err(e.pos, "expr(...) needs its formula: expr(...) { x = ... }");
        if (!e.args.empty()) return Err(e.pos, "expr(...) takes its inputs by name: expr(k: 3) { ... }");
        // a position in the body's text (line, column) as a position in the code
        auto at = [&](int line, int col) -> Pos {
            if (line < 1 || line > (int)starts.size()) return body->pos;
            const Pos s = starts[line - 1];
            return {s.line, s.col + std::max(0, col - 1)};
        };
        std::vector<FormulaLine> lines;
        Diag d;
        if (!ParseFormula(body->text, &lines, &d)) return Err(at(d.pos.line, d.pos.col), d.msg);
        int lineNo = 0;  // the line being read (errors inside it are reported at its start)
        const uint32_t id = NewNode("expr", key);
        const std::string nkey = g_.Find(id)->key;
        std::map<std::string, Ref> ins;
        bool field = false;
        for (const auto& a : e.named) {
            if (a.first == "{}" || a.first == "{}pos") continue;
            Ref v;
            if (!Value_(*a.second, nkey + "." + a.first, env, &v)) return false;
            if (v.geo()) return Err(a.second->pos, "a geometry cannot be an Expression's input");
            ins[a.first] = v;
            field |= v.field;
        }
        std::set<std::string> earlier;
        int randoms = 0;
        std::function<bool(Expr&)> walk = [&](Expr& x) -> bool {
            switch (x.kind) {
            case Expr::Name: {
                const std::string s = x.text;
                if (ins.count(s) || earlier.count(s)) return true;
                if (IsFormulaBuiltinName(s)) {
                    field |= !(s == "true" || s == "false" || s == "count" || s == "time" || s == "seed" || MacroName(s));
                    return true;
                }
                if (const Ref* v = Var(s)) {
                    if (v->geo()) return Err(at(lineNo, 1), "'" + s + "' is a geometry, not a value");
                    ins[s] = *v;
                    field |= v->field;
                    return true;
                }
                bool known = env.attrs && env.attrs->count(s);
                // a statement's own expr { } is read where it is used: a name some geometry above has is taken
                if (!env.attrs)
                    for (const auto& kv : geoAttrs_) known |= kv.second.count(s) > 0;
                if (known) {
                    x = std::move(*AttrCall(s, x.pos));
                    field = true;
                    return true;
                }
                return Err(at(lineNo, 1), "unknown name '" + s + "' in expr { }");
            }
            case Expr::Member:
                if (x.args[0]->kind == Expr::Name && (x.args[0]->text == "parent" || x.args[0]->text == "world")) {
                    field = true;
                    return true;
                }
                return walk(*x.args[0]);
            case Expr::Call:
                if (IsAttrCall(x)) {
                    field = true;
                    return true;
                }
                if (x.text == "random" && x.args.empty()) {
                    bool has = false;
                    for (const auto& a : x.named) has |= a.first == "salt";
                    if (!has) {
                        char b[32];
                        std::snprintf(b, sizeof(b), "0x%llx",
                                      (unsigned long long)(((HashStr(nkey) + 0x9E3779B97F4A7C15ull * (uint64_t)++randoms) >> 20) & 0xffffffull));
                        auto n = std::make_unique<Expr>();
                        n->kind = Expr::Num, n->pos = x.pos, n->text = b;
                        x.named.emplace_back("salt", std::move(n));
                    }
                    field = true;
                    return true;
                }
                if (!IsMathFunction(x.text) || !x.named.empty()) return Err(at(lineNo, 1), x.text + "() cannot be in a formula (use a node and wire it in)");
                break;
            case Expr::Str:
            case Expr::Lambda:
            case Expr::MemberExpr: return Err(at(lineNo, 1), "not a formula");
            default: break;
            }
            for (auto& a : x.args)
                if (!walk(*a)) return false;
            return true;
        };
        std::string text;
        for (FormulaLine& l : lines) {
            lineNo++;
            std::unique_ptr<Expr> c = Clone(*l.expr);
            if (!walk(*c)) return false;
            earlier.insert(l.name);
            if (!text.empty()) text += "\n";
            text += (lines.size() == 1 && l.name == "value") ? PrintExpr(*c) : l.name + " = " + PrintExpr(*c);
        }
        Node* n = g_.Find(id);
        n->text = text;
        const FormulaSockets fs = ReadFormula(text);
        for (const std::string& name : fs.inputs) {
            if (MacroName(name) && !ins.count(name)) continue;  // wired to its Macro node at the end
            InputSlot s;
            s.name = name;
            s.value = Value::F(0);
            auto it = ins.find(name);
            if (it != ins.end()) {
                if (it->second.constant) s.value = it->second.value;
                else s.link = {it->second.node, it->second.output};
            }
            n->inputs.push_back(s);
        }
        for (const auto& kv : ins)
            if (!n->In(kv.first)) Note(e.pos, "expr input '" + kv.first + "' is not used in its formula");
        r->node = id, r->output = 0, r->type = Type::Any, r->field = field, r->fromFormula = false, r->constant = false;
        return true;
    }

    bool ReaderNode(const std::string& s, const std::string& key, Ref* r)
    {
        bool field = false;
        const Type t = ReaderType(s, &field);
        const std::string type = s == "pick" || s == "scale" ? "read_" + s : s;
        r->node = NewNode(type, key);
        r->output = 0, r->type = t, r->field = field, r->fromFormula = field;
        return true;
    }

    // Any value expression -> a Ref (a node's output, or a constant).
    bool Value_(const Expr& e, const std::string& key, const Env& env, Ref* r)
    {
        if (e.kind == Expr::Num) {
            r->constant = true, r->value = NumberValue(e.text), r->type = r->value.type;
            return true;
        }
        if (e.kind == Expr::Str) return Err(e.pos, "a string is only a name (store, attr)");
        if (e.kind == Expr::Lambda) return Err(e.pos, "put (e) => ... in a variable of its own");
        if (e.kind == Expr::MemberExpr) return Err(e.pos, "write b = g.(...) on its own line");
        if (e.kind == Expr::Name) {
            const std::string& s = e.text;
            if (const Ref* v = Var(s)) return *r = *v, true;
            if (s == "true" || s == "false") return r->constant = true, r->value = Value::B(s == "true"), r->type = Type::Bool, true;
            MacroKind kind;
            int k = 0;
            if (MacroName(s, &kind, &k)) {
                r->node = MacroNode(kind, k), r->output = 0, r->type = MacroDefFor(kind).type, r->field = false;
                return true;
            }
            if (IsReader(s)) {
                bool field = false;
                ReaderType(s, &field);
                if (!env.lambda.empty() && field) return Err(e.pos, "inside (" + env.lambda + ") => write " + env.lambda + "." + s);
                return ReaderNode(s, key, r);
            }
            if (env.attrs && env.attrs->count(s)) {
                if (!env.lambda.empty()) return Err(e.pos, "inside (" + env.lambda + ") => write " + env.lambda + "." + s);
                r->node = NewNode("attr", key);
                g_.Find(r->node)->text = s;
                r->type = env.attrs->at(s), r->field = true, r->fromFormula = true;
                return true;
            }
            return Err(e.pos, "unknown name '" + s + "'");
        }
        if (e.kind == Expr::Call && e.text == "expr") return ExprBlock(e, key, env, r);
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name)
            if (const Ref* v = Var(e.args[0]->text))
                if (ExprOutput(*v, e.text, r) || GroupOutput(*v, e.text, r)) return true;
        // world.position / rotation / scale: the World readers (design v5 20.4.2)
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name && e.args[0]->text == "world" && !Var("world") &&
            IsReader("world_" + e.text)) {
            if (!env.lambda.empty()) return Err(e.pos, "inside (" + env.lambda + ") => write " + env.lambda + ".world." + e.text);
            return ReaderNode("world_" + e.text, key, r);
        }
        if (e.kind == Expr::Call && !IsMathFunction(e.text) && (Def(e.text) || programGroups_.count(e.text) || e.text == groupName_)) return Call(e, key, env, r);
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Call && !IsMathFunction(e.args[0]->text)) {
            const Expr& call = *e.args[0];
            const NodeDef* d = Def(call.text);
            if (d && d->name == "at") return Call(call, key, env, r, e.text);
            if (d) {
                if (!Call(call, key, env, r)) return false;
                const int o = d->Output(e.text);
                if (o < 0) return Err(e.pos, call.text + " has no output '" + e.text + "'");
                const bool field = r->field;
                r->output = o;
                if (d->name != "separate_xyz") r->type = d->outputs[o].type;
                r->field = (d->name == "decompose" || d->name == "separate_xyz") ? field : d->outputs[o].field;
                return true;
            }
        }
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name) {
            const Ref* v = Var(e.args[0]->text);
            if (v && v->geo()) return Err(e.pos, "write " + e.args[0]->text + "." + e.text + " on its own line: b = " + e.args[0]->text + "." + e.text);
        }
        if (e.kind == Expr::Call && !IsMathFunction(e.text) && !Pure(e, env)) return Err(e.pos, "unknown function '" + e.text + "'");
        // a formula hands an atom straight back here (Rewrite -> Value_): none of the above read it, so nothing does
        // (12/01: `q.index` with no statement making q looped until the stack overflowed)
        if (Atomic(e, env)) {
            if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name && !Var(e.args[0]->text))
                return Err(e.pos, "unknown name '" + e.args[0]->text + "'");
            if (e.kind == Expr::Member) return Err(e.pos, "cannot read ." + e.text + " here");
            if (e.kind == Expr::Str) return Err(e.pos, "a text is not a value here");
            return Err(e.pos, "not a value");
        }
        // a formula
        Formula f;
        std::unique_ptr<Expr> rw;
        Type t;
        if (!Rewrite(e, env, key, f, &rw, &t)) return false;
        if (!f.names && f.inputs.empty()) {
            Value v;
            if (EvalConst(*rw, &v)) {
                r->constant = true, r->value = v, r->type = v.type;
                return true;
            }
        }
        if (IsAttrCall(*rw) && f.inputs.empty()) {
            r->node = NewNode("attr", key);
            g_.Find(r->node)->text = rw->args[0]->text;
            r->type = t, r->field = true, r->fromFormula = true;
            return true;
        }
        if (rw->kind == Expr::Name && f.inputs.empty()) {
            // (e) => e.position is the Position node; (e) => e.ix reads the attribute
            if (IsReader(rw->text)) return ReaderNode(rw->text, key, r);
            if (!MacroName(rw->text) && rw->text != "true" && rw->text != "false") {
                r->node = NewNode("attr", key);
                g_.Find(r->node)->text = rw->text;
                r->type = t, r->field = true, r->fromFormula = true;
                return true;
            }
        }
        r->node = NewNode("expr", key);
        Node* n = g_.Find(r->node);
        n->text = PrintExpr(*rw);
        for (const auto& in : f.inputs) {
            InputSlot s;
            s.name = in.first;
            s.link = {in.second.node, in.second.output};
            if (in.second.constant) s.link = {}, s.value = in.second.value;
            g_.Find(r->node)->inputs.push_back(s);
        }
        r->output = 0, r->type = t, r->field = f.field, r->fromFormula = true;
        return true;
    }

    bool GeoArg(const Expr& e, const std::string& key, Ref* r)
    {
        if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name)
            if (const Ref* v = Var(e.args[0]->text))
                if (GroupOutput(*v, e.text, r)) {
                    if (!r->geo()) return Err(e.pos, e.args[0]->text + "." + e.text + " is a value, a Geometry is wanted");
                    return true;
                }
        if (e.kind == Expr::Name) {
            const Ref* v = Var(e.text);
            if (!v) return Err(e.pos, "unknown name '" + e.text + "'");
            if (!v->geo()) return Err(e.pos, "type mismatch: '" + e.text + "' is a " + TypeName(v->type) + ", a Geometry is wanted");
            *r = *v;
            return true;
        }
        if (e.kind == Expr::Call && (Def(e.text) || programGroups_.count(e.text) || e.text == groupName_)) {
            Env none;
            if (!Call(e, key, none, r)) return false;
            if (!r->geo()) return Err(e.pos, "type mismatch: " + e.text + "() gives a " + TypeName(r->type) + ", a Geometry is wanted");
            return true;
        }
        return Err(e.pos, "type mismatch: a Geometry is wanted");
    }

    // A node call. `atMember`: at(h, i).<name> reads <name> on h.
    bool Call(const Expr& e, const std::string& key, const Env& env, Ref* r, const std::string& atMember = "")
    {
        if (e.text == "expr") return ExprBlock(e, key, env, r);
        if (e.text == "each") {
            const Expr* input = FirstGeoArg(e);
            if (!input || !e.eachBody) return Err(e.pos, "write geometry |> each { ... }");
            Ref geo;
            if (!GeoArg(*input, key + "_geometry", &geo)) return false;
            std::string want = e.key.empty() ? key : e.key;
            if (e.key.empty())
                if (auto it = keys_.find(&e); it != keys_.end()) want = it->second;
            const Expr* level = nullptr;
            for (const auto& arg : e.named)
                if (arg.first == "level") level = arg.second.get();
            return LowerEach(*e.eachBody, geo, UniqueKey(g_, want), level, r);
        }
        if (!groupName_.empty() && e.text == groupName_) return Err(e.pos, "a group cannot call itself: " + e.text + "()");
        const NodeDef* d = Def(e.text);
        if (!d && programGroups_.count(e.text))
            return Err(e.pos, "the group " + e.text + " is used before it is defined (a group may not call a group that calls it)");
        if (!d) return Err(e.pos, "unknown function '" + e.text + "'");
        if (d->name == "output") {
            if (g_.OutputNode()) return Err(e.pos, "only one Output");
        }
        // a |> f(...): a goes to f's first geometry input (design v5 20.5.3)
        const Expr* piped = nullptr;
        for (const auto& a : e.named)
            if (a.first == "|>") piped = a.second.get();
        const int pipeInput = d->FirstGeometryInput();
        const int excluded = piped ? pipeInput : d->PipeOnlyInput();
        if (piped && (pipeInput < 0 || d->name == "capture"))
            return Err(e.pos, "this function takes no geometry: " + e.text + "() cannot follow |>");
        // the key: kind#key, else the one chosen for the chain's stage (AssignKeys), else the caller's
        std::string want = key;
        if (!e.key.empty()) want = e.key;
        else if (auto it = keys_.find(&e); it != keys_.end()) want = it->second;
        const uint32_t id = NewNode(d->name, UniqueKey(g_, want));
        const std::string nkey = g_.Find(id)->key;
        if (nkey != want && (!e.key.empty() || keys_.count(&e))) Note(e.pos, "names overlapped; the key was changed: " + want + " -> " + nkey);
        // the arguments to inputs
        std::vector<std::pair<int, const Expr*>> args;
        size_t pos = 0;
        if (piped) args.push_back({pipeInput, piped});
        for (const auto& a : e.args) {
            if (a->kind == Expr::Str && d->text == "name") {
                g_.Find(id)->text = a->text;
                continue;
            }
            if (static_cast<int>(pos) == excluded) ++pos;
            if (pos >= d->inputs.size()) return Err(a->pos, e.text + "() takes " + std::to_string(d->inputs.size()) + " arguments");
            args.push_back({(int)pos++, a.get()});
        }
        std::vector<std::pair<std::string, const Expr*>> disabled;
        std::vector<std::pair<std::string, const Expr*>> scope;  // level: space: within: levels: (design v5 20.4)
        std::vector<std::pair<std::string, const Expr*>> parts;  // a vector input's components
        for (const auto& a : e.named) {
            if (a.first == "|>") continue;
            if (a.first == "level" || a.first == "space" || a.first == "within" || a.first == "levels" ||
                (a.first == "from" && d->name == "pick")) {
                scope.push_back({a.first, a.second.get()});
                continue;
            }
            if (a.first.size() > 1 && a.first[0] == '_' && IsMathFamily(g_.Find(id)->type)) {
                disabled.push_back({a.first.substr(1), a.second.get()});
                continue;
            }
            if (a.first == "salt" && d->name == "random") {
                Value v;
                if (!EvalConst(*a.second, &v)) return Err(a.second->pos, "salt must be a number");
                g_.Find(id)->salt = (uint64_t)AsInt(v);
                continue;
            }
            if (a.first == "name" && d->text == "name" && a.second->kind == Expr::Str) {
                g_.Find(id)->text = a.second->text;
                continue;
            }
            if ((a.first == "rows" || a.first == "keys") && d->name == "weighted_random") {
                if (a.second->kind != Expr::Str) return Err(a.second->pos, a.first + " is a string (\"1 2-4 0\")");
                Node* w = g_.Find(id);
                w->text = WithTextPart(w->text, a.first, a.second->text);
                continue;
            }
            if (a.first == "op" && d->setting == "op" && a.second->kind == Expr::Str) {
                const std::string& o = a.second->text;
                g_.Find(id)->setting = o == "min" ? 1 : o == "max" ? 2 : o == "mean" ? 3 : 0;
                continue;
            }
            const std::string& name = a.first;
            int k = d->Input(name);
            if (k < 0 && name == "geometry") k = d->PipeOnlyInput();
            if (k < 0) return Err(a.second->pos, e.text + "() has no input '" + a.first + "'");
            for (const auto& x : args)
                if (x.first == k) return Err(a.second->pos, "'" + a.first + "' is given twice");
            args.push_back({k, a.second.get()});
        }
        if (d->name == "weighted_random") g_.Find(id)->text = WithoutDefaultKeys(g_.Find(id)->text);
        if (d->name == "at" && !atMember.empty()) {
            bool given = false;
            for (const auto& x : args) given |= x.first == 2;
            if (given) return Err(e.pos, "at(h, i, value).name: give the value once");
        }
        // geometry inputs first: the fields of the others are evaluated over them
        std::map<std::string, Ref> geos;
        for (const auto& x : args) {
            const InputDef& in = d->inputs[x.first];
            if (in.type != Type::Geometry) continue;
            Ref gr;
            if (!GeoArg(*x.second, nkey + "_" + in.name, &gr)) return false;
            geos[in.name] = gr;
            g_.Find(id)->In(in.name)->link = {gr.node, gr.output};
        }
        Type outType = d->outputs.empty() ? Type::Float : d->outputs[0].type;
        Type storedType = Type::Any;
        bool argField = false;  // a pure function (affine, decompose) varies per element only when an argument does
        for (const auto& x : args) {
            const InputDef& in = d->inputs[x.first];
            if (in.type == Type::Geometry) continue;
            Env sub = env;
            Attrs ctxAttrs;
            if (in.context == "make") {
                sub.attrs = nullptr;
            } else if (!in.context.empty()) {
                auto gi = geos.find(in.context);
                if (gi != geos.end()) ctxAttrs = AttrsOf(gi->second);
                sub.attrs = &ctxAttrs;
            }
            if (!in.context.empty()) sub.lambda.clear();
            // A nonconstant XYZ constructor can form an adapter on a three-component input.
            if (in.HasXYZComponents() && in.dims == 3 && x.second->kind == Expr::Call &&
                x.second->text == "vec" &&
                x.second->args.size() == 3 && x.second->named.empty()) {
                // each component a number, a macro or a variable (Rack design 6.6); other formulas stay an Expression
                auto simple = [&](const Expr& c) {
                    if (c.kind == Expr::Num) return true;
                    if (c.kind == Expr::Unary && c.args.size() == 1 && c.args[0]->kind == Expr::Num) return true;
                    if (c.kind != Expr::Name) return false;
                    MacroKind kind;
                    if (MacroName(c.text, &kind)) return !IsMacro3(kind);
                    const Ref* r = Var(c.text);
                    return r && !r->geo();
                };
                Value cv;
                if (!EvalConst(*x.second, &cv) && simple(*x.second->args[0]) && simple(*x.second->args[1]) && simple(*x.second->args[2])) {
                    auto constantAngle = [&](int axis) {
                        const Expr& c = *x.second->args[axis];
                        Value value;
                        if (EvalConst(c, &value)) return AsFloat(value);
                        const Ref* r = Var(c.text);
                        return r && r->constant ? AsFloat(r->value) : 0.0;
                    };
                    // Quaternion defaults use canonical Euler angles. Keep a whole float3 if
                    // converting its constant axes to that form would change a wired rotation.
                    if (in.type != Type::Rotation || FitsRotationAdapter(constantAngle(1), constantAngle(2))) {
                        for (int a = 0; a < 3; a++) parts.push_back({in.name + "." + char('x' + a), x.second->args[a].get()});
                        continue;
                    }
                }
            }
            Ref v;
            if (!Value_(*x.second, nkey + "." + in.name, sub, &v)) return false;
            if (v.geo()) return Err(x.second->pos, "type mismatch: " + in.name + " wants " + TypeName(in.type) + ", got a Geometry");
            if (!TypeFits(v.type, in.type))
                return Err(x.second->pos, "type mismatch: " + in.name + " wants " + TypeName(in.type) + ", got " + TypeName(v.type));
            if (v.field && (in.structural || !in.field)) return Err(x.second->pos, in.name + " cannot vary per element");
            argField |= v.field;
            InputSlot* s = g_.Find(id)->In(in.name);
            if (v.constant) {
                Value c;
                if (!Convert(v.value, in.type, &c)) c = v.value;
                s->value = c;
            } else {
                s->link = {v.node, v.output};
            }
            if (in.name == "value") storedType = v.type;
            if (in.type == Type::Any && (d->name == "at" || d->name == "accumulate" || d->name == "capture" || d->name == "reduce") &&
                in.name == "value")
                outType = v.type;
        }
        std::map<std::string, Vec3> rotationParts;
        for (const auto& x : parts) {
            std::string base;
            int axis = -1;
            PartName(x.first, &base, &axis);
            const int k = d->Input(base);
            if (k < 0 || !d->inputs[k].HasXYZComponents()) return Err(x.second->pos, e.text + "() has no input '" + x.first + "'");
            const InputDef& in = d->inputs[k];
            Env sub = env;
            Attrs ctxAttrs;
            if (in.context == "make") {
                sub.attrs = nullptr;
            } else if (!in.context.empty()) {
                auto gi = geos.find(in.context);
                if (gi != geos.end()) ctxAttrs = AttrsOf(gi->second);
                sub.attrs = &ctxAttrs;
            }
            if (!in.context.empty()) sub.lambda.clear();
            Ref v;
            if (!Value_(*x.second, nkey + "." + x.first, sub, &v)) return false;
            if (!TypeFits(v.type, Type::Float))
                return Err(x.second->pos, "type mismatch: " + x.first + " wants a number, got " + TypeName(v.type));
            if (v.field && (in.structural || !in.field)) return Err(x.second->pos, x.first + " cannot vary per element");
            argField |= v.field;
            InputSlot* s = g_.Find(id)->In(base);
            if (in.type == Type::Rotation) {
                // Compose the default quaternion after collecting all three angles.
                Vec3& angles = rotationParts.try_emplace(base, XYZComponents(s->value)).first->second;
                (axis == 0 ? angles.x : axis == 1 ? angles.y : angles.z) = v.constant ? AsFloat(v.value) : 0;
            }
            if (v.constant) {
                if (in.type != Type::Rotation) {
                    const double c = AsFloat(v.value);
                    SetXYZComponent(s->value, axis, in.structural ? (double)RoundHalfAway(c) : c);
                }
                s->part[axis] = {};
            } else {
                s->part[axis] = {v.node, v.output};
                s->link = {};
            }
        }
        for (const auto& [input, angles] : rotationParts) {
            InputSlot* s = g_.Find(id)->In(input);
            s->value = Value::R(QuatXYZ(angles.x, angles.y, angles.z));
        }
        for (const auto& x : disabled) {
            InputSlot* s = g_.Find(id)->In(x.first);
            if (!s) return Err(x.second->pos, e.text + "() has no input '" + x.first + "'");
            Ref v;
            if (!Value_(*x.second, nkey + "." + x.first, env, &v)) return false;
            if (v.constant) s->value = v.value;
            else s->link = {v.node, v.output};
        }
        if (d->name == "at" && !atMember.empty()) {
            // the attribute read over h
            Env sub;
            Attrs ctxAttrs;
            auto gi = geos.find("geometry");
            if (gi == geos.end()) return Err(e.pos, "at() needs a geometry");
            ctxAttrs = AttrsOf(gi->second);
            sub.attrs = &ctxAttrs;
            Expr name;
            name.kind = Expr::Name, name.pos = e.pos, name.text = atMember;
            Ref v;
            if (!Value_(name, nkey + ".value", sub, &v)) return false;
            InputSlot* s = g_.Find(id)->In("value");
            if (v.constant) s->value = v.value;
            else s->link = {v.node, v.output};
            outType = v.type;
        }
        // the geometry outputs' attributes
        if (!d->outputs.empty() && d->outputs[0].type == Type::Geometry) {
            Attrs a;
            const auto inherit = [&](const char* input) {
                const auto gi = geos.find(input);
                if (gi == geos.end()) return;
                const Attrs attrs = AttrsOf(gi->second);
                a.insert(attrs.begin(), attrs.end());
            };
            if (d->name == "place") inherit("template");
            else if (d->name == "merge") {
                for (char c = 'a'; c <= 'z'; c++) inherit(std::string(1, c).c_str());
            } else inherit("geometry");
            for (const auto& x : GroupAttrs(d->name)) a[x.first] = x.second;
            if (d->name == "store" && !g_.Find(id)->text.empty()) {
                if (FindBuiltin(g_.Find(id)->text)) return Err(e.pos, "store() cannot use the built-in name '" + g_.Find(id)->text + "'");
                a[g_.Find(id)->text] = storedType;
            }
            geoAttrs_[{id, 0}] = a;
        }
        for (const auto& [name, x] : scope)
            if (!Scope(id, *d, name, *x)) return false;
        r->node = id, r->output = 0, r->type = outType, r->constant = false;
        r->field = !d->outputs.empty() && d->outputs[0].field;
        if (d->name == "affine" || d->name == "decompose" || d->name == "combine_xyz" || d->name == "separate_xyz" ||
            d->name == "layer_set")
            r->field = argField;
        if (d->name == "count" && g_.Find(id)->setting != 0) r->field = true;  // count(within: parent) etc. (20.4.4)
        if (d->name == "capture") r->type = Type::Geometry, r->field = false;
        captureType_[id] = outType;
        return true;
    }

    std::map<uint32_t, Type> captureType_;  // the type a capture() call's value has

    // ---- chains (design v5 20.5.2, 20.5.3) ----
    std::map<const Expr*, std::string> keys_;  // the key each chain stage gets (AssignKeys)

    bool IsGeoCall(const Expr& e) const
    {
        if (e.kind != Expr::Call || IsMathFunction(e.text) || e.text == "expr") return false;
        const NodeDef* d = Def(e.text);
        return d && !d->outputs.empty() && d->outputs[0].type == Type::Geometry;
    }

    // what fills the call's first geometry input: |>, its name, or the positional argument there
    const Expr* FirstGeoArg(const Expr& e) const
    {
        const NodeDef* d = Def(e.text);
        const int gi = d ? d->FirstGeometryInput() : -1;
        if (gi < 0) return nullptr;
        for (const auto& a : e.named)
            if (a.first == "|>" || a.first == d->inputs[gi].name ||
                (a.first == "geometry" && d->PipeOnlyInput() == gi && d->Input(a.first) < 0))
                return a.second.get();
        if (d->PipeOnlyInput() == gi) return nullptr;
        int pos = 0;
        for (const auto& a : e.args) {
            if (a->kind == Expr::Str && d->text == "name") continue;
            if (pos++ == gi) return a.get();
        }
        return nullptr;
    }

    // the chain's stages, innermost first: each fills the next one's first geometry input. A node of two or more
    // geometry inputs (merge, place) is written with positional arguments (design 02 "|>"): only what |> puts in
    // it is a stage before it; a call written as its argument is keyed <its key>_<input>, as its other inputs, so
    // `layers = merge(layer(1), layer(2))` is the merge `layers` (design 02 "merge as a reference", 04 "candidates")
    void ChainStages(const Expr& e, std::vector<const Expr*>* out) const
    {
        if (!IsGeoCall(e)) return;
        const Expr* inner = FirstGeoArg(e);
        if (inner && !Piped(e) && GeometryInputs(e) >= 2) inner = nullptr;
        if (inner) ChainStages(*inner, out);
        out->push_back(&e);
    }
    static bool Piped(const Expr& e)
    {
        for (const auto& a : e.named)
            if (a.first == "|>") return true;
        return false;
    }
    int GeometryInputs(const Expr& e) const
    {
        const NodeDef* d = Def(e.text);
        int n = 0;
        if (d)
            for (const InputDef& in : d->inputs) n += in.type == Type::Geometry;
        return n;
    }

    // |> before something that takes no geometry (a math function, a value): an error where it is written
    bool CheckPipes(const Expr& e)
    {
        if (e.kind == Expr::Call) {
            bool piped = false;
            for (const auto& a : e.named) piped |= a.first == "|>";
            if (piped && (IsMathFunction(e.text) || e.text == "expr" || !Def(e.text)))
                return Err(e.pos, "this function takes no geometry: " + e.text + "() cannot follow |>");
        }
        for (const auto& a : e.args)
            if (!CheckPipes(*a)) return false;
        for (const auto& a : e.named)
            if (!CheckPipes(*a.second)) return false;
        return !e.eachBody || CheckPipes(*e.eachBody);
    }
    bool CheckPipes(const std::vector<Stmt>& stmts)
    {
        for (const Stmt& s : stmts) {
            if (s.value && !CheckPipes(*s.value)) return false;
            if (!CheckPipes(s.body) || !CheckPipes(s.elseBody)) return false;
        }
        return true;
    }

    // Every chain stage's key, before any node is made (design v5 20.5.2): kind#key; the rule's name if the previous
    // graph has it (same type); the other form's name if the previous graph has it and no stage took it; the rule's.
    void AssignKeys(const std::vector<Stmt>& stmts)
    {
        struct Stage {
            const Expr* e;
            std::string type, rule, alt;
        };
        std::vector<Stage> stages;
        std::map<std::string, int> assigned;  // a name assigned again: its head is name_2, name_3, ...
        for (const Stmt& s : stmts) {
            std::vector<std::pair<std::string, const Expr*>> heads;
            if (s.kind == Stmt::Assign && s.names.size() == 1 && s.value) {
                const int n = ++assigned[s.names[0]];
                heads.push_back({n == 1 ? s.names[0] : s.names[0] + "_" + std::to_string(n), s.value.get()});
            } else if (s.kind == Stmt::Return && s.value) {
                if (s.value->kind == Expr::Call && s.value->text == "()")
                    for (const auto& a : s.value->named) heads.push_back({"ret_" + a.first, a.second.get()});
                else
                    heads.push_back({"ret", s.value.get()});
            }
            for (const auto& [head, e] : heads) {
                std::vector<const Expr*> chain;
                ChainStages(*e, &chain);
                std::map<std::string, int> kinds;
                for (const Expr* c : chain) {
                    Stage st{c, Def(c->text)->name, "", ""};
                    if (chain.size() == 1) {
                        st.rule = head, st.alt = head + "_" + c->text;
                    } else {
                        const int k = ++kinds[c->text];
                        st.rule = head + "_" + c->text + (k > 1 ? "_" + std::to_string(k) : ""), st.alt = head;
                    }
                    stages.push_back(st);
                }
            }
        }
        std::set<std::string> taken;
        std::vector<char> done(stages.size(), 0);
        auto take = [&](size_t i, const std::string& k) {
            keys_[stages[i].e] = k;
            taken.insert(k);
            done[i] = 1;
        };
        auto prevHas = [&](const std::string& k, const std::string& type) {
            const Node* p = prev_.FindKey(k);
            return p && p->type == type && !taken.count(k);
        };
        for (size_t i = 0; i < stages.size(); ++i)
            if (!stages[i].e->key.empty()) take(i, stages[i].e->key);
        for (size_t i = 0; i < stages.size(); ++i)
            if (!done[i] && prevHas(stages[i].rule, stages[i].type)) take(i, stages[i].rule);
        for (size_t i = 0; i < stages.size(); ++i)
            if (!done[i] && prevHas(stages[i].alt, stages[i].type)) take(i, stages[i].alt);
        for (size_t i = 0; i < stages.size(); ++i)
            if (!done[i]) take(i, stages[i].rule);
    }

    const Node* ReferenceNode(const Graph*& graph, const std::string& ref) const
    {
        size_t start = 0;
        for (;;) {
            const size_t slash = ref.find('/', start);
            const Node* node = graph->FindKey(ref.substr(start, slash == std::string::npos ? slash : slash - start));
            if (!node || slash == std::string::npos) return node;
            const UserGroup* group = FindUserGroup(*graph, node->type);
            if (!group || !group->body) return nullptr;
            graph = group->body.get();
            start = slash + 1;
        }
    }

    bool ValidateReferences()
    {
        for (const auto& [ref, pos] : pickSources_) {
            const Graph* owner = &g_;
            const Node* node = ReferenceNode(owner, ref);
            if (!node || node->type != "merge") return Err(pos, "from: " + ref + " is not a Merge key");
        }
        for (const auto& [ref, pos] : numberingLevels_) {
            const Graph* owner = &g_;
            const Node* node = ReferenceNode(owner, ref);
            if (!node || !MakesLevel(*owner, *node)) return Err(pos, "On: " + ref + " is not a level upstream");
        }
        return true;
    }

    // Is the placement or merge named by ref upstream along geometry wires?
    bool LevelUpstream(uint32_t id, const std::string& ref) const
    {
        const Node* target = g_.FindKey(ref.substr(0, ref.find('/')));
        const Graph* owner = &g_;
        const Node* level = ReferenceNode(owner, ref);
        if (!target || !level || !MakesLevel(*owner, *level)) return false;
        std::vector<uint32_t> todo = {id};
        std::set<uint32_t> seen;
        while (!todo.empty()) {
            const uint32_t n = todo.back();
            todo.pop_back();
            if (!seen.insert(n).second) continue;
            const Node* x = g_.Find(n);
            if (!x) continue;
            if (n != id && n == target->id) return true;
            for (const InputSlot& s : x->inputs) {
                const Node* f = s.link.from ? g_.Find(s.link.from) : nullptr;
                if (f && IsGeoType(*f)) todo.push_back(f->id);
            }
        }
        return false;
    }

    bool CheckLevel(uint32_t id, const std::string& ref, bool numbering, Pos pos)
    {
        if (ref == "leaves") return true;
        if (numbering) {
            // A field can be written before the geometry chain where it will be used.
            numberingLevels_.push_back({ref, pos});
            return true;
        }
        return LevelUpstream(id, ref) || Err(pos, "On: " + ref + " is not a level upstream");
    }

    // level: / space: / within: / levels: of a call (design v5 20.4)
    bool Scope(uint32_t id, const NodeDef& d, const std::string& name, const Expr& x)
    {
        Node* n = g_.Find(id);
        const bool numbering = d.name == "index" || d.name == "count" || d.name == "rank" || d.name == "accumulate";
        auto word = [](const Expr& v, std::string* out) {
            if (v.kind != Expr::Name && v.kind != Expr::Str) return false;
            *out = v.text;
            return true;
        };
        std::string w;
        if (name == "from") {
            if (!n->level.empty()) return Err(x.pos, "from: and level: cannot be used together");
            if (!word(x, &w) || w.empty()) return Err(x.pos, "write from: <merge key>");
            n->from = w;
            pickSources_.push_back({w, x.pos});
            return true;
        }
        if (name == "space") {
            if (!word(x, &w) || (w != "world" && w != "parent")) return Err(x.pos, "write space: world or space: parent");
            n->space = w == "world" ? 1 : 0;
            return true;
        }
        if (name == "within") {
            if (!word(x, &w) || w != "parent") return Err(x.pos, "write within: parent");
            n->setting = 1;
            return true;
        }
        if (name == "levels") {
            if (!numbering && d.name != "flatten") return Err(x.pos, "levels: is for index, count, rank, accumulate and flatten");
            std::string a, b;
            if (x.kind != Expr::Binary || x.text != ".." || !word(*x.args[0], &a) || !word(*x.args[1], &b))
                return Err(x.pos, "write levels: <outer key>..<inner key>");
            for (const std::string& ref : {a, b})
                if (!CheckLevel(id, ref, numbering, x.pos)) return false;
            n->level = a + ".." + b;
            if (numbering) n->setting = 3;
            return true;
        }
        // a group's call takes level: only when it keeps the depth (design v5 12): its Set nodes work there
        if (d.group && DepthChange(g_, *n) != 0)
            return Err(x.pos, d.name + "() does not take level: (only a group that keeps the depth does)");
        if (!n->from.empty()) return Err(x.pos, "from: and level: cannot be used together");
        if (!word(x, &w)) return Err(x.pos, "write level: <key> or level: leaves");
        if (!CheckLevel(id, w, numbering, x.pos)) return false;
        n->level = w;
        if (numbering) n->setting = 2;
        return true;
    }

    // ---- statements ----
    std::string KeyFor(const std::string& name, Pos p)
    {
        const std::string k = UniqueKey(g_, name);
        if (k != name) Note(p, "renamed " + name + " to " + k + ": write distinct names to keep random values");
        return k;
    }

    bool Bind(const std::string& name, const Ref& r)
    {
        vars_[name] = r;
        return true;
    }

    void LabelStatement(uint32_t id, const Stmt& s, uint32_t firstNode = 0)
    {
        if (s.note.empty()) return;
        Node* n = g_.Find(id);
        if (n && MacroKindOfNode(n->type))
            Note(s.notePos, "This comment cannot be attached to a macro.");
        else if (n && id >= firstNode)
            n->label = s.note;
        else
            Note(s.notePos, "This comment is on a statement that does not create a node.");
    }

    bool Top(const Stmt& s)
    {
        switch (s.kind) {
        case Stmt::Assign: return Assign(s);
        case Stmt::Each: return EachStmt(s);
        case Stmt::ExprStmt: {
            const Expr& e = *s.value;
            if (e.kind != Expr::Call || e.text != "output") return Err(s.pos, "a line must name its result (x = ...) or be output(...)");
            Ref r;
            const Node* old = prev_.OutputNode();
            if (!Call(e, old ? old->key : "out", Env{}, &r)) return false;
            LabelStatement(r.node, s);
            return true;
        }
        case Stmt::If: return Err(s.pos, "if is only inside each { }");
        case Stmt::Compound: return Err(s.pos, s.op + " is only inside each { }");
        case Stmt::Group: return Err(s.pos, "a group is defined at the top of the code, not inside another");
        case Stmt::Return: {
            if (!inGroup_) return Err(s.pos, "return is only inside a group");
            const bool piped = Piped(*s.value);
            if (userGroup_) {
                const uint32_t id = NewNode("group_output", "return");
                if (!piped) LabelStatement(id, s);
                std::vector<std::pair<std::string, const Expr*>> outs;
                const Expr& v = *s.value;
                if (v.kind == Expr::Call && v.text == "()") {
                    for (const auto& a : v.named) outs.push_back({a.first, a.second.get()});
                } else {
                    outs.push_back({"", &v});
                }
                for (const auto& o : outs) {
                    Ref r;
                    if (!Value_(*o.second, "return." + (o.first.empty() ? std::string("value") : o.first), Env{}, &r)) {
                        if (failed_) return false;
                    }
                    if (piped) LabelStatement(r.node, s);
                    const std::string name = !o.first.empty() ? o.first : r.geo() ? "geometry" : "value";
                    InputSlot in;
                    in.name = name;
                    if (r.constant) in.value = r.value;
                    else in.link = {r.node, r.output};
                    g_.Find(id)->inputs.push_back(in);
                }
                return true;
            }
            Ref r;
            if (!GeoArg(*s.value, "out_geometry", &r)) return false;
            const uint32_t id = NewNode("output", "out");
            LabelStatement(piped ? r.node : id, s);
            g_.Find(id)->In("geometry")->link = {r.node, r.output};
            return true;
        }
        }
        return false;
    }

    bool Assign(const Stmt& s)
    {
        const Expr& e = *s.value;
        const uint32_t firstNode = g_.nextId;
        auto bind = [&](const std::string& name, const Ref& r) {
            // A bare alias does not introduce a node of its own.
            LabelStatement(r.node, s, firstNode);
            return Bind(name, r);
        };
        if (s.names.size() == 2) {
            if (e.kind != Expr::Call || e.text != "capture") return Err(s.pos, "two names are only for capture(...)");
            Ref r;
            if (!Call(e, KeyFor(s.names[1], s.pos), Env{}, &r)) return false;
            Ref v = r;
            v.output = 1, v.type = captureType_[r.node], v.field = true;
            Bind(s.names[0], r);
            return bind(s.names[1], v);
        }
        const std::string& name = s.names[0];
        // b = g.position / b = g.(expr): a capture on g's flow
        if ((e.kind == Expr::Member || e.kind == Expr::MemberExpr) && e.args[0]->kind == Expr::Name) {
            const Ref* g = Var(e.args[0]->text);
            if (g && g->geo()) {
                const std::string gname = e.args[0]->text;
                const uint32_t id = NewNode("capture", KeyFor(name, s.pos));
                g_.Find(id)->In("geometry")->link = {g->node, g->output};
                Attrs a = AttrsOf(*g);
                Env sub;
                sub.attrs = &a;
                Ref v;
                if (e.kind == Expr::Member) {
                    Expr n;
                    n.kind = Expr::Name, n.pos = e.pos, n.text = e.text;
                    if (!Value_(n, g_.Find(id)->key + ".value", sub, &v)) return false;
                } else if (!Value_(*e.args[1], g_.Find(id)->key + ".value", sub, &v)) {
                    return false;
                }
                InputSlot* in = g_.Find(id)->In("value");
                if (v.constant) in->value = v.value;
                else in->link = {v.node, v.output};
                Ref geo{id, 0, Type::Geometry};
                geoAttrs_[{id, 0}] = a;
                Bind(gname, geo);
                Ref val{id, 1, v.type, true};
                return bind(name, val);
            }
        }
        if (e.kind == Expr::Lambda) {
            Env lam;
            lam.lambda = e.text;
            Ref r;
            if (!Value_(*e.args[0], KeyFor(name, s.pos), lam, &r)) return false;
            r.fromFormula = false;
            return bind(name, r);
        }
        Ref r;
        const std::string key = KeyFor(name, s.pos);
        if (e.kind == Expr::Call && Def(e.text) && !IsMathFunction(e.text)) {
            if (!Call(e, key, Env{}, &r)) return false;
            return bind(name, r);
        }
        if (!Value_(e, key, Env{}, &r)) return false;
        if (r.field && r.fromFormula)
            return Err(s.pos, "a field in a variable needs (e) => ...: write " + name + " = (e) => e.position; to copy values now write " +
                                  name + " = g.position");
        return bind(name, r);
    }

    // ---- each ----
    bool EachStmt(const Stmt& s)
    {
        const Ref* in = Var(s.input);
        if (!in) return Err(s.pos, "unknown name '" + s.input + "'");
        if (!in->geo()) return Err(s.pos, "'" + s.input + "' is not a geometry");
        const Ref input = *in;
        const std::string key = s.names.empty() ? UniqueKey(g_, s.input) : KeyFor(s.names[0], s.pos);
        Ref result;
        if (!LowerEach(s.body, input, key, s.value.get(), &result)) return false;
        LabelStatement(result.node, s);
        return Bind(s.names.empty() ? s.input : s.names[0], result);
    }

    bool LowerEach(const std::vector<Stmt>& body, const Ref& input, const std::string& key, const Expr* level, Ref* result)
    {
        const uint32_t id = NewNode("each", key);
        g_.Find(id)->In("geometry")->link = {input.node, input.output};
        if (level && !Scope(id, *Def("each"), "level", *level)) return false;
        const Node* previous = prev_.FindKey(key);
        const Graph empty;
        Lowerer sub(previous && previous->body ? *previous->body : empty, errs_, notes_);
        sub.enclosing_ = this;
        sub.g_.groups = g_.groups;
        sub.each_.key = key;
        sub.g_.inlets.push_back(Def("each")->inputs.front());
        const uint32_t param = sub.NewNode("param_geo", "geometry");
        sub.g_.Find(param)->text = "geometry";
        sub.each_.cur = Ref{param, 0, Type::Geometry};
        sub.geoAttrs_[{param, 0}] = AttrsOf(input);
        for (const Stmt& stmt : body)
            if (!sub.Inner(stmt)) return failed_ = true, false;

        InputSlot output;
        output.name = "geometry";
        output.link = {sub.each_.cur.node, sub.each_.cur.output};
        const uint32_t ret = sub.NewNode("group_output", "return");
        sub.g_.Find(ret)->inputs.push_back(output);
        if (!sub.ValidateReferences()) return failed_ = true, false;
        const Attrs attrs = sub.AttrsOf(sub.each_.cur);
        sub.Finish();
        Node* block = g_.Find(id);
        block->body = std::make_shared<Graph>(std::move(sub.g_));
        block->inputs.insert(block->inputs.end(), sub.inletSlots_.begin(), sub.inletSlots_.end());
        geoAttrs_[{id, 0}] = attrs;
        *result = Ref{id, 0, Type::Geometry};
        return true;
    }

    std::string InnerKey() { return each_.key + "." + std::to_string(++each_.counter); }

    bool SetAttr(const std::string& attr, const Expr& value, const Stmt& s)
    {
        EachBody& z = each_;
        Attrs a = AttrsOf(z.cur);
        Env env;
        env.attrs = &a;
        const bool builtin = FindBuiltin(attr) != nullptr;
        if (!builtin && !a.count(attr)) return Err(s.pos, "internal: not an attribute");
        // pick = ...: the pick Set (its type is "pick", its value "value")
        const std::string type = attr == "pick" ? attr : builtin ? "set_" + attr : "store";
        const uint32_t id = NewNode(type, InnerKey());
        LabelStatement(id, s);
        Node* n = g_.Find(id);
        if (!builtin) n->text = attr;
        n->In("geometry")->link = {z.cur.node, z.cur.output};
        const std::string inName = builtin && attr != "pick" ? attr : "value";
        Ref v;
        if (!Value_(value, n->key + "." + inName, env, &v)) return false;
        const InputDef& def = Def(type)->inputs[Def(type)->Input(inName)];
        if (v.geo() || !TypeFits(v.type, def.type))
            return Err(value.pos, "type mismatch: " + attr + " wants " + TypeName(def.type) + ", got " + TypeName(v.type));
        n = g_.Find(id);
        if (v.constant) {
            Value c;
            n->In(inName)->value = Convert(v.value, def.type == Type::Any ? v.value.type : def.type, &c) ? c : v.value;
        } else {
            n->In(inName)->link = {v.node, v.output};
        }
        if (z.hasSelection) n->In("selection")->link = {z.selection.node, z.selection.output};
        Attrs na = a;
        if (!builtin) na[attr] = v.type;
        geoAttrs_[{id, 0}] = na;
        z.cur = Ref{id, 0, Type::Geometry};
        return true;
    }

    // a value captured on the chain inside the Set Block (a local, an if's condition)
    bool CaptureHere(const Expr& value, Ref* out)
    {
        EachBody& z = each_;
        Attrs a = AttrsOf(z.cur);
        Env env;
        env.attrs = &a;
        const uint32_t id = NewNode("capture", InnerKey());
        g_.Find(id)->In("geometry")->link = {z.cur.node, z.cur.output};
        Ref v;
        if (!Value_(value, g_.Find(id)->key + ".value", env, &v)) return false;
        if (v.geo()) return Err(value.pos, "a geometry cannot be a local");
        InputSlot* in = g_.Find(id)->In("value");
        if (v.constant) in->value = v.value;
        else in->link = {v.node, v.output};
        geoAttrs_[{id, 0}] = a;
        z.cur = Ref{id, 0, Type::Geometry};
        *out = Ref{id, 1, v.type, true};
        return true;
    }

    std::unique_ptr<Expr> Bin(const char* op, std::unique_ptr<Expr> a, std::unique_ptr<Expr> b, Pos p)
    {
        auto e = std::make_unique<Expr>();
        e->kind = Expr::Binary, e->pos = p, e->text = op;
        e->args.push_back(std::move(a));
        e->args.push_back(std::move(b));
        return e;
    }

    bool Inner(const Stmt& s)
    {
        EachBody& z = each_;
        switch (s.kind) {
        case Stmt::Assign: {
            if (s.names.size() != 1) return Err(s.pos, "one name per line inside each");
            const std::string& name = s.names[0];
            if (name == "index" || name == "id" || name == "count") return Err(s.pos, name + " cannot be set");
            Attrs a = AttrsOf(z.cur);
            if (FindBuiltin(name) || (a.count(name) && !z.locals.count(name))) return SetAttr(name, *s.value, s);
            Ref r;
            if (s.value->kind == Expr::Lambda) {
                Env lambda;
                lambda.lambda = s.value->text;
                lambda.attrs = &a;
                const uint32_t firstNode = g_.nextId;
                if (!Value_(*s.value->args[0], z.key + ".field." + name, lambda, &r)) return false;
                LabelStatement(r.node, s, firstNode);
                r.fromFormula = false;
                z.locals[name] = r;
                return true;
            }
            if (!CaptureHere(*s.value, &r)) return false;
            LabelStatement(r.node, s);
            g_.Find(r.node)->text = name;  // the local's name (written back by the printer)
            z.locals[name] = r;
            return true;
        }
        case Stmt::Compound: {
            const std::string& name = s.names[0];
            Attrs a = AttrsOf(z.cur);
            if (!FindBuiltin(name) && !a.count(name)) return Err(s.pos, s.op + " needs an attribute; '" + name + "' is not one");
            auto target = std::make_unique<Expr>();
            target->kind = Expr::Name, target->pos = s.pos, target->text = name;
            const std::string op(1, s.op[0]);
            auto v = Bin(op.c_str(), std::move(target), Clone(*s.value), s.pos);
            return SetAttr(name, *v, s);
        }
        case Stmt::If: {
            Ref cond;
            if (!CaptureHere(*s.value, &cond)) return false;
            LabelStatement(cond.node, s);
            if (cond.type != Type::Bool && cond.type != Type::Any) return Err(s.value->pos, "if needs a true / false condition");
            const Ref outer = z.selection;
            const bool had = z.hasSelection;
            for (int branch = 0; branch < 2; branch++) {
                const std::vector<Stmt>& body = branch ? s.elseBody : s.body;
                if (body.empty()) continue;
                Ref sel = cond;
                if (branch) {
                    const uint32_t nn = NewNode("math_not", InnerKey());
                    g_.Find(nn)->In("a")->link = {cond.node, cond.output};
                    sel = Ref{nn, 0, Type::Bool, true};
                }
                if (had) {
                    const uint32_t an = NewNode("math_and", InnerKey());
                    g_.Find(an)->In("a")->link = {outer.node, outer.output};
                    g_.Find(an)->In("b")->link = {sel.node, sel.output};
                    sel = Ref{an, 0, Type::Bool, true};
                }
                z.selection = sel, z.hasSelection = true;
                for (const Stmt& b : body)
                    if (!Inner(b)) return false;
            }
            z.selection = outer, z.hasSelection = had;
            return true;
        }
        case Stmt::ExprStmt: {
            const Expr& e = *s.value;
            if (e.kind == Expr::Call && e.text == "store" && e.args.size() == 2 && e.args[0]->kind == Expr::Str && e.named.empty()) {
                const std::string name = e.args[0]->text;
                if (FindBuiltin(name)) return Err(s.pos, "store() cannot use the built-in name '" + name + "'");
                const uint32_t id = NewNode("store", InnerKey());
                LabelStatement(id, s);
                g_.Find(id)->text = name;
                g_.Find(id)->In("geometry")->link = {z.cur.node, z.cur.output};
                Attrs a = AttrsOf(z.cur);
                Env env;
                env.attrs = &a;
                Ref v;
                if (!Value_(*e.args[1], g_.Find(id)->key + ".value", env, &v)) return false;
                InputSlot* in = g_.Find(id)->In("value");
                if (v.constant) in->value = v.value;
                else in->link = {v.node, v.output};
                if (z.hasSelection) g_.Find(id)->In("selection")->link = {z.selection.node, z.selection.output};
                a[name] = v.type;
                geoAttrs_[{id, 0}] = a;
                z.cur = Ref{id, 0, Type::Geometry};
                return true;
            }
            return Err(s.pos, "inside each: set an attribute (position = ...), name a value, if, or store(\"name\", value)");
        }
        default: return Err(s.pos, "not inside each");
        }
    }

    // ---- ids, positions ----
    void Finish()
    {
        // nodes whose key (and type) were in `previous` keep their id, place and salt
        std::map<uint32_t, uint32_t> remap;
        uint32_t next = prev_.nextId;
        std::set<uint32_t> used;
        for (const Node& n : g_.nodes) {
            const Node* p = prev_.FindKey(n.key);
            if (p && p->type == n.type) used.insert(p->id);
        }
        for (uint32_t u : used) next = std::max(next, u + 1);
        for (Node& n : g_.nodes) {
            const Node* p = prev_.FindKey(n.key);
            if (p && p->type == n.type) {
                remap[n.id] = p->id;
                n.x = p->x, n.y = p->y;
                if (!n.salt) n.salt = p->salt;
            } else {
                remap[n.id] = next++;
                n.x = -1e9;  // placed below
            }
        }
        for (Node& n : g_.nodes) {
            n.id = remap[n.id];
            for (InputSlot& s : n.inputs) {
                if (s.link.from) s.link = {remap[s.link.from], s.link.output, 0};
                for (Link& p : s.part)  // a vector's components (Rack design 6.6)
                    if (p.from) p = {remap[p.from], p.output, 0};
            }
        }
        g_.nextId = next;
        g_.revision = prev_.revision;
        for (int k = 0; k < kNumMacros; k++) g_.macros[k] = prev_.macros[k];
        for (int k = 0; k < kNumIntMacros; k++) g_.intMacros[k] = prev_.intMacros[k];
        for (int k = 0; k < kNumFloat3Macros; k++) g_.float3Macros[k] = prev_.float3Macros[k];
        // new nodes: columns by depth (sources on the left)
        std::map<uint32_t, int> depth;
        std::function<int(uint32_t)> D = [&](uint32_t id) -> int {
            auto it = depth.find(id);
            if (it != depth.end()) return it->second;
            depth[id] = 0;
            int d = 0;
            if (const Node* n = g_.Find(id))
                for (const InputSlot& s : n->inputs)
                    if (s.link.from) d = std::max(d, D(s.link.from) + 1);
            return depth[id] = d;
        };
        std::map<int, int> rows;
        for (Node& n : g_.nodes) {
            if (n.x != -1e9) continue;
            const int d = D(n.id);
            n.x = 40 + d * 230.0;
            n.y = 40 + (rows[d]++) * 120.0;
        }
    }
};

}  // namespace

bool CodeToGraph(const std::string& code, const Graph& previous, Graph* out, std::vector<Diag>* errors, std::vector<Diag>* notes)
{
    Program p;
    Diag d;
    if (!ParseProgram(code, &p, &d, notes)) {
        if (errors) errors->push_back(d);
        return false;
    }
    Lowerer l(previous, errors, notes);
    Graph g;
    if (!l.Run(p, &g)) return false;
    WireAllExprMacros(g);  // a formula's m3 is an input wired to a Macro node (Rack design 5)
    CarryViewParts(previous, &g);
    *out = g;
    return true;
}

bool GroupToGraph(const std::string& code, Graph* out, std::string* name, std::vector<Diag>* errors)
{
    Program p;
    Diag d;
    if (!ParseProgram(code, &p, &d)) {
        if (errors) errors->push_back(d);
        return false;
    }
    std::vector<Diag> notes;
    Graph prev;
    Lowerer l(prev, errors, &notes);
    return l.RunGroup(p, out, name);
}

}  // namespace dx5
