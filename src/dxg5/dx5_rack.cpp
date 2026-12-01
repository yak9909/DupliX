// DupliX 2 (design v5 14, 20.4.1): the rack view's rows and its operations. A row is one G -> G function and the
// rows top to bottom are the |> chain: a chain follows a node's first geometry input (as the code's |> does,
// dx5_print.cpp), further geometry inputs (Merge, Place) are branches under their node.
#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "dxg5/edit.h"
#include "dxg5/lang.h"
#include "dxg5/lang_ast.h"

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
    std::vector<RackRow>& out;
    std::set<uint32_t> seen;

    void Up(uint32_t id, int depth, uint32_t branchOf, const std::string& branchInput)
    {
        const Node* n = g.Find(id);
        if (!n) return;
        const size_t first = out.size();
        // an output used twice (or a loop): from here up is no tree (design v5 14: one row, opened in the node view)
        if (seen.count(id) || Users(g, id).size() > 1) {
            RackRow r;
            r.node = id, r.depth = depth, r.collapsedGraph = true;
            out.push_back(r);
        } else {
            seen.insert(id);
            const std::vector<std::string> geo = n->type == "each" ? std::vector<std::string>{GeoInputs(g, *n).front()} : GeoInputs(g, *n);
            if (!geo.empty())
                if (const InputSlot* s = n->In(geo[0]); s && s->link.from) Up(s->link.from, depth, 0, "");
            RackRow r;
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

std::vector<RackRow> RackRows(const Graph& g)
{
    std::vector<RackRow> rows;
    const Node* out = g.OutputNode();
    if (!out) return rows;
    RowWalk w{g, rows, {}};
    w.Up(out->id, 0, 0, "");
    return rows;
}

std::vector<std::string> RackAddTypes(const Graph& g)
{
    std::vector<std::string> r;
    for (const NodeDef& d : AllDefs())
        if (RowKind(g, d.name)) r.push_back(d.name);
    for (const UserGroup& u : g.groups)
        if (RowKind(g, u.name)) r.push_back(u.name);
    return r;
}

uint32_t RackInsertInto(Graph& g, uint32_t consumer, const std::string& input, const std::string& type, std::string* why)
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

uint32_t RackInsertAfter(Graph& g, uint32_t node, const std::string& type, std::string* why)
{
    const auto users = Users(g, node);
    if (users.size() != 1) {
        if (why) *why = users.empty() ? "nothing reads this row" : "this row is used twice";
        return 0;
    }
    return RackInsertInto(g, users[0].first, users[0].second, type, why);
}

bool RackRemove(Graph& g, uint32_t node, std::string* why)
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

bool RackMove(Graph& g, uint32_t node, int dir, std::string* why)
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

std::vector<RackLevel> RackLevels(const Graph& g, uint32_t node)
{
    std::vector<RackLevel> r;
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

std::string RackLevelLabel(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    if (!n) return "";
    for (const RackLevel& l : RackLevels(g, node))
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
    for (const RackLevel& l : RackLevels(g, node))
        if (l.ref == ref) {
            n->level = ref;
            return true;
        }
    if (why) *why = "On: " + ref + " is not a level upstream";
    return false;
}

// ---- the Rack (Rack design 2, 3) ----
namespace {

// a Set part: its Set node, the input its Expression feeds, the Expression's formula and inputs (Rack design 2.2:
// each part is existing nodes; the Rack shows the Expression's inputs as the part's fields)
struct SetTemplate {
    const char* kind;
    const char* set;
    const char* input;
    const char* formula;
    std::vector<std::pair<const char*, double>> inputs;  // name, default
    int space;
};
const std::vector<SetTemplate>& SetTemplates()
{
    static const std::vector<SetTemplate> t = {
        {"rotate", "set_rotation", "rotation", "rotation * rot(x, y, z)", {{"x", 0}, {"y", 0}, {"z", 0}}, 0},
        {"scale", "set_scale", "scale", "scale * (percent / 100)", {{"percent", 100}}, 0},
        {"move", "set_position", "position", "world.position + vec(x, y, z)", {{"x", 0}, {"y", 0}, {"z", 0}}, 1},
        {"fade", "set_opacity", "opacity", "opacity * (percent / 100)", {{"percent", 100}}, 0},
    };
    return t;
}
const char* const kPlacements[] = {"grid", "circle", "line", "polar", "sphere", "fibonacci", "point"};
bool IsPlacement(const std::string& t)
{
    for (const char* p : kPlacements)
        if (t == p) return true;
    return false;
}

std::string NormalFormula(const std::string& text)
{
    std::unique_ptr<Expr> e;
    Diag d;
    return ParseExpr(text, &e, &d) ? PrintExpr(*e) : text;
}

// the number of wires out of a node's output (any input: geometry or value)
int ValueUses(const Graph& g, uint32_t id)
{
    int u = 0;
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs) {
            u += s.link.from == id;
            for (const Link& p : s.part) u += p.from == id;
        }
    return u;
}

// the Set part a node is the main of (null: none)
const SetTemplate* SetPartOf(const Graph& g, const Node& n, uint32_t* expr)
{
    for (const SetTemplate& t : SetTemplates()) {
        if (n.type != t.set || n.level != "leaves" || n.space != t.space) continue;
        const InputSlot* w = n.In("where");
        if (!w || w->link.from || HasAdapter(*w) || !w->value.b()) continue;
        const InputSlot* v = n.In(t.input);
        const Node* e = v && v->link.from ? g.Find(v->link.from) : nullptr;
        if (!e || e->type != "expr" || v->link.output != 0 || ValueUses(g, e->id) != 1) continue;
        if (NormalFormula(e->text) != NormalFormula(t.formula)) continue;
        if (e->inputs.size() != t.inputs.size()) continue;
        bool names = true;
        for (const auto& in : t.inputs) names &= e->In(in.first) != nullptr;
        if (!names) continue;
        *expr = e->id;
        return &t;
    }
    return nullptr;
}

const InputSlot* FirstGeo(const Graph& g, const Node& n)
{
    const std::vector<std::string> geo = GeoInputs(g, n);
    return geo.empty() ? nullptr : n.In(geo[0]);
}

// the segment of a chain: from `bottom` up the first geometry inputs to (not taking) `stop`, top first. A node used
// twice (or a loop) ends it: that node is taken as the top and `shared` is set (its part is "nodes").
std::vector<uint32_t> Segment(const Graph& g, uint32_t bottom, uint32_t stop, bool* shared)
{
    std::vector<uint32_t> up;
    std::set<uint32_t> seen;
    *shared = false;
    for (uint32_t id = bottom; id && id != stop;) {
        const Node* n = g.Find(id);
        if (!n || seen.count(id)) break;
        seen.insert(id);
        up.push_back(id);
        if (id != bottom && Users(g, id).size() > 1) {
            *shared = true;
            break;
        }
        const InputSlot* s = FirstGeo(g, *n);
        id = s ? s->link.from : 0;
    }
    std::reverse(up.begin(), up.end());
    return up;
}

// the Merge before the Output, through single-use nodes (0: none); `merged` gets that run (top first)
uint32_t FindMerge(const Graph& g, std::vector<uint32_t>* below)
{
    const Node* out = g.OutputNode();
    const InputSlot* s = out ? out->In("geometry") : nullptr;
    std::vector<uint32_t> run;
    std::set<uint32_t> seen;
    for (uint32_t id = s ? s->link.from : 0; id && !seen.count(id);) {
        seen.insert(id);
        const Node* n = g.Find(id);
        if (!n || Users(g, id).size() != 1) return 0;
        if (n->type == "merge") {
            std::reverse(run.begin(), run.end());
            if (below) *below = run;
            return id;
        }
        run.push_back(id);
        const InputSlot* f = FirstGeo(g, *n);
        id = f ? f->link.from : 0;
    }
    return 0;
}

std::string TitleOf(const Graph& g, const std::string& type)
{
    const NodeDef* d = DefFor(g, type);
    return d ? d->label : type;
}

std::vector<RackPart> PartsOf(const Graph& g, const std::vector<uint32_t>& seg, bool shared, bool layer)
{
    std::vector<RackPart> parts;
    if (layer && !seg.empty() && !shared) {
        // the source: nothing in the top arrangement's elm is This Layer (Rack design 4; Layer / Choose: Task 8)
        const Node* top = g.Find(seg[0]);
        const std::vector<std::string> geo = GeoInputs(g, *top);
        if (!geo.empty() && geo[0] == "elm" && !top->In("elm")->link.from) parts.push_back({"layer", {}, 0, 0, 0});
    }
    for (size_t i = 0; i < seg.size(); i++) {
        const Node* n = g.Find(seg[i]);
        uint32_t e = 0;
        RackPart p;
        if (!(shared && i == 0) && IsPlacement(n->type)) {
            p = {n->type, {n->id}, n->id, 0, 0};
        } else if (const SetTemplate* t = !(shared && i == 0) ? SetPartOf(g, *n, &e) : nullptr) {
            p = {t->kind, {n->id, e}, n->id, e, 0};
        } else {
            if (!parts.empty() && parts.back().kind == "nodes") {
                parts.back().nodes.push_back(n->id);
                continue;
            }
            p = {"nodes", {n->id}, n->id, 0, 0};
        }
        parts.push_back(p);
    }
    return parts;
}

// a part's top and bottom chain nodes (its Set node is both for a Set part)
uint32_t PartTop(const RackPart& p) { return p.nodes.empty() ? 0 : p.nodes.front(); }
uint32_t PartBottom(const RackPart& p)
{
    if (p.nodes.empty()) return 0;
    return p.expr ? p.main : p.nodes.back();
}

// where part `at` of the list starts: its top node's first geometry input (nothing: the chain's end)
bool InsertPoint(const Graph& g, const RackChain& c, const std::vector<RackPart>& parts, int at, uint32_t* consumer,
                 std::string* input)
{
    if (at < 0 || at >= (int)parts.size()) {
        *consumer = c.into, *input = c.input;
        return true;
    }
    const Node* top = g.Find(PartTop(parts[at]));
    if (!top) return false;
    const std::vector<std::string> geo = GeoInputs(g, *top);
    if (geo.empty()) return false;
    *consumer = top->id, *input = geo[0];
    return true;
}

std::string FreshHead(const Graph& g)
{
    for (int k = 1;; k++) {
        const std::string h = k == 1 ? "g" : "g" + std::to_string(k);
        bool used = false;
        for (const Node& n : g.nodes) used |= n.key == h || HeadOf(n.key, n.type) == h;
        if (!used) return h;
    }
}

}  // namespace

std::vector<RackChain> RackChains(const Graph& g)
{
    std::vector<RackChain> r;
    const Node* out = g.OutputNode();
    if (!out) return r;
    std::vector<uint32_t> below;
    const uint32_t merge = FindMerge(g, &below);
    if (merge) {
        for (const InputSlot& s : g.Find(merge)->inputs)
            if (s.link.from) r.push_back({s.link.from, merge, s.name, "", false});
    } else if (const InputSlot* s = out->In("geometry"); s && s->link.from) {
        r.push_back({s->link.from, out->id, "geometry", "", false});
    }
    for (RackChain& c : r) {
        bool shared = false;
        const std::vector<uint32_t> seg = Segment(g, c.last, 0, &shared);
        const Node* top = seg.empty() ? nullptr : g.Find(seg[0]);
        if (top && !top->label.empty()) {
            c.name = top->label, c.named = true;
            continue;
        }
        std::string arr = "Nodes";
        for (uint32_t id : seg)
            if (const Node* n = g.Find(id); n && IsPlacement(n->type)) arr = TitleOf(g, n->type);
        const std::vector<RackPart> parts = PartsOf(g, seg, shared, true);
        const bool thisLayer = !parts.empty() && parts[0].kind == "layer";
        c.name = arr + " of " + (thisLayer ? "This Layer" : "Nodes");
    }
    return r;
}

std::vector<RackPart> RackParts(const Graph& g, int chain)
{
    bool shared = false;
    if (chain < 0) {
        std::vector<uint32_t> below;
        if (!FindMerge(g, &below)) return {};
        return PartsOf(g, below, false, false);
    }
    const std::vector<RackChain> cs = RackChains(g);
    if (chain >= (int)cs.size()) return {};
    return PartsOf(g, Segment(g, cs[chain].last, 0, &shared), shared, true);
}

std::vector<std::string> RackAddKinds()
{
    std::vector<std::string> r(std::begin(kPlacements), std::end(kPlacements));
    for (const SetTemplate& t : SetTemplates()) r.push_back(t.kind);
    return r;
}

namespace {
// the chain, its parts and the place a new part goes (the Merge's: from the Output to the Merge)
bool ChainAt(const Graph& g, int chain, RackChain* c, std::vector<RackPart>* parts, std::string* why)
{
    if (chain < 0) {
        std::vector<uint32_t> below;
        const uint32_t merge = FindMerge(g, &below);
        if (!merge) {
            if (why) *why = "there is no Merge";
            return false;
        }
        const Node* out = g.OutputNode();
        *c = {below.empty() ? merge : below.back(), out->id, "geometry", "", false};
        *parts = PartsOf(g, below, false, false);
        return true;
    }
    const std::vector<RackChain> cs = RackChains(g);
    if (chain >= (int)cs.size()) {
        if (why) *why = "no such duplication";
        return false;
    }
    *c = cs[chain];
    *parts = RackParts(g, chain);
    return true;
}
}  // namespace

uint32_t RackAddPart(Graph& g, int chain, int at, const std::string& kind, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return 0u;
    };
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, why)) return 0;
    if (at < 0 || at > (int)parts.size()) at = (int)parts.size();
    if (at == 0 && !parts.empty() && parts[0].kind == "layer") at = 1;  // the layer stays first
    uint32_t consumer = 0;
    std::string input;
    if (!InsertPoint(g, c, parts, at, &consumer, &input)) return fail("cannot put a part there");
    const Link before = g.Find(consumer)->In(input)->link;
    const Node* up = g.Find(before.from);
    std::string head = up ? ChainHead(*up) : "";
    if (head.empty()) head = ChainHead(*g.Find(consumer));
    if (head.empty() || g.Find(consumer)->type == "output" || g.Find(consumer)->type == "merge") head = up ? head : FreshHead(g);
    if (head.empty()) head = FreshHead(g);
    const Node* cn = g.Find(consumer);
    const double x = up ? (up->x + cn->x) / 2 : cn->x - 240, y = (up ? std::max(up->y, cn->y) : cn->y) + 90;
    if (IsPlacement(kind)) {
        const uint32_t id = AddNode(g, kind, UniqueKey(g, head + "_" + kind), x, y);
        g.Find(id)->In("elm")->link = before;
        g.Find(consumer)->In(input)->link = {id, 0};
        return id;
    }
    for (const SetTemplate& t : SetTemplates()) {
        if (kind != t.kind) continue;
        if (!before.from) return fail("put it under an arrangement");
        const uint32_t set = AddNode(g, t.set, UniqueKey(g, head + "_" + kind), x, y);
        Node* sn = g.Find(set);
        sn->level = "leaves", sn->space = t.space;
        sn->In("geometry")->link = before;
        const uint32_t e = AddNode(g, "expr", UniqueKey(g, sn->key + "." + t.input), x - 220, y + 60);
        std::string w;
        if (!SetFormula(g, e, t.formula, &w)) return fail(w);
        for (const auto& in : t.inputs)
            if (InputSlot* x = g.Find(e)->In(in.first)) x->value = Value::F(in.second);
        g.Find(set)->In(t.input)->link = {e, 0};
        g.Find(consumer)->In(input)->link = {set, 0};
        return set;
    }
    return fail("no part " + kind);
}

bool RackRemovePart(Graph& g, int chain, int part, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, why)) return false;
    if (part < 0 || part >= (int)parts.size()) return fail("no such part");
    const RackPart& p = parts[part];
    if (p.kind == "layer") return fail("the layer stays");
    // what fed its top feeds what its bottom fed
    const Node* top = g.Find(PartTop(p));
    const InputSlot* in = top ? FirstGeo(g, *top) : nullptr;
    const Link up = in ? in->link : Link{};
    uint32_t consumer = c.into;
    std::string input = c.input;
    if (part + 1 < (int)parts.size()) InsertPoint(g, c, parts, part + 1, &consumer, &input);
    g.Find(consumer)->In(input)->link = up;
    for (uint32_t id : p.nodes) RemoveNode(g, id);
    return true;
}

bool RackMovePart(Graph& g, int chain, int part, int dir, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, why)) return false;
    const int a = dir < 0 ? part - 1 : part, b = a + 1;  // a above b
    if (a < 0 || b >= (int)parts.size() || parts[a].kind == "layer" || parts[b].kind == "layer")
        return fail(dir < 0 ? "this part cannot move up" : "this part cannot move down");
    const RackPart A = parts[a], B = parts[b];
    // ... -> A -> B -> next  becomes  ... -> B -> A -> next
    InputSlot* aIn = const_cast<InputSlot*>(FirstGeo(g, *g.Find(PartTop(A))));
    InputSlot* bIn = const_cast<InputSlot*>(FirstGeo(g, *g.Find(PartTop(B))));
    uint32_t consumer = c.into;
    std::string input = c.input;
    if (b + 1 < (int)parts.size()) InsertPoint(g, c, parts, b + 1, &consumer, &input);
    const Link intoA = aIn->link;
    bIn->link = intoA;
    aIn->link = {PartBottom(B), 0};
    g.Find(consumer)->In(input)->link = {PartBottom(A), 0};
    return true;
}

int RackAddChain(Graph& g)
{
    const Node* out0 = g.OutputNode();
    if (!out0) return -1;
    const uint32_t outId = out0->id;
    const double ox = out0->x, oy = out0->y;
    std::vector<uint32_t> below;
    uint32_t merge = FindMerge(g, &below);
    const uint32_t grid = AddNode(g, "grid", UniqueKey(g, FreshHead(g) + "_grid"), ox - 480, oy + 200);
    if (!merge) {
        const Link was = g.Find(outId)->In("geometry")->link;
        merge = AddNode(g, "merge", UniqueKey(g, "merge"), ox - 200, oy);
        g.Find(merge)->In("a")->link = was;
        g.Find(outId)->In("geometry")->link = {merge, 0};
    }
    const std::string in = MergeAddInput(g, merge);
    if (in.empty()) {
        RemoveNode(g, grid);
        return -1;
    }
    g.Find(merge)->In(in)->link = {grid, 0};
    const std::vector<RackChain> cs = RackChains(g);
    for (int k = 0; k < (int)cs.size(); k++)
        if (cs[k].last == grid) return k;
    return -1;
}

bool RackSetChainName(Graph& g, int chain, const std::string& name)
{
    const std::vector<RackChain> cs = RackChains(g);
    if (chain < 0 || chain >= (int)cs.size()) return false;
    bool shared = false;
    const std::vector<uint32_t> seg = Segment(g, cs[chain].last, 0, &shared);
    if (seg.empty()) return false;
    g.Find(seg[0])->label = name;
    return true;
}

}  // namespace dx5
