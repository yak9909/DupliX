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

}  // namespace dx5
