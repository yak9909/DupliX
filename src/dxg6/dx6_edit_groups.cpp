// DupliX 2 (design 05 "グループ", 09; plan F3a): the editor's operations on the user's groups: copy a built-in group
// for yourself, open a group, write an opened body back, group a selection (Ctrl+G) and ungroup. From
// src/dxg5/dx5_edit_groups.cpp; a group's body is a graph whose parameters are read by name (formulas) or by Group
// Input (param) nodes, and whose result is a node id.
#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"

namespace dx5 {

namespace {

bool NameTaken(const Graph& g, const std::string& n)
{
    if (IsReservedName(n) || FindUserGroup(g, n) || n == "seed" || n == "geometry") return true;
    for (const Node& x : g.nodes)
        if (x.type == "expr" && x.text.substr(0, x.text.find(' ')) == n) return true;
    return false;
}

std::string FreeName(const Graph& g, const std::string& want, bool numberFirst)
{
    if (!numberFirst && !NameTaken(g, want)) return want;
    for (int k = numberFirst ? 1 : 2;; k++) {
        const std::string s = want + (numberFirst ? "" : "_") + std::to_string(k);
        if (!NameTaken(g, s)) return s;
    }
}

// the parameters in the order the code writes them: the values, then the geometry
std::vector<InputDef> GeometryLast(const std::vector<InputDef>& in)
{
    std::vector<InputDef> out;
    for (const InputDef& d : in)
        if (d.type != Type::Geometry) out.push_back(d);
    for (const InputDef& d : in)
        if (d.type == Type::Geometry) out.push_back(d);
    return out;
}

// the node's inputs as the group's table now has them, kept by name
void FollowInputs(Node& n, const NodeDef& def)
{
    std::vector<InputSlot> ins;
    for (const InputDef& d : def.inputs) {
        InputSlot s;
        s.name = d.name, s.value = d.dflt;
        if (const InputSlot* have = n.In(d.name)) s = *have;
        ins.push_back(s);
    }
    n.inputs = std::move(ins);
}

// each formula a node holds: its unwired inputs' formulas and a Set Attributes' lines ("@name = formula")
void ForEachFormula(const Node& n, const std::function<void(const Expr&)>& f)
{
    for (const InputSlot& s : n.inputs) {
        if (s.link.from || s.expr.empty()) continue;
        std::unique_ptr<Expr> e;
        Diag d;
        if (ParseExpr(s.expr, &e, &d)) f(*e);
    }
    const NodeDef* def = FindDef(n.type);
    if (!def || def->text != "sets") return;
    for (size_t at = 0; at < n.text.size();) {
        const size_t end = std::min(n.text.find('\n', at), n.text.size());
        const std::string line = n.text.substr(at, end - at);
        at = end + 1;
        const size_t eq = line.find(" = ");
        std::unique_ptr<Expr> e;
        Diag d;
        if (eq != std::string::npos && ParseExpr(line.substr(eq + 3), &e, &d)) f(*e);
    }
}

void NamesOf(const Expr& e, std::set<std::string>* names)
{
    if (e.kind == Expr::Name) names->insert(e.text);
    for (const auto& a : e.args) NamesOf(*a, names);
    for (const auto& a : e.named) NamesOf(*a.second, names);
    for (const auto& a : e.sets) NamesOf(*a.second, names);
}

// the groups' calls in the graph and in the groups' bodies follow `changed`'s inputs (by name)
void RefreshGroups(Graph& g, const std::string& changed)
{
    const UserGroup* u = FindUserGroup(g, changed);
    if (!u) return;
    const NodeDef def = u->def;
    auto follow = [&](Graph& x) {
        bool any = false;
        for (Node& n : x.nodes)
            if (n.type == changed) FollowInputs(n, def), any = true;
        if (any) TidyViewParts(x);
        return any;
    };
    follow(g);
    for (size_t k = 0; k < g.groups.size(); k++) {
        if (!g.groups[k].body) continue;
        auto b = std::make_shared<Graph>(*g.groups[k].body);
        b->groups.assign(g.groups.begin(), g.groups.begin() + (long)k);
        follow(*b);
        g.groups[k].body = b;
    }
}

// every call of the group `name` (in the graph and the groups' bodies)
void ForEachCall(const Graph& g, const std::string& name, const std::function<void(const Graph&, const Node&)>& f)
{
    for (const Node& n : g.nodes)
        if (n.type == name) f(g, n);
    for (const UserGroup& u : g.groups)
        if (u.body)
            for (const Node& n : u.body->nodes)
                if (n.type == name) f(*u.body, n);
}

}  // namespace

bool CopyGroupForSelf(Graph& g, uint32_t node, std::string* newName)
{
    Node* n = g.Find(node);
    const NodeDef* d = n ? FindDef(n->type) : nullptr;
    std::shared_ptr<const Graph> source;
    uint32_t result = 0;
    if (!d || !BuiltinGroupBody(n->type, &source, &result) || !source) return false;
    auto body = std::make_shared<Graph>(*source);
    body->groups = g.groups;
    UserGroup u;
    u.name = FreeName(g, n->type + "_copy", false);
    u.params = GeometryLast(d->inputs);
    u.body = body;
    u.result = result;
    u.def = UserGroupDef(u);
    g.groups.push_back(u);
    n = g.Find(node);
    n->type = u.name;
    FollowInputs(*n, g.groups.back().def);
    if (newName) *newName = u.name;
    return true;
}

bool OpenGroup(const Graph& g, uint32_t node, Graph* inside, bool* readOnly)
{
    const Node* n = g.Find(node);
    if (!n) return false;
    std::shared_ptr<const Graph> body;
    uint32_t result = 0;
    std::vector<InputDef> params;
    bool builtin = false;
    if (const UserGroup* u = FindUserGroup(g, n->type)) {
        body = u->body, result = u->result, params = u->params;
    } else if (const NodeDef* d = FindDef(n->type); d && BuiltinGroupBody(n->type, &body, &result)) {
        params = d->inputs, builtin = true;
    }
    if (!body) return false;
    Graph in = *body;
    double left = 0, top = 0, rx = 0, ry = 0;
    bool first = true;
    for (const Node& x : in.nodes) {
        if (x.owner) continue;
        if (first || x.x < left) left = x.x;
        if (first || x.y < top) top = x.y;
        first = false;
    }
    if (const Node* r = in.Find(result)) rx = r->x, ry = r->y;
    const uint32_t out = AddNode(in, "output", rx + kNodeColumnStep, ry);
    in.Find(out)->In("geometry")->link = {result, 0};
    double y = top;
    for (const InputDef& p : params) {
        if (p.type == Type::Geometry) continue;
        const uint32_t id = AddNode(in, "param", left - kNodeColumnStep, y);
        in.Find(id)->text = p.name;
        y += NodeCardHeight(1) + kNodeRowHeight;
    }
    *inside = std::move(in);
    if (readOnly) *readOnly = builtin;
    return true;
}

bool SetGroupBody(Graph& g, const std::string& name, const Graph& body, std::string* why)
{
    auto no = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    size_t i = 0;
    while (i < g.groups.size() && g.groups[i].name != name) i++;
    if (i == g.groups.size()) return no("a built-in group cannot be changed: Copy for Myself first");
    Graph b = body;
    uint32_t out = 0;
    int outputs = 0;
    for (const Node& n : b.nodes) {
        if (n.type == "output") out = n.id, outputs++;
        if (n.type == "expr") return no("a group's body cannot hold value statements: make them parameters");
    }
    if (outputs != 1) return no("a group needs one Output");
    const uint32_t result = b.Find(out)->In("geometry")->link.from;
    if (!result) return no("the group's Output has no wire");
    RemoveNode(b, out, false);

    // the parameters: those still read (by name, or a wired Group Input) and the new wired Group Inputs
    std::set<std::string> read, wired;
    for (const Node& n : b.nodes) {
        ForEachFormula(n, [&](const Expr& e) { NamesOf(e, &read); });
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]})
                if (const Node* f = l.from ? b.Find(l.from) : nullptr; f && f->type == "param") wired.insert(f->text);
    }
    const UserGroup& old = g.groups[i];
    std::vector<InputDef> params;
    InputDef geometry;
    geometry.name = "geometry", geometry.type = Type::Geometry, geometry.dflt.type = Type::Geometry;
    for (const InputDef& p : old.params) {
        if (p.type == Type::Geometry) geometry = p;
        else if (read.count(p.name) || wired.count(p.name)) params.push_back(p);
    }
    for (const std::string& w : wired) {
        if (std::any_of(params.begin(), params.end(), [&](const InputDef& p) { return p.name == w; })) continue;
        // a parameter's name: a name no built-in has; not seed (the body cannot read it: 02) nor geometry
        const bool identifier = !w.empty() && !std::isdigit((unsigned char)w[0]) &&
                                std::all_of(w.begin(), w.end(), [](char c) { return std::isalnum((unsigned char)c) || c == '_'; });
        if (!identifier || w == "geometry" || w == "seed" || IsReservedName(w))
            return no("a Group Input cannot be named '" + w + "'");
        InputDef p;
        p.name = w, p.type = Type::Float, p.dflt = Value::F(0), p.field = true, p.softMin = 0, p.softMax = 100;
        params.push_back(p);
    }
    std::vector<std::string> names;
    for (const InputDef& p : params) names.push_back(p.name);
    for (const Node& n : b.nodes) {
        bool ok = true;
        std::string w;
        ForEachFormula(n, [&](const Expr& e) { ok = ok && CheckFormulaNames(b, e, &names, &w); });
        if (!ok) return no(w);
    }
    // structural: a parameter reaching a structural input (by a Group Input's wire or in its formula)
    std::set<std::string> structural;
    for (const Node& n : b.nodes)
        for (const InputSlot& s : n.inputs) {
            const InputDef* d = InputDefOf(b, n, s.name);
            if (!d || !d->structural) continue;
            if (const Node* f = s.link.from ? b.Find(s.link.from) : nullptr; f && f->type == "param") structural.insert(f->text);
            if (!s.link.from && !s.expr.empty()) {
                std::unique_ptr<Expr> e;
                Diag diag;
                if (ParseExpr(s.expr, &e, &diag)) NamesOf(*e, &structural);
            }
        }
    for (InputDef& p : params) {
        const bool now = structural.count(p.name) || p.name == "seed";
        if (now && !p.structural) {
            bool field = false;
            ForEachCall(g, name, [&](const Graph& x, const Node& n) { field = field || InputIsField(x, n, p.name); });
            if (field) return no(p.name + " cannot vary per element");
        }
        p.structural = now, p.field = !now;
    }
    params.push_back(geometry);

    // the groups the body holds come back out: one changed inside it replaces the graph's, one made inside it goes in
    // before this group (it uses it)
    const bool seeded = std::any_of(old.params.begin(), old.params.end(), [](const InputDef& p) { return p.name == "seed"; });
    for (const UserGroup& inner : b.groups) {
        if (inner.name == name) continue;
        size_t j = 0;
        while (j < g.groups.size() && g.groups[j].name != inner.name) j++;
        if (j < g.groups.size() && j > i)
            return no("the group " + inner.name + " comes after " + name + " and cannot be used in it");
        if (j < g.groups.size()) continue;
        if (IsReservedName(inner.name)) return no("the group " + inner.name + " is named like a built-in node");
        // a group made inside this body: the Seed of this group would not reach the units moved into it (02)
        if (seeded) return no("a group with a Seed cannot take a new group inside: its Seed would not reach it");
        // its formulas read its own parameters only
        std::vector<std::string> innerNames;
        for (const InputDef& p : inner.params) innerNames.push_back(p.name);
        if (inner.body)
            for (const Node& n : inner.body->nodes) {
                bool ok = true;
                std::string w;
                ForEachFormula(n, [&](const Expr& e) { ok = ok && CheckFormulaNames(*inner.body, e, &innerNames, &w); });
                if (!ok) return no("in the group " + inner.name + ": " + w);
            }
    }
    for (const UserGroup& inner : b.groups) {
        if (inner.name == name) continue;
        size_t j = 0;
        while (j < g.groups.size() && g.groups[j].name != inner.name) j++;
        if (j < g.groups.size()) {
            g.groups[j].body = inner.body, g.groups[j].def = inner.def, g.groups[j].params = inner.params;
            g.groups[j].result = inner.result;
        } else {
            g.groups.insert(g.groups.begin() + (long)i, inner);
            i++;
        }
    }
    auto bp = std::make_shared<Graph>(std::move(b));
    bp->groups.assign(g.groups.begin(), g.groups.begin() + (long)i);
    TidyViewParts(*bp);
    UserGroup& u = g.groups[i];
    u.params = params;
    u.result = result;
    u.body = bp;
    u.def = UserGroupDef(u);
    for (const UserGroup& inner : body.groups)
        if (inner.name != name) RefreshGroups(g, inner.name);
    RefreshGroups(g, name);
    return true;
}

namespace {

bool GivesGeometryAt(const Graph& g, const Node& n, int output)
{
    const std::vector<OutputDef> outs = OutputsOf(g, n);
    return output >= 0 && output < (int)outs.size() && outs[output].type == Type::Geometry;
}

const Node* StatementNamed(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.text.substr(0, n.text.find(' ')) == name) return &n;
    return nullptr;
}

// does a formula read a member of a value statement (p.y)?
bool ReadsStatementMember(const Graph& g, const Expr& e)
{
    if (e.kind == Expr::Member && e.args[0]->kind == Expr::Name && StatementNamed(g, e.args[0]->text)) return true;
    for (const auto& a : e.args)
        if (ReadsStatementMember(g, *a)) return true;
    for (const auto& a : e.named)
        if (ReadsStatementMember(g, *a.second)) return true;
    for (const auto& a : e.sets)
        if (ReadsStatementMember(g, *a.second)) return true;
    return false;
}

// a parameter's name for an input: a Set Attributes row @world.position gives world_position (D56); not seed
// nor geometry
std::string UniqueParam(std::set<std::string>& used, std::string want)
{
    want = AttrOfRow(want);
    std::replace(want.begin(), want.end(), '.', '_');
    std::string s = want;
    for (int k = 2; used.count(s) || s == "seed" || s == "geometry"; k++) s = want + "_" + std::to_string(k);
    used.insert(s);
    return s;
}

}  // namespace

bool GroupSelection(Graph& g, const std::vector<uint32_t>& nodes, const std::string& name, uint32_t* groupNode)
{
    std::set<uint32_t> S(nodes.begin(), nodes.end());
    if (S.empty()) return false;
    const Node* first = g.Find(*S.begin());
    if (!first) return false;
    const uint32_t view = first->owner;
    const int lane = first->lane;
    double cx = 0, cy = 0;
    for (uint32_t id : S) {
        const Node* n = g.Find(id);
        if (!n || n->type == "output" || n->type == "param" || n->type == "expr" || n->owner != view || n->lane != lane)
            return false;
        cx += n->x, cy += n->y;
    }
    cx /= (double)S.size(), cy /= (double)S.size();
    const std::string gname = name.empty() ? FreeName(g, "group", true) : name;
    if (NameTaken(g, gname)) return false;
    // the selection with what its containers hold
    std::set<uint32_t> all = S;
    for (bool again = true; again;) {
        again = false;
        for (const Node& n : g.nodes)
            if (n.owner && all.count(n.owner) && all.insert(n.id).second) again = true;
    }
    // the result: the one selected node whose geometry is used outside or nowhere inside
    std::set<uint32_t> usedInside, usedOutside;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {
                if (!l.from || !all.count(l.from)) continue;
                const Node* f = g.Find(l.from);
                if (all.count(n.id)) {
                    usedInside.insert(l.from);
                } else {
                    if (!f || !GivesGeometryAt(g, *f, l.output)) return false;  // a group gives geometry only
                    usedOutside.insert(l.from);
                }
            }
    for (const Node& n : g.nodes)
        for (uint32_t r : n.results)
            if (all.count(r) && !all.count(n.id)) usedOutside.insert(r);
    uint32_t result = 0;
    for (uint32_t id : S) {
        const Node* n = g.Find(id);
        if (!GivesGeometryAt(g, *n, 0) || (!usedOutside.count(id) && usedInside.count(id))) continue;
        if (result) return false;  // two results
        result = id;
    }
    if (!result) return false;
    // the chain's head: up the geometry inputs while they come from the selection
    uint32_t head = result;
    for (size_t steps = 0; steps <= S.size(); steps++) {
        const InputSlot* gs = g.Find(head)->In("geometry");
        if (!gs || !gs->link.from || !S.count(gs->link.from)) break;
        head = gs->link.from;
    }
    // in a body every unwired geometry input receives the call's geometry; here only the head's would
    for (uint32_t id : S) {
        const Node& n = *g.Find(id);
        for (const InputSlot& s : n.inputs) {
            const InputDef* d = InputDefOf(g, n, s.name);
            if (d && d->type == Type::Geometry && !s.link.from && !(id == head && s.name == "geometry")) return false;
        }
    }
    // the parameters: value statements read by name first, then each value wired from outside
    std::set<std::string> used;
    std::vector<InputDef> params;
    std::vector<Link> paramSource;  // the group node's input's wire, per parameter
    std::map<std::pair<uint32_t, int>, std::string> paramOf;
    Link geometrySource;
    bool refused = false;
    for (uint32_t id : all)
        ForEachFormula(*g.Find(id), [&](const Expr& e) {
            if (ReadsStatementMember(g, e)) refused = true;
            std::set<std::string> names;
            NamesOf(e, &names);
            for (const std::string& nm : names) {
                // a value statement, or (in an opened body) the body's own parameter by its Group Input
                const Node* st = StatementNamed(g, nm);
                if (!st)
                    for (const Node& x : g.nodes)
                        if (x.type == "param" && x.text == nm) st = &x;
                if (!st || used.count(nm)) continue;
                used.insert(nm);
                InputDef p;
                p.name = nm, p.type = Type::Float, p.dflt = Value::F(0), p.field = true, p.softMin = 0, p.softMax = 100;
                params.push_back(p);
                paramSource.push_back({st->id, 0});
            }
        });
    if (refused) return false;
    for (uint32_t id : all) {
        const Node& n = *g.Find(id);
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {
                if (!l.from || all.count(l.from)) continue;
                const Node* f = g.Find(l.from);
                if (!f) continue;
                if (GivesGeometryAt(g, *f, l.output)) {
                    if (id != head || s.name != "geometry") return false;  // only the head receives geometry
                    geometrySource = {l.from, l.output};
                    continue;
                }
                if (paramOf.count({l.from, l.output})) continue;
                InputDef p;
                p.name = UniqueParam(used, s.name);
                const Type t = OutputType(g, *f, l.output);
                p.type = t == Type::Any ? Type::Float : t;
                p.dflt = Value::F(0);
                if (Value c; Convert(Value::F(0), p.type, &c)) p.dflt = c;
                p.field = true, p.softMin = 0, p.softMax = 100;
                params.push_back(p);
                paramSource.push_back({l.from, l.output});
                paramOf[{l.from, l.output}] = p.name;
            }
    }

    // the body: the nodes (same ids), a Group Input node per wired parameter
    auto body = std::make_shared<Graph>();
    body->groups = g.groups;
    body->nextId = g.nextId;
    for (const Node& n : g.nodes)
        if (all.count(n.id)) {
            body->nodes.push_back(n);
            Node& c = body->nodes.back();
            if (S.count(c.id)) c.owner = 0, c.lane = 0;
        }
    std::map<std::string, uint32_t> paramNode;
    double py = cy;
    for (const auto& kv : paramOf) {
        const uint32_t id = AddNode(*body, "param", cx - 2 * kNodeColumnStep, py);
        body->Find(id)->text = kv.second;
        paramNode[kv.second] = id;
        py += NodeCardHeight(1) + kNodeRowHeight;
    }
    for (Node& n : body->nodes)
        for (InputSlot& s : n.inputs)
            for (Link* l : {&s.link, &s.part[0], &s.part[1], &s.part[2]}) {
                if (!l->from || all.count(l->from)) continue;
                auto it = paramOf.find({l->from, l->output});
                *l = it == paramOf.end() ? Link{} : Link{paramNode[it->second], 0};  // the head's geometry: the call's
            }
    // structural: a parameter reaching a structural input
    for (InputDef& p : params) {
        bool structural = false;
        for (const Node& n : body->nodes)
            for (const InputSlot& s : n.inputs) {
                const InputDef* d = InputDefOf(*body, n, s.name);
                if (!d || !d->structural) continue;
                const Node* f = s.link.from ? body->Find(s.link.from) : nullptr;
                std::set<std::string> names;
                if (!s.link.from && !s.expr.empty()) {
                    std::unique_ptr<Expr> e;
                    Diag diag;
                    if (ParseExpr(s.expr, &e, &diag)) NamesOf(*e, &names);
                }
                structural = structural || (f && f->type == "param" && f->text == p.name) || names.count(p.name);
            }
        p.structural = structural, p.field = !structural;
    }
    TidyViewParts(*body);
    UserGroup u;
    u.name = gname;
    u.params = params;
    InputDef geometry;
    geometry.name = "geometry", geometry.type = Type::Geometry, geometry.dflt.type = Type::Geometry;
    u.params.push_back(geometry);
    u.body = body;
    u.result = result;
    u.def = UserGroupDef(u);

    // the graph: the selection goes, the group's node takes its wires
    struct Use {
        uint32_t node;
        std::string input;
    };
    std::vector<Use> uses;
    std::vector<std::pair<uint32_t, size_t>> lanes;
    for (const Node& n : g.nodes) {
        if (all.count(n.id)) continue;
        for (const InputSlot& s : n.inputs)
            if (s.link.from == result) uses.push_back({n.id, s.name});
        for (size_t k = 0; k < n.results.size(); k++)
            if (n.results[k] == result) lanes.push_back({n.id, k});
    }
    for (uint32_t id : S) RemoveNode(g, id, false);
    g.groups.push_back(u);
    const uint32_t gn = AddNode(g, gname, cx, cy, view, lane);
    Node* G = g.Find(gn);
    if (InputSlot* s = G->In("geometry")) s->link = geometrySource;
    for (size_t k = 0; k < params.size(); k++)
        if (InputSlot* s = G->In(params[k].name)) s->link = paramSource[k], s->expr.clear();
    for (const Use& x : uses)
        if (Node* m = g.Find(x.node))
            if (InputSlot* s = m->In(x.input)) s->link = {gn, 0};
    for (const auto& [container, k] : lanes)
        if (Node* c = g.Find(container)) c->results[k] = gn;
    TidyViewParts(g);
    if (groupNode) *groupNode = gn;
    return true;
}

namespace {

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

// the name a formula reads a wire's source by ("" when it has none: a math node, a geometry reader, ...)
std::string SourceName(const Graph& g, const Link& l)
{
    const Node* n = g.Find(l.from);
    if (!n) return "";
    const std::string& t = n->type;
    if (t == "expr") {
        const std::vector<OutputDef> outs = OutputsOf(g, *n);
        const std::string name = n->text.substr(0, n->text.find(' '));
        if (outs.size() > 1) return l.output >= 0 && l.output < (int)outs.size() ? name + "." + outs[l.output].name : "";
        return name;
    }
    if (t == "attr") return "@" + n->text;
    if (t == "time" || t == "random_seed" || t == "origin") return t;
    if (t == "param") return n->text;
    MacroKind kind;
    if (MacroKindOfNode(t, &kind) && n->setting >= 1) return MacroCodeName(kind, n->setting - 1);
    return "";
}

// the formula with each name of `to` replaced by its formula (as trees: the printer puts the brackets)
std::string Substituted(const std::string& text, const std::map<std::string, std::string>& to, bool* changed)
{
    std::unique_ptr<Expr> e;
    Diag d;
    if (!ParseExpr(text, &e, &d)) return text;
    bool any = false;
    std::function<void(std::unique_ptr<Expr>&)> walk = [&](std::unique_ptr<Expr>& x) {
        if (x->kind == Expr::Name)
            if (auto it = to.find(x->text); it != to.end()) {
                std::unique_ptr<Expr> r;
                if (ParseExpr(it->second, &r, &d)) x = std::move(r), any = true;
                return;
            }
        for (auto& a : x->args) walk(a);
        for (auto& a : x->named) walk(a.second);
        for (auto& a : x->sets) walk(a.second);
    };
    walk(e);
    if (changed) *changed = *changed || any;
    return any ? PrintExpr(*e) : text;
}

bool Calls(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return true;
    for (const UserGroup& u : g.groups)
        if (u.body)
            for (const Node& n : u.body->nodes)
                if (n.type == type) return true;
    return false;
}

}  // namespace

bool UngroupNode(Graph& g, uint32_t node)
{
    const Node* n0 = g.Find(node);
    const UserGroup* u = n0 ? FindUserGroup(g, n0->type) : nullptr;
    if (!u || !u->body) return false;
    const Node G = *n0;
    const std::string groupName = u->name;
    const Graph body = *u->body;  // a copy: the definition may go below
    const uint32_t bodyResult = u->result;
    // a Seed the call gives is mixed into the units inside (02); outside the group nothing would mix it
    for (const InputDef& p : u->params) {
        if (p.name != "seed") continue;
        const InputSlot* s = G.In("seed");
        if (s && (s->link.from || !s->expr.empty() || !(AsFloat(s->value) == AsFloat(p.dflt)))) return false;
    }

    // what each parameter becomes in a formula
    std::map<std::string, std::string> to;
    std::set<std::string> unnamed;
    for (const InputDef& p : u->params) {
        if (p.type == Type::Geometry) continue;
        const InputSlot* s = G.In(p.name);
        if (!s) to[p.name] = ConstFormula(p.dflt);
        else if (s->link.from) {
            const std::string nm = SourceName(g, s->link);
            if (nm.empty()) unnamed.insert(p.name);
            else to[p.name] = nm;
        } else if (!s->expr.empty()) to[p.name] = s->expr;
        else to[p.name] = ConstFormula(s->value);
    }
    for (const Node& b : body.nodes) {
        bool refused = false;
        ForEachFormula(b, [&](const Expr& e) {
            std::set<std::string> names;
            NamesOf(e, &names);
            for (const std::string& nm : names) refused = refused || unnamed.count(nm);
        });
        if (refused) return false;
    }

    // the body's nodes with new ids in the call's view
    std::map<uint32_t, uint32_t> remap;
    uint32_t next = g.nextId;
    for (const Node& b : body.nodes)
        if (b.type != "param") remap[b.id] = next++;
    auto mapped = [&](uint32_t id) {
        auto it = remap.find(id);
        return it == remap.end() ? 0u : it->second;
    };
    // the chain's head (receives what the call receives)
    uint32_t head = bodyResult;
    for (size_t steps = 0; steps <= body.nodes.size(); steps++) {
        const Node* h = body.Find(head);
        const InputSlot* gs = h ? h->In("geometry") : nullptr;
        if (!gs || !gs->link.from || !body.Find(gs->link.from) || body.Find(gs->link.from)->type == "param") break;
        head = gs->link.from;
    }
    std::vector<Node> expanded;
    for (const Node& b : body.nodes) {
        if (b.type == "param") continue;
        Node c = b;
        c.id = mapped(b.id);
        if (b.owner) c.owner = mapped(b.owner);
        else c.owner = G.owner, c.lane = G.lane;
        for (uint32_t& r : c.results) r = mapped(r);
        for (InputSlot& s : c.inputs) {
            // the body's own formula reads the parameters by name (before a call's formula may take its place)
            if (!s.link.from && !s.expr.empty()) s.expr = Substituted(s.expr, to, nullptr);
            for (int axis = -1; axis < 3; axis++) {
                Link& l = axis < 0 ? s.link : s.part[axis];
                if (!l.from) continue;
                const Node* f = body.Find(l.from);
                if (!f || f->type != "param") {
                    l = f ? Link{mapped(l.from), l.output, 0} : Link{};
                    continue;
                }
                // a Group Input's wire: what the call gives
                const InputSlot* given = G.In(f->text);
                const InputDef* pd = nullptr;
                for (const InputDef& p : u->params)
                    if (p.name == f->text) pd = &p;
                l = {};
                if (given && given->link.from) {
                    l = {given->link.from, given->link.output, 0};
                } else if (given && !given->expr.empty()) {
                    if (axis >= 0) return false;  // a formula cannot go into one component
                    s.expr = given->expr;
                } else {
                    const Value v = given ? given->value : pd ? pd->dflt : Value::F(0);
                    if (axis >= 0) SetXYZComponent(s.value, axis, AsFloat(v));
                    else if (const InputDef* d = InputDefOf(g, c, s.name); d && d->type != Type::Any) {
                        if (Value cv; Convert(v, d->type, &cv)) s.value = cv;
                    } else {
                        s.value = v;
                    }
                }
            }
        }
        // a Set Attributes' lines
        if (const NodeDef* d = FindDef(c.type); d && d->text == "sets" && !c.text.empty()) {
            std::string text;
            for (size_t at = 0; at < c.text.size();) {
                const size_t end = std::min(c.text.find('\n', at), c.text.size());
                std::string line = c.text.substr(at, end - at);
                at = end + 1;
                const size_t eq = line.find(" = ");
                if (eq != std::string::npos) line = line.substr(0, eq + 3) + Substituted(line.substr(eq + 3), to, nullptr);
                text += (text.empty() ? "" : "\n") + line;
            }
            c.text = text;
        }
        // every unwired geometry input of the body's chains received what the call receives (the head's too)
        if (!b.owner)
            for (InputSlot& s : c.inputs) {
                const InputDef* d = InputDefOf(g, c, s.name);
                const bool geometry = d && d->type == Type::Geometry;
                if (geometry && (b.id == head ? s.name == "geometry" : !s.link.from))
                    s.link = G.In("geometry") ? Link{G.In("geometry")->link.from, G.In("geometry")->link.output, 0} : Link{};
            }
        expanded.push_back(std::move(c));
    }
    const uint32_t result = mapped(bodyResult);

    // the graph: the call goes, its nodes come in; its output's wires and its lane come from the result
    struct Use {
        uint32_t node;
        std::string input;
        int output;
    };
    std::vector<Use> uses;
    std::vector<std::pair<uint32_t, size_t>> lanes;
    for (const Node& m : g.nodes) {
        for (const InputSlot& s : m.inputs)
            if (s.link.from == node) uses.push_back({m.id, s.name, s.link.output});
        for (size_t k = 0; k < m.results.size(); k++)
            if (m.results[k] == node) lanes.push_back({m.id, k});
    }
    RemoveNode(g, node, false);
    g.nextId = std::max(g.nextId, next);
    for (Node& c : expanded) g.nodes.push_back(std::move(c));
    for (const Use& x : uses)
        if (Node* m = g.Find(x.node))
            if (InputSlot* s = m->In(x.input)) s->link = {result, 0};
    for (const auto& [container, k] : lanes)
        if (Node* c = g.Find(container)) c->results[k] = result;
    if (!Calls(g, groupName))
        g.groups.erase(std::remove_if(g.groups.begin(), g.groups.end(), [&](const UserGroup& x) { return x.name == groupName; }),
                       g.groups.end());
    TidyViewParts(g);
    return true;
}

}  // namespace dx5
