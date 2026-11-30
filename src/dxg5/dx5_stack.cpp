// DupliX 2 (design v5 14, 20.4.1): the stack view's rows and its operations. A row is one G -> G function and the
// rows top to bottom are the |> chain: a chain follows a node's first geometry input (as the code's |> does,
// dx5_print.cpp), further geometry inputs (Merge, Place) are branches under their node.
#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "dxg5/edit.h"

namespace dx5 {
namespace {

// the geometry inputs of a node, in the table's order (their names)
std::vector<std::string> GeoInputs(const Graph& g, const Node& n)
{
    std::vector<std::string> r;
    const NodeDef* d = DefFor(g, n.type);
    if (!d) return r;
    for (const InputDef& in : d->inputs)
        if (in.type == Type::Geometry) r.push_back(in.name);
    return r;
}

// the wires that come out of the node's geometry (its output 0): (consumer, input). A Capture's value wires do not
// count (they make no second user of the geometry).
std::vector<std::pair<uint32_t, std::string>> Users(const Graph& g, uint32_t id)
{
    std::vector<std::pair<uint32_t, std::string>> r;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs)
            if (s.link.from == id && s.link.output == 0) r.push_back({n.id, s.name});
    return r;
}

bool GeoOut(const Graph& g, const Node& n)
{
    const std::vector<OutputDef> outs = OutputsOf(g, n);
    return !outs.empty() && outs[0].type == Type::Geometry;
}

// a node a row can be added as, moved or taken out: a geometry in its first geometry input, one geometry output
bool RowKind(const Graph& g, const std::string& type)
{
    if (type == "output" || type == "each" || type == "param_geo" || type == "group_output") return false;
    const NodeDef* d = DefFor(g, type);
    if (!d || d->outputs.size() != 1 || d->outputs[0].type != Type::Geometry) return false;
    for (const InputDef& in : d->inputs)
        if (in.type == Type::Geometry) return true;
    return false;
}

bool Ident(const std::string& s)
{
    if (s.empty() || !(std::isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (char c : s)
        if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    return true;
}

// "g" for g_grid / g_grid_3 of type grid ("" if the key is not of that form; as dx5_print.cpp's HeadOf)
std::string HeadOf(const std::string& key, const std::string& type)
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

// the chain's head for a new row next to `n` (design v5 14: <head>_<type>)
std::string ChainHead(const Node& n)
{
    std::string h = HeadOf(n.key, n.type);
    if (h.empty() && Ident(n.key)) h = n.key;
    return h;
}

struct RowWalk {
    const Graph& g;
    std::vector<StackRow>& out;
    std::set<uint32_t> seen;

    void Up(uint32_t id, int depth, uint32_t branchOf, const std::string& branchInput)
    {
        const Node* n = g.Find(id);
        if (!n) return;
        const size_t first = out.size();
        // an output used twice (or a loop): from here up is no tree (design v5 14: one row, opened in the node view)
        if (seen.count(id) || Users(g, id).size() > 1) {
            StackRow r;
            r.node = id, r.depth = depth, r.collapsedGraph = true;
            out.push_back(r);
        } else {
            seen.insert(id);
            const std::vector<std::string> geo = n->type == "each" ? std::vector<std::string>{GeoInputs(g, *n).front()} : GeoInputs(g, *n);
            if (!geo.empty())
                if (const InputSlot* s = n->In(geo[0]); s && s->link.from) Up(s->link.from, depth, 0, "");
            StackRow r;
            r.node = id, r.depth = depth;
            out.push_back(r);
            for (size_t k = 1; k < geo.size(); k++)
                if (const InputSlot* s = n->In(geo[k]); s && s->link.from) Up(s->link.from, depth + 1, id, geo[k]);
        }
        if (branchOf && first < out.size()) out[first].branchOf = branchOf, out[first].branchInput = branchInput;
    }
};

// the nodes upstream of `id` along geometry wires (nearest first, breadth first)
std::vector<uint32_t> Upstream(const Graph& g, uint32_t id)
{
    std::vector<uint32_t> r;
    std::set<uint32_t> seen = {id};
    std::vector<uint32_t> todo = {id};
    for (size_t i = 0; i < todo.size(); i++) {
        const Node* n = g.Find(todo[i]);
        if (!n) continue;
        for (const std::string& in : GeoInputs(g, *n)) {
            const InputSlot* s = n->In(in);
            if (!s || !s->link.from || seen.count(s->link.from)) continue;
            seen.insert(s->link.from);
            todo.push_back(s->link.from);
            r.push_back(s->link.from);
        }
    }
    return r;
}

// a node that makes a level (a placement): a generator, a group that gives a geometry, Place, Points, Repeat
bool MakesLevel(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    if (!d || !GeoOut(g, n)) return false;
    return d->category == "Generate" || (d->group && d->category != "Set") || n.type == "place";
}

std::string LabelOf(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    return d ? d->label : n.type;
}

}  // namespace

std::vector<StackRow> StackRows(const Graph& g)
{
    std::vector<StackRow> rows;
    const Node* out = g.OutputNode();
    if (!out) return rows;
    RowWalk w{g, rows, {}};
    w.Up(out->id, 0, 0, "");
    return rows;
}

std::vector<std::string> StackAddTypes(const Graph& g)
{
    std::vector<std::string> r;
    for (const NodeDef& d : AllDefs())
        if (RowKind(g, d.name)) r.push_back(d.name);
    for (const UserGroup& u : g.groups)
        if (RowKind(g, u.name)) r.push_back(u.name);
    return r;
}

uint32_t StackInsertInto(Graph& g, uint32_t consumer, const std::string& input, const std::string& type, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return 0u;
    };
    const Node* c = g.Find(consumer);
    if (!c) return fail("no such row");
    const InputSlot* s = c->In(input);
    if (!s) return fail("no input " + input);
    if (!RowKind(g, type)) return fail(type + " cannot be a row");
    const Link before = s->link;
    const Node* up = g.Find(before.from);
    // the key: the chain's head (the row above, else the row below) and the type (design v5 14)
    std::string head = up ? ChainHead(*up) : "";
    if (head.empty()) head = ChainHead(*c);
    if (head.empty()) head = "g";
    const double x = up ? (up->x + c->x) / 2 : c->x - 240, y = (up ? std::max(up->y, c->y) : c->y) + 90;
    const uint32_t id = AddNode(g, type, head + "_" + type, x, y);
    Node* n = g.Find(id);
    const std::vector<std::string> geo = GeoInputs(g, *n);
    if (geo.empty()) {
        RemoveNode(g, id);
        return fail(type + " has no geometry input");
    }
    if (before.from) n->In(geo[0])->link = before;
    g.Find(consumer)->In(input)->link = {id, 0};
    return id;
}

uint32_t StackInsertAfter(Graph& g, uint32_t node, const std::string& type, std::string* why)
{
    const auto users = Users(g, node);
    if (users.size() != 1) {
        if (why) *why = users.empty() ? "nothing reads this row" : "this row is used twice";
        return 0;
    }
    return StackInsertInto(g, users[0].first, users[0].second, type, why);
}

bool StackRemove(Graph& g, uint32_t node, std::string* why)
{
    const Node* n = g.Find(node);
    if (!n || n->type == "output") {
        if (why) *why = "the Output stays";
        return false;
    }
    const std::vector<std::string> geo = GeoInputs(g, *n);
    Link up{};
    if (!geo.empty())
        if (const InputSlot* s = n->In(geo[0])) up = s->link;
    for (const auto& [c, in] : Users(g, node))
        if (const Node* cn = g.Find(c)) {
            // a geometry input takes what fed this row; a value input it fed (a Capture's value) is unwired
            const std::vector<std::string> cg = GeoInputs(g, *cn);
            g.Find(c)->In(in)->link = std::find(cg.begin(), cg.end(), in) != cg.end() ? up : Link{};
        }
    return RemoveNode(g, node);
}

bool StackMove(Graph& g, uint32_t node, int dir, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    // moving down is moving the row below up
    uint32_t lower = node;
    if (dir > 0) {
        const auto users = Users(g, node);
        if (users.size() != 1) return fail("no row below to swap with");
        lower = users[0].first;
    }
    Node* b = g.Find(lower);
    if (!b || !RowKind(g, b->type)) return fail("this row cannot move");
    const std::string bIn = GeoInputs(g, *b)[0];
    Node* a = g.Find(b->In(bIn)->link.from);
    if (!a || !RowKind(g, a->type) || Users(g, a->id).size() != 1 || b->In(bIn)->link.output != 0)
        return fail(dir > 0 ? "this row cannot move down" : "this row cannot move up");
    const std::string aIn = GeoInputs(g, *a)[0];
    const auto below = Users(g, b->id);
    if (below.size() != 1) return fail("the row is used twice");
    // ... -> a -> b -> c  becomes  ... -> b -> a -> c
    const Link intoA = a->In(aIn)->link;
    b->In(bIn)->link = intoA;
    a->In(aIn)->link = {b->id, 0};
    g.Find(below[0].first)->In(below[0].second)->link = {a->id, 0};
    std::swap(a->y, b->y);
    return true;
}

bool TakesLevel(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    if (!d || d->group) return false;
    return d->category == "Set" || n.type == "delete" || n.type == "each";
}

std::vector<StackLevel> StackLevels(const Graph& g, uint32_t node)
{
    std::vector<StackLevel> r;
    std::vector<const Node*> places;
    for (uint32_t id : Upstream(g, node))
        if (const Node* u = g.Find(id); u && MakesLevel(g, *u)) places.push_back(u);
    std::map<std::string, int> labels;
    for (const Node* p : places) labels[LabelOf(g, *p)]++;
    auto label = [&](const Node& p) { return labels[LabelOf(g, p)] > 1 ? LabelOf(g, p) + " (" + p.key + ")" : LabelOf(g, p); };
    r.push_back({"", places.empty() ? "Auto" : "Auto (" + label(*places[0]) + ")"});
    for (const Node* p : places) r.push_back({p->key, label(*p)});
    r.push_back({"leaves", "Each copy"});
    return r;
}

std::string StackLevelLabel(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    for (const StackLevel& l : StackLevels(g, node))
        if (l.ref == n->level) return l.label;
    return "? " + n->level;
}

bool SetLevel(Graph& g, uint32_t node, const std::string& ref, std::string* why)
{
    Node* n = g.Find(node);
    if (!n || !TakesLevel(g, *n)) {
        if (why) *why = "this row has no On:";
        return false;
    }
    for (const StackLevel& l : StackLevels(g, node))
        if (l.ref == ref) {
            n->level = ref;
            return true;
        }
    if (why) *why = "On: " + ref + " is not a level upstream";
    return false;
}

}  // namespace dx5
