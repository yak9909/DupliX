// DupliX 2 (design 05 "グループ", 09; plan F3a): the editor's operations on the user's groups: copy a built-in group
// for yourself, open a group, write an opened body back, group a selection (Ctrl+G) and ungroup. From
// src/dxg5/dx5_edit_groups.cpp; a group's body is a graph whose parameters are read by name (formulas) or by Group
// Input (param) nodes, and whose result is a node id.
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
        if (w == "geometry" || w.empty()) return no("a Group Input cannot be named '" + w + "'");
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
    for (const UserGroup& inner : b.groups) {
        if (inner.name == name) continue;
        size_t j = 0;
        while (j < g.groups.size() && g.groups[j].name != inner.name) j++;
        if (j < g.groups.size() && j > i)
            return no("the group " + inner.name + " comes after " + name + " and cannot be used in it");
        if (j == g.groups.size() && IsReservedName(inner.name))
            return no("the group " + inner.name + " is named like a built-in node");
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

}  // namespace dx5
