// DupliX 2 (design v5 14, 20.4.1): the rack view's rows and its operations. A row is one G -> G function and the
// rows top to bottom are the |> chain: a chain follows a node's first geometry input (as the code's |> does,
// dx5_print.cpp), further geometry inputs (Merge, Place) are branches under their node.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

#include "dxg5/edit.h"
#include "dxg5/eval_internal.h"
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

bool IsSetKind(const std::string& kind)
{
    if (kind == "assign") return true;  // Assign Layers (Rack design 4.5.1): a Set part too
    for (const SetTemplate& t : SetTemplates())
        if (kind == t.kind) return true;
    return false;
}

// a formula in one written form, line by line ("name = expr\n" each)
std::string NormalLines(const std::string& text)
{
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(text, &lines, &d)) return text;
    std::string s;
    for (const FormulaLine& l : lines) s += l.name + " = " + PrintExpr(*l.expr) + "\n";
    return s;
}

bool HasOnly(const Node& n, std::initializer_list<const char*> names)
{
    if (n.inputs.size() != names.size()) return false;
    for (const char* x : names)
        if (!n.In(x)) return false;
    return true;
}

int OutputIndex(const Graph& g, const Node& n, const std::string& name)
{
    const std::vector<OutputDef> outs = OutputsOf(g, n);
    for (int k = 0; k < (int)outs.size(); k++)
        if (outs[k].name == name) return k;
    return -1;
}

bool SelectionOpen(const Node& n)
{
    const InputSlot* w = n.In("selection");
    return w && !w->link.from && !HasAdapter(*w) && w->value.b();
}

// ---- Turn (Rack design 2.4): placement -> Set Position -> Set Rotation, on the placement's level ----
const char* const kTurnFormula = "p = rot(0, 0, turn) * position\nr = rot(0, 0, turn) * rotation";
struct TurnNodes {
    uint32_t pos = 0, rot = 0, expr = 0;
};
bool FindTurn(const Graph& g, const Node& p, TurnNodes* t)
{
    auto setOn = [&](uint32_t from, const char* type) -> const Node* {
        const auto u = Users(g, from);
        if (u.size() != 1 || u[0].second != "geometry") return nullptr;
        const Node* s = g.Find(u[0].first);
        return s && s->type == type && s->level == p.key && s->space == 0 && SelectionOpen(*s) ? s : nullptr;
    };
    const Node* sp = setOn(p.id, "set_position");
    const Node* sr = sp ? setOn(sp->id, "set_rotation") : nullptr;
    if (!sr) return false;
    const InputSlot* a = sp->In("position");
    const InputSlot* b = sr->In("rotation");
    if (!a || !b || !a->link.from || a->link.from != b->link.from || HasAdapter(*a) || HasAdapter(*b)) return false;
    const Node* e = g.Find(a->link.from);
    if (!e || e->type != "expr" || !HasOnly(*e, {"turn"}) || ValueUses(g, e->id) != 2) return false;
    if (NormalLines(e->text) != NormalLines(kTurnFormula)) return false;
    if (a->link.output != OutputIndex(g, *e, "p") || b->link.output != OutputIndex(g, *e, "r")) return false;
    *t = {sp->id, sr->id, e->id};
    return true;
}

// ---- Pick (Rack design 2.5): Index -> Expression (Bool) -> the bracket's Set nodes' selection inputs ----
struct PickForm {
    const char* formula;
    std::initializer_list<const char*> inputs;
};
const PickForm& PickFormOf(int mode)
{
    static const PickForm forms[] = {
        {"unit >= start && (unit - start) % n == 0", {"unit", "start", "n"}},
        // the unit's own random number from the unit and the key (seed is a built-in name)
        {"_h = sin((unit + 1) * 12.9898 + key * 78.233) * 43758.5453\nvalue = (_h - floor(_h)) * 100 < percent",
         {"unit", "key", "percent"}},
        {"unit < n", {"unit", "n"}},
        {"unit >= first && unit <= last", {"unit", "first", "last"}},
    };
    return forms[std::clamp(mode, 0, 3)];
}
struct PickNodes {
    uint32_t expr = 0, index = 0;
    int mode = -1;
};
bool FindPick(const Graph& g, uint32_t exprId, PickNodes* pk)
{
    const Node* e = g.Find(exprId);
    if (!e || e->type != "expr") return false;
    const InputSlot* u = e->In("unit");
    const Node* ix = u && u->link.from && u->link.output == 0 && !HasAdapter(*u) ? g.Find(u->link.from) : nullptr;
    if (!ix || ix->type != "index" || (ix->setting != 0 && ix->setting != 2) || ValueUses(g, ix->id) != 1) return false;
    const std::string text = NormalLines(e->text);
    for (int m = 0; m < 4; m++)
        if (HasOnly(*e, PickFormOf(m).inputs) && text == NormalLines(PickFormOf(m).formula)) {
            *pk = {exprId, ix->id, m};
            return true;
        }
    return false;
}

// ---- the Assign Layers part (Rack design 4.5.1): Set Source (leaves) <- Index Table [<- Weighted Random] ----
struct AssignNodes {
    uint32_t table = 0, weights = 0;  // weights: 0 In sequence
};
bool AssignOf(const Graph& g, const Node& n, AssignNodes* a, uint32_t* pick)
{
    if (n.type != "set_source" || n.level != "leaves" || n.space != 0) return false;
    const InputSlot* w = n.In("selection");
    if (!w || HasAdapter(*w)) return false;
    PickNodes pn;
    if (w->link.from ? w->link.output != 0 || !FindPick(g, w->link.from, &pn) : !w->value.b()) return false;
    const InputSlot* s = n.In("source");
    const Node* x = s && s->link.from && s->link.output == 0 && !HasAdapter(*s) ? g.Find(s->link.from) : nullptr;
    if (!x || x->type != "index_table" || ValueUses(g, x->id) != 1 || x->In("offset")->link.from) return false;
    const InputSlot* xi = x->In("index");
    AssignNodes r;
    r.table = x->id;
    if (xi->link.from) {
        const Node* wr = xi->link.output == 0 && !HasAdapter(*xi) ? g.Find(xi->link.from) : nullptr;
        if (!wr || wr->type != "weighted_random" || ValueUses(g, wr->id) != 1 || wr->In("seed")->link.from) return false;
        r.weights = wr->id;
    } else if (HasAdapter(*xi)) {
        return false;
    }
    *a = r;
    *pick = w->link.from;
    return true;
}

// ---- the Layer part (Rack design 4.5): Layer nodes -> Choose (in0.. in order) <- Index Table / Weighted Random ----
struct LayerNodes {
    uint32_t choose = 0, index = 0;
    std::vector<uint32_t> layers;  // the Choose's inputs in order
    std::vector<int> values;       // their layer (-1 This Layer)
    std::vector<int> inputs;       // their input numbers (in<k>; Random's rows keep theirs, so there may be gaps)
    bool random = false;
};
bool FindLayerPart(const Graph& g, const Node& top, LayerNodes* ln)
{
    const InputSlot* elm = top.In("elm");
    const Node* c = elm && elm->link.from && elm->link.output == 0 ? g.Find(elm->link.from) : nullptr;
    if (!c || c->type != "choose" || ValueUses(g, c->id) != 1) return false;
    const InputSlot* is = c->In("index");
    const Node* x = is && is->link.from && is->link.output == 0 && !HasAdapter(*is) ? g.Find(is->link.from) : nullptr;
    if (!x || ValueUses(g, x->id) != 1) return false;
    if (x->type == "index_table") {
        const InputSlot* xi = x->In("index");
        if (!xi || xi->link.from || HasAdapter(*xi) || x->In("offset")->link.from) return false;
    } else if (x->type != "weighted_random" || x->In("seed")->link.from) {
        return false;
    }
    LayerNodes r;
    r.choose = c->id, r.index = x->id, r.random = x->type == "weighted_random";
    for (int k = 0; k < 16; k++) {
        const InputSlot* s = c->In("in" + std::to_string(k));
        if (!s || !s->link.from) continue;
        const Node* l = g.Find(s->link.from);
        if (s->link.output != 0 || !l || l->type != "layer" || ValueUses(g, l->id) != 1) return false;
        const InputSlot* lv = l->In("layer");
        const InputSlot* lc = l->In("count");
        if (!lv || !lc || lv->link.from || lc->link.from || AsInt(lc->value) != 1) return false;
        r.layers.push_back(l->id);
        r.values.push_back((int)std::max<int64_t>(-1, AsInt(lv->value)));
        r.inputs.push_back(k);
    }
    if (r.layers.empty()) return false;
    *ln = r;
    return true;
}

// the Set part a node is the main of (null: none); `pick`: the Pick feeding its selection input (0: none)
const SetTemplate* SetPartOf(const Graph& g, const Node& n, uint32_t* expr, uint32_t* pick)
{
    for (const SetTemplate& t : SetTemplates()) {
        if (n.type != t.set || n.level != "leaves" || n.space != t.space) continue;
        const InputSlot* w = n.In("selection");
        if (!w || HasAdapter(*w)) continue;
        PickNodes pn;
        if (w->link.from ? w->link.output != 0 || !FindPick(g, w->link.from, &pn) : !w->value.b()) continue;
        *pick = w->link.from;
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
        // (the bottom too: one node into two Merge inputs is no duplication of its own, 12/01 review)
        if (Users(g, id).size() > 1) {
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
    size_t from = 0;
    if (layer && !seg.empty() && !shared) {
        // the source (Rack design 4.5): nothing in the top arrangement's elm is This Layer; Layer nodes into a
        // Choose there are the Layer part (the chain walks up into them: they are taken out of the rest)
        size_t pi = 0;
        while (pi < seg.size() && !IsPlacement(g.Find(seg[pi])->type)) pi++;
        if (pi < seg.size()) {
            const Node* top = g.Find(seg[pi]);
            LayerNodes ln;
            if (pi == 0 && !top->In("elm")->link.from) {
                parts.push_back({"layer", {}, 0, 0, 0});
            } else if (FindLayerPart(g, *top, &ln)) {
                RackPart p;
                p.kind = "layer", p.main = ln.choose;
                p.nodes = {ln.choose};
                p.nodes.insert(p.nodes.end(), ln.layers.begin(), ln.layers.end());
                p.nodes.push_back(ln.index);
                bool all = true;
                for (size_t i = 0; i < pi; i++) all &= std::find(p.nodes.begin(), p.nodes.end(), seg[i]) != p.nodes.end();
                if (all) parts.push_back(p), from = pi;
            }
        }
    }
    for (size_t i = from; i < seg.size(); i++) {
        const Node* n = g.Find(seg[i]);
        const bool free = !(shared && i == 0);
        uint32_t e = 0, pick = 0;
        RackPart p;
        TurnNodes t;
        if (free && IsPlacement(n->type)) {
            p.kind = n->type, p.nodes = {n->id}, p.main = p.bottom = n->id;
            // its Turn nodes, when they come right after it on the chain
            if (FindTurn(g, *n, &t) && i + 2 < seg.size() && seg[i + 1] == t.pos && seg[i + 2] == t.rot) {
                p.nodes = {n->id, t.pos, t.rot, t.expr}, p.bottom = t.rot;
                i += 2;
            }
        } else if (AssignNodes an; free && AssignOf(g, *n, &an, &pick)) {
            p.kind = "assign", p.nodes = {n->id, an.table}, p.main = p.bottom = n->id, p.pick = pick;
            if (an.weights) p.nodes.push_back(an.weights);
        } else if (const SetTemplate* st = free ? SetPartOf(g, *n, &e, &pick) : nullptr) {
            p.kind = st->kind, p.nodes = {n->id, e}, p.main = p.bottom = n->id, p.expr = e, p.pick = pick;
        } else {
            if (!parts.empty() && parts.back().kind == "nodes") {
                parts.back().nodes.push_back(n->id);
                parts.back().bottom = n->id;
                continue;
            }
            p.kind = "nodes", p.nodes = {n->id}, p.main = p.bottom = n->id;
        }
        // a Set part in a bracket: the Pick's row before the bracket's first part
        if (p.pick && (parts.empty() || parts.back().pick != p.pick)) {
            PickNodes pn;
            FindPick(g, p.pick, &pn);
            RackPart k;
            k.kind = "pick", k.nodes = {pn.index, p.pick}, k.main = p.pick;
            parts.push_back(k);
        }
        parts.push_back(p);
    }
    // the brackets: the Set parts under each Pick that it feeds
    for (size_t k = 0; k < parts.size(); k++) {
        if (parts[k].kind != "pick") continue;
        size_t b = k + 1;
        while (b < parts.size() && parts[b].pick == parts[k].main) b++;
        for (size_t j = k + 1; j < b; j++) parts[j].bracket = b - k == 2 ? 4 : j == k + 1 ? 1 : j + 1 == b ? 3 : 2;
    }
    return parts;
}

// a part's top and bottom chain nodes (its Set node is both for a Set part; a pick has none)
uint32_t PartTop(const RackPart& p) { return p.kind == "pick" || p.nodes.empty() ? 0 : p.nodes.front(); }
uint32_t PartBottom(const RackPart& p) { return p.bottom; }

// a part with a geometry node that something else reads too (another duplication, a second Merge input): taking it
// out or moving it would change the other one (12/01 review)
bool SharedPart(const Graph& g, const RackPart& p)
{
    for (uint32_t id : p.nodes)
        if (const Node* n = g.Find(id); n && GeoOut(g, *n) && Users(g, id).size() > 1) return true;
    return false;
}

// where part `at` of the list starts: its top node's first geometry input (nothing: the chain's end). A Pick
// starts where the first part of its bracket does.
bool InsertPoint(const Graph& g, const RackChain& c, const std::vector<RackPart>& parts, int at, uint32_t* consumer,
                 std::string* input)
{
    while (at >= 0 && at < (int)parts.size() && parts[at].kind == "pick") at++;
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
        // A label stays on its current node when the chain is edited.
        std::string label;
        for (uint32_t id : seg)
            if (const Node* n = g.Find(id); n && !n->label.empty() && label.empty()) label = n->label;
        if (!label.empty()) {
            c.name = label, c.named = true;
            continue;
        }
        std::string arr = "Nodes";
        for (uint32_t id : seg)
            if (const Node* n = g.Find(id); n && IsPlacement(n->type)) arr = TitleOf(g, n->type);
        const std::vector<RackPart> parts = PartsOf(g, seg, shared, true);
        std::string source = "Nodes";
        if (!parts.empty() && parts[0].kind == "layer") {
            source = "This Layer";
            std::set<int64_t> layers;
            for (uint32_t id : parts[0].nodes)
                if (const Node* l = g.Find(id); l && l->type == "layer") layers.insert(AsInt(l->In("layer")->value));
            if (layers.size() > 1) source = "Layers";
            else if (layers.size() == 1 && *layers.begin() >= 1) source = "Layer " + std::to_string(*layers.begin());
        }
        c.name = arr + " of " + source;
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
    // (Segment first: an argument's order of evaluation is not fixed, and MSVC read `shared` before Segment set it)
    const std::vector<uint32_t> seg = Segment(g, cs[chain].last, 0, &shared);
    return PartsOf(g, seg, shared, true);
}

std::vector<std::string> RackAddKinds()
{
    std::vector<std::string> r(std::begin(kPlacements), std::end(kPlacements));
    for (const SetTemplate& t : SetTemplates()) r.push_back(t.kind);
    r.push_back("assign");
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

std::set<uint32_t> PicksIn(const std::vector<RackPart>& parts)
{
    std::set<uint32_t> r;
    for (const RackPart& p : parts)
        if (p.kind == "pick") r.insert(p.main);
    return r;
}

// After an operation: a bracket ends at the first part that is not in it (a Set part of the same Pick further
// down leaves it), each Pick counts the nearest arrangement above it, and a Pick of `picks` that feeds nothing now
// goes (its Expression and Index).
void Tidy(Graph& g, int chain, const std::set<uint32_t>& picks)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (ChainAt(g, chain, &c, &parts, nullptr)) {
        std::set<uint32_t> closed, aimed;
        uint32_t open = 0;
        std::string place;  // the nearest arrangement above (its key)
        for (const RackPart& p : parts) {
            if (p.kind == "pick") {
                if (!aimed.insert(p.main).second) continue;
                Node* ix = g.Find(p.nodes[0]);
                const int setting = place.empty() ? 0 : 2;
                if (ix && (ix->setting != setting || ix->level != place)) ix->setting = setting, ix->level = place;
                continue;
            }
            if (IsPlacement(p.kind)) place = g.Find(p.main)->key;
            if (p.pick) {
                if (p.pick == open) continue;
                if (closed.count(p.pick)) {
                    g.Find(p.main)->In("selection")->link = {};
                    continue;
                }
                if (open) closed.insert(open);
                open = p.pick;
                continue;
            }
            if (open) closed.insert(open), open = 0;
        }
    }
    for (uint32_t e : picks) {
        if (!g.Find(e) || ValueUses(g, e) != 0) continue;
        PickNodes pn;
        if (FindPick(g, e, &pn)) RemoveNode(g, pn.index);
        RemoveNode(g, e);
    }
}

// the part's Set node's selection input (a Set part)
InputSlot* SelectionOf(Graph& g, const RackPart& p) { return g.Find(p.main)->In("selection"); }
}  // namespace

uint32_t RackAddPart(Graph& g, int chain, int at, const std::string& kind, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return 0u;
    };
    // the Merge's rack with no Merge yet: one is made, its input a takes what fed the Output (Rack design 2.1)
    if (chain < 0 && !FindMerge(g, nullptr)) {
        const Node* out = g.OutputNode();
        const InputSlot* s = out ? out->In("geometry") : nullptr;
        if (!s || !s->link.from) return fail("there is nothing to merge yet");
        const Link was = s->link;
        const uint32_t outId = out->id;
        const uint32_t m = AddNode(g, "merge", UniqueKey(g, "merge"), out->x - 200, out->y);
        g.Find(m)->In("a")->link = was;
        g.Find(outId)->In("geometry")->link = {m, 0};
    }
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
    const std::set<uint32_t> picks = PicksIn(parts);
    // above the first arrangement only an arrangement goes (a Set there would sit in its elm)
    int firstArr = -1;
    for (int k = 0; k < (int)parts.size() && firstArr < 0; k++)
        if (IsPlacement(parts[k].kind)) firstArr = k;
    // (the Merge's parts have geometry from the Merge above them: no such rule there)
    if (chain >= 0 && !IsPlacement(kind) && firstArr >= 0 && at <= firstArr) return fail("put it under an arrangement");
    if (IsPlacement(kind)) {
        const uint32_t id = AddNode(g, kind, UniqueKey(g, head + "_" + kind), x, y);
        g.Find(id)->In("elm")->link = before;
        g.Find(consumer)->In(input)->link = {id, 0};
        Tidy(g, chain, picks);  // put inside a bracket: the bracket ends above it
        return id;
    }
    if (kind == "pick") {
        // its bracket: the Set parts from here down to the first part of another kind
        std::vector<uint32_t> sets;
        for (int k = at; k < (int)parts.size() && IsSetKind(parts[k].kind); k++) sets.push_back(parts[k].main);
        if (sets.empty()) return fail("put a Pick above a Rotate, Scale, Move or Fade");
        const uint32_t ix = AddNode(g, "index", UniqueKey(g, head + "_pick_index"), x - 440, y);
        const uint32_t e = AddNode(g, "expr", UniqueKey(g, head + "_pick"), x - 220, y);
        std::string w;
        if (!SetFormula(g, e, PickFormOf(0).formula, &w)) {
            RemoveNode(g, ix), RemoveNode(g, e);
            return fail(w);
        }
        Node* en = g.Find(e);
        en->In("unit")->link = {ix, 0};
        en->In("n")->value = Value::I(2), en->In("start")->value = Value::I(0);
        for (uint32_t s : sets) g.Find(s)->In("selection")->link = {e, 0};
        Tidy(g, chain, picks);  // aims the Index; a Pick whose whole bracket moved here goes
        return e;
    }
    // put right under a Pick, or between two parts of its bracket: in the bracket
    auto joinBracket = [&](uint32_t set) {
        if (at <= 0) return;
        const RackPart& above = parts[at - 1];
        uint32_t into = above.kind == "pick" ? above.main : 0;
        if (above.pick && at < (int)parts.size() && parts[at].pick == above.pick) into = above.pick;
        if (into) g.Find(set)->In("selection")->link = {into, 0};
    };
    if (kind == "assign") {
        // Assign Layers (Rack design 4.5.1): Layer 1 for every copy to start with
        if (!before.from) return fail("put it under an arrangement");
        const uint32_t set = AddNode(g, "set_source", UniqueKey(g, head + "_assign"), x, y);
        Node* sn = g.Find(set);
        sn->level = "leaves";
        sn->In("geometry")->link = before;
        const uint32_t t = AddNode(g, "index_table", UniqueKey(g, g.Find(set)->key + ".source"), x - 220, y + 60);
        g.Find(t)->text = "0";
        g.Find(set)->In("source")->link = {t, 0};
        g.Find(consumer)->In(input)->link = {set, 0};
        joinBracket(set);
        Tidy(g, chain, picks);
        return set;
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
        joinBracket(set);
        Tidy(g, chain, picks);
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
    const std::set<uint32_t> picks = PicksIn(parts);
    if (p.kind == "pick") {
        // its parts stay, on every copy again (their selection inputs are unwired)
        for (uint32_t id : p.nodes) RemoveNode(g, id);
        Tidy(g, chain, picks);
        return true;
    }
    if (SharedPart(g, p)) return fail("another duplication uses these nodes too: change them in the node view");
    // a duplication keeps one arrangement (without it nothing would feed its end: 12/01 review)
    int arrangements = 0;
    for (const RackPart& q : parts) arrangements += IsPlacement(q.kind);
    if (chain >= 0 && IsPlacement(p.kind) && arrangements == 1) return fail("a duplication keeps one arrangement");
    // what fed its top feeds what its bottom fed
    const Node* top = g.Find(PartTop(p));
    const InputSlot* in = top ? FirstGeo(g, *top) : nullptr;
    const Link up = in ? in->link : Link{};
    uint32_t consumer = c.into;
    std::string input = c.input;
    if (part + 1 < (int)parts.size()) InsertPoint(g, c, parts, part + 1, &consumer, &input);
    g.Find(consumer)->In(input)->link = up;
    // the Macro nodes only its fields read go with it (they were made for it: Rack design 5)
    std::set<uint32_t> gone(p.nodes.begin(), p.nodes.end());
    std::map<uint32_t, int> removedMacroUses;
    for (uint32_t id : gone)
        if (const Node* n = g.Find(id))
            for (const InputSlot& s : n->inputs)
                for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]})
                    if (const Node* m = g.Find(l.from); m && MacroKindOfNode(m->type))
                        ++removedMacroUses[m->id];
    for (const auto& [id, uses] : removedMacroUses)
        if (ValueUses(g, id) == uses) gone.insert(id);
    for (uint32_t id : gone) RemoveNode(g, id);
    Tidy(g, chain, picks);  // the last part of a bracket gone: its Pick goes too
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
    if (part >= 0 && part < (int)parts.size() && parts[part].kind == "pick") return fail("a Pick does not move");
    const std::set<uint32_t> picks = PicksIn(parts);
    // across a Pick: a Set part goes out of its bracket (up) or into it (down); the chain stays
    if (parts[a].kind == "pick" || parts[b].kind == "pick") {
        const bool in = parts[b].kind == "pick";
        const RackPart& s = in ? parts[a] : parts[b];
        if (!IsSetKind(s.kind)) return fail("only a Rotate, Scale, Move or Fade goes in or out of a Pick");
        SelectionOf(g, s)->link = in ? Link{parts[b].main, 0} : Link{};
        Tidy(g, chain, picks);
        return true;
    }
    // no Set part may end above the first arrangement (it would sit in its elm); the Merge's parts may
    if (chain >= 0) {
        std::vector<std::string> kinds;
        for (const RackPart& p : parts) kinds.push_back(p.kind);
        std::swap(kinds[a], kinds[b]);
        for (const std::string& k : kinds) {
            if (IsPlacement(k)) break;
            if (IsSetKind(k)) return fail("a Rotate, Scale, Move or Fade goes under an arrangement");
        }
    }
    const RackPart A = parts[a], B = parts[b];
    // ... -> A -> B -> next  becomes  ... -> B -> A -> next; a part whose top takes no geometry (a Layer node heading
    // a Nodes part) or is read elsewhere too does not move (12/01 review: a right-click crashed on it)
    const Node* topA = g.Find(PartTop(A));
    const Node* topB = g.Find(PartTop(B));
    InputSlot* aIn = topA ? const_cast<InputSlot*>(FirstGeo(g, *topA)) : nullptr;
    InputSlot* bIn = topB ? const_cast<InputSlot*>(FirstGeo(g, *topB)) : nullptr;
    if (!aIn || !bIn || !PartBottom(A) || !PartBottom(B) || SharedPart(g, A) || SharedPart(g, B))
        return fail(dir < 0 ? "this part cannot move up" : "this part cannot move down");
    // two Set parts: the place decides the bracket (the moved one takes the other's)
    if (IsSetKind(A.kind) && IsSetKind(B.kind) && A.pick != B.pick) std::swap(SelectionOf(g, A)->link, SelectionOf(g, B)->link);
    uint32_t consumer = c.into;
    std::string input = c.input;
    if (b + 1 < (int)parts.size()) InsertPoint(g, c, parts, b + 1, &consumer, &input);
    const Link intoA = aIn->link;
    bIn->link = intoA;
    aIn->link = {PartBottom(B), 0};
    g.Find(consumer)->In(input)->link = {PartBottom(A), 0};
    Tidy(g, chain, picks);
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
    // on the first arrangement: the Layer part's nodes above it are made anew by its rows (12/01 review)
    uint32_t at = seg[0];
    for (auto it = seg.rbegin(); it != seg.rend(); ++it)
        if (const Node* n = g.Find(*it); n && IsPlacement(n->type)) at = *it;
    for (uint32_t id : seg) g.Find(id)->label.clear();
    g.Find(at)->label = name;
    return true;
}

// ---- Turn and Pick (Rack design 2.4, 2.5) ----
double RackTurn(const Graph& g, uint32_t placement)
{
    const Node* p = g.Find(placement);
    TurnNodes t;
    if (!p || !FindTurn(g, *p, &t)) return 0;
    return AsFloat(g.Find(t.expr)->In("turn")->value);
}

bool RackSetTurn(Graph& g, uint32_t placement, double degrees)
{
    const Node* p = g.Find(placement);
    if (!p || !IsPlacement(p->type) || !std::isfinite(degrees)) return false;
    TurnNodes t;
    if (FindTurn(g, *p, &t)) {
        if (degrees != 0) return SetConst(g, t.expr, "turn", degrees);
        // back to 0: the nodes go, the arrangement feeds what they fed
        for (const auto& [c, in] : Users(g, t.rot)) g.Find(c)->In(in)->link = {placement, 0};
        RemoveNode(g, t.rot), RemoveNode(g, t.pos), RemoveNode(g, t.expr);
        return true;
    }
    if (degrees == 0) return true;
    const auto users = Users(g, placement);
    if (users.size() != 1) return false;
    const std::string key = p->key;
    std::string head = ChainHead(*p);
    if (head.empty()) head = key;
    const double px = p->x, py = p->y;
    const uint32_t sp = AddNode(g, "set_position", UniqueKey(g, head + "_set_position"), px + 120, py + 60);
    const uint32_t sr = AddNode(g, "set_rotation", UniqueKey(g, head + "_set_rotation"), px + 240, py + 60);
    const uint32_t e = AddNode(g, "expr", UniqueKey(g, g.Find(sp)->key + ".turn"), px + 60, py + 160);
    std::string w;
    if (!SetFormula(g, e, kTurnFormula, &w) || !SetConst(g, e, "turn", degrees)) {
        RemoveNode(g, sp), RemoveNode(g, sr), RemoveNode(g, e);
        return false;
    }
    const int po = OutputIndex(g, *g.Find(e), "p"), ro = OutputIndex(g, *g.Find(e), "r");
    Node* a = g.Find(sp);
    a->level = key;
    a->In("geometry")->link = {placement, 0};
    a->In("position")->link = {e, po};
    Node* b = g.Find(sr);
    b->level = key;
    b->In("geometry")->link = {sp, 0};
    b->In("rotation")->link = {e, ro};
    g.Find(users[0].first)->In(users[0].second)->link = {sr, 0};
    return true;
}

bool RackSetPick(Graph& g, int chain, int part, const RackPick& pick)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, nullptr) || part < 0 || part >= (int)parts.size() || parts[part].kind != "pick")
        return false;
    if (!std::isfinite(pick.a) || !std::isfinite(pick.b)) return false;
    const uint32_t e = parts[part].main;
    std::string w;
    if (!SetFormula(g, e, PickFormOf(pick.mode).formula, &w)) return false;
    Node* n = g.Find(e);
    auto whole = [](double v) { return Value::I((int64_t)std::llround(v)); };
    switch (std::clamp(pick.mode, 0, 3)) {
    case 0:
        n->In("n")->value = Value::I(std::max<int64_t>(1, std::llround(pick.a)));
        n->In("start")->value = whole(pick.b);
        break;
    case 1:
        n->In("percent")->value = Value::F(pick.a);
        n->In("key")->value = Value::I((int64_t)(pick.seed & 0x7fffffffffffffffull));
        break;
    case 2: n->In("n")->value = whole(pick.a); break;
    case 3:
        n->In("first")->value = whole(pick.a);
        n->In("last")->value = whole(pick.b);
        break;
    }
    return true;
}

bool RackPickOf(const Graph& g, int chain, int part, RackPick* pick)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, nullptr) || part < 0 || part >= (int)parts.size() || parts[part].kind != "pick")
        return false;
    PickNodes pn;
    if (!FindPick(g, parts[part].main, &pn)) return false;
    const Node* n = g.Find(pn.expr);
    auto at = [&](const char* name) { return AsFloat(n->In(name)->value); };
    RackPick r;
    r.mode = pn.mode;
    switch (pn.mode) {
    case 0: r.a = at("n"), r.b = at("start"); break;
    case 1: r.a = at("percent"), r.seed = (uint64_t)at("key"); break;
    case 2: r.a = at("n"), r.b = 0; break;
    case 3: r.a = at("first"), r.b = at("last"); break;
    }
    *pick = r;
    return true;
}

std::string RackUnitNoun(const Graph& g, int chain, int part)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, nullptr) || part < 0 || part >= (int)parts.size()) return "";
    // the nearest arrangement above counts; what it holds is the unit (the next arrangement above it, else a copy)
    int k = part - 1;
    while (k >= 0 && !IsPlacement(parts[k].kind)) k--;
    for (int j = k - 1; j >= 0; j--) {
        if (!IsPlacement(parts[j].kind)) continue;
        static const std::map<std::string, std::string> nouns = {{"grid", "grid"},     {"circle", "ring"},
                                                                 {"line", "line"},     {"polar", "ring"},
                                                                 {"sphere", "sphere"}, {"fibonacci", "spiral"},
                                                                 {"point", "copy"}};
        auto it = nouns.find(parts[j].kind);
        return it == nouns.end() ? "copy" : it->second;
    }
    return "copy";
}

// ---- the Layer part (Rack design 4.5) ----
namespace {
std::vector<double> Numbers(const std::string& text)
{
    std::vector<double> r;
    const char* p = text.c_str();
    while (*p) {
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        if (end == p) {
            ++p;
            continue;
        }
        r.push_back(v);
        p = end;
    }
    return r;
}
std::string Joined(const std::vector<double>& v)
{
    std::string s;
    for (double x : v) {
        char b[32];
        std::snprintf(b, sizeof(b), "%.10g", x);
        s += (s.empty() ? "" : " ") + std::string(b);
    }
    return s;
}
// the first arrangement of a duplication's parts (0: none)
uint32_t TopArrangement(const std::vector<RackPart>& parts)
{
    for (const RackPart& p : parts)
        if (IsPlacement(p.kind)) return p.main;
    return 0;
}
}  // namespace

bool RackLayer(const Graph& g, int chain, RackLayerSpec* out)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (chain < 0 || !ChainAt(g, chain, &c, &parts, nullptr) || parts.empty() || parts[0].kind != "layer") return false;
    RackLayerSpec s;
    if (!parts[0].main) {
        s.rows = {{-1, 1}};
        *out = s;
        return true;
    }
    LayerNodes ln;
    const Node* top = g.Find(TopArrangement(parts));
    if (!top || !FindLayerPart(g, *top, &ln)) return false;
    const Node* x = g.Find(ln.index);
    const std::vector<double> nums = Numbers(x->text);
    if (ln.random) {
        s.random = true;
        s.seed = (int)AsInt(x->In("seed")->value);
        for (size_t i = 0; i < ln.values.size(); i++) s.rows.push_back({ln.values[i], i < nums.size() ? nums[i] : 0, ln.inputs[i]});
    } else {
        s.start = (int)AsInt(x->In("offset")->value) + 1;
        const int64_t m = (int64_t)ln.values.size();
        for (double t : nums) {
            const int layer = ln.values[(size_t)((((int64_t)std::llround(t) % m) + m) % m)];
            if (!s.rows.empty() && s.rows.back().layer == layer) s.rows.back().n += 1;
            else s.rows.push_back({layer, 1});
        }
    }
    *out = s;
    return true;
}

bool RackSetLayer(Graph& g, int chain, const RackLayerSpec& spec)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (chain < 0 || !ChainAt(g, chain, &c, &parts, nullptr) || parts.empty() || parts[0].kind != "layer") return false;
    const uint32_t top = TopArrangement(parts);
    if (!top) return false;
    // the Choose's inputs, and the table (In sequence) or the weights (Random)
    std::vector<int> inputs;
    std::vector<double> numbers;
    for (const RackLayerRow& r : spec.rows) {
        if (r.layer != -1 && (r.layer < 1 || r.layer > kNumLayers)) return false;
        auto at = std::find(inputs.begin(), inputs.end(), r.layer);
        if (spec.random || at == inputs.end()) inputs.push_back(r.layer), at = inputs.end() - 1;
        if (spec.random) numbers.push_back(std::max(0.0, r.n));
        else
            for (int64_t k = 0; k < std::max<int64_t>(1, std::llround(r.n)); k++) numbers.push_back((double)(at - inputs.begin()));
    }
    if (inputs.size() > 16) return false;
    // the Choose's input of each: In sequence in order; Random a row's own (kept, so the other rows' copies stay
    // when a row goes or comes: Rack design 4.4), new rows the free ones; the weights in the inputs' order
    std::vector<int> slots(inputs.size());
    for (size_t i = 0; i < slots.size(); i++) slots[i] = (int)i;
    if (spec.random) {
        std::vector<char> used(16, 0);
        for (size_t i = 0; i < slots.size(); i++) {
            const int k = spec.rows[i].key;
            slots[i] = k >= 0 && k < 16 && !used[(size_t)k] ? k : -1;
            if (slots[i] >= 0) used[(size_t)slots[i]] = 1;
        }
        for (size_t i = 0; i < slots.size(); i++)
            for (int k = 0; slots[i] < 0 && k < 16; k++)
                if (!used[(size_t)k]) slots[i] = k, used[(size_t)k] = 1;
        std::vector<size_t> order(slots.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return slots[a] < slots[b]; });
        std::vector<int> in2, s2;
        std::vector<double> n2;
        for (size_t i : order) in2.push_back(inputs[i]), s2.push_back(slots[i]), n2.push_back(numbers[i]);
        inputs = in2, slots = s2, numbers = n2;
    }
    for (uint32_t id : parts[0].nodes) RemoveNode(g, id);
    g.Find(top)->In("elm")->link = {};
    const bool simple = spec.rows.empty() || (spec.rows.size() == 1 && spec.rows[0].layer == -1 && (spec.random || numbers.size() == 1));
    if (simple) return true;
    const Node* p = g.Find(top);
    std::string head = ChainHead(*p);
    if (head.empty()) head = "g";
    const double x = p->x - 260, y = p->y;
    const uint32_t ch = AddNode(g, "choose", UniqueKey(g, head + "_choose"), x, y);
    for (size_t i = 0; i < inputs.size(); i++) {
        const uint32_t l = AddNode(g, "layer", UniqueKey(g, head + "_layer"), x - 220, y - 60 + 70.0 * (double)i);
        g.Find(l)->In("layer")->value = Value::I(inputs[i]);
        g.Find(ch)->In("in" + std::to_string(slots[i]))->link = {l, 0};
    }
    const std::string ckey = g.Find(ch)->key;
    const uint32_t ix = AddNode(g, spec.random ? "weighted_random" : "index_table", UniqueKey(g, ckey + ".index"), x - 220, y + 90);
    Node* xn = g.Find(ix);
    xn->text = Joined(numbers);
    if (spec.random) xn->In("seed")->value = Value::I(spec.seed);
    else xn->In("offset")->value = Value::I(spec.start - 1);
    g.Find(ch)->In("index")->link = {ix, 0};
    g.Find(top)->In("elm")->link = {ch, 0};
    return true;
}

std::string RackLayerPreview(const RackLayerSpec& spec, int copies)
{
    if (spec.random) return "";
    std::vector<int> order;
    for (const RackLayerRow& r : spec.rows)
        for (int64_t k = 0; k < std::max<int64_t>(1, std::llround(r.n)); k++) order.push_back(r.layer);
    if (order.empty() || copies <= 0) return "";
    const int64_t m = (int64_t)order.size(), off = (((int64_t)spec.start - 1) % m + m) % m;
    std::string s;
    for (int64_t i = 0; i < copies; i++) {
        if (i && i % m == 0) s += " \xE2\x94\x82";  // │ between rounds
        const int layer = order[(size_t)((i + off) % m)];
        s += (s.empty() ? "" : " ") + (layer < 1 ? std::string("T") : std::to_string(layer));
    }
    return s + " \xE2\x80\xA6";  // …
}

// ---- the Assign Layers part (Rack design 4.5.1) ----
bool RackAssign(const Graph& g, int chain, int part, RackLayerSpec* out)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, nullptr) || part < 0 || part >= (int)parts.size() || parts[part].kind != "assign")
        return false;
    AssignNodes an;
    uint32_t pick = 0;
    if (!AssignOf(g, *g.Find(parts[part].main), &an, &pick)) return false;
    const Node* t = g.Find(an.table);
    const std::vector<double> layers = Numbers(t->text);  // the table holds the layers (0 = Layer 1, -1 This Layer)
    auto shown = [](double v) { return v < 0 ? -1 : (int)std::llround(v) + 1; };
    RackLayerSpec s;
    if (an.weights) {
        const Node* w = g.Find(an.weights);
        const std::vector<double> weights = Numbers(w->text);
        s.random = true;
        s.seed = (int)AsInt(w->In("seed")->value);
        for (size_t i = 0; i < layers.size(); i++) s.rows.push_back({shown(layers[i]), i < weights.size() ? weights[i] : 0});
    } else {
        s.start = (int)AsInt(t->In("offset")->value) + 1;
        for (double v : layers) {
            if (!s.rows.empty() && s.rows.back().layer == shown(v)) s.rows.back().n += 1;
            else s.rows.push_back({shown(v), 1});
        }
    }
    *out = s;
    return true;
}

bool RackSetAssign(Graph& g, int chain, int part, const RackLayerSpec& spec)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (!ChainAt(g, chain, &c, &parts, nullptr) || part < 0 || part >= (int)parts.size() || parts[part].kind != "assign")
        return false;
    std::vector<double> table, weights;
    for (const RackLayerRow& r : spec.rows) {
        if (r.layer != -1 && (r.layer < 1 || r.layer > kNumLayers)) return false;
        const double v = r.layer < 0 ? -1 : r.layer - 1;
        if (spec.random) table.push_back(v), weights.push_back(std::max(0.0, r.n));
        else
            for (int64_t k = 0; k < std::max<int64_t>(1, std::llround(r.n)); k++) table.push_back(v);
    }
    if (table.empty()) table.push_back(-1);  // no rows: This Layer
    // the Set Source stays (its place, its Pick); its numbers are made anew
    for (size_t i = 2; i < parts[part].nodes.size(); i++) RemoveNode(g, parts[part].nodes[i]);
    Node* t = g.Find(parts[part].nodes[1]);
    t->text = Joined(table);
    t->In("index")->link = {};
    t->In("offset")->value = Value::I(spec.random ? 0 : spec.start - 1);
    if (spec.random) {
        const double x = t->x - 220, y = t->y;
        const std::string key = t->key;
        const uint32_t w = AddNode(g, "weighted_random", UniqueKey(g, key + ".index"), x, y);
        g.Find(w)->text = Joined(weights);
        g.Find(w)->In("seed")->value = Value::I(spec.seed);
        g.Find(parts[part].nodes[1])->In("index")->link = {w, 0};
    }
    return true;
}

// ---- the values' fields (Rack design 2.3) ----
namespace {
std::string ValueText(const Value& v)
{
    char b[96];
    switch (v.type) {
    case Type::Int: std::snprintf(b, sizeof(b), "%lld", (long long)v.i); return b;
    case Type::Bool: return v.b() ? "On" : "Off";
    case Type::Float: std::snprintf(b, sizeof(b), "%.6g", std::fabs(v.f) < 1e-12 ? 0.0 : v.f); return b;
    case Type::Vector: std::snprintf(b, sizeof(b), "%.6g, %.6g, %.6g", v.v.x, v.v.y, v.v.z); return b;
    default: return "\xE2\x80\xA6";  // …
    }
}
// a Macro / Int Macro node: its colour's number (k, or 100 + k) and the name shown faint ("Spread", else "M3")
bool MacroOf(const Graph& g, uint32_t id, int* code, std::string* name)
{
    const Node* m = g.Find(id);
    if (!m || (m->type != "macro" && m->type != "int_macro") || m->setting < 1 || m->setting > 32) return false;
    const bool isInt = m->type == "int_macro";
    const int k = m->setting;
    *code = MacroColourCode(isInt, k);
    const std::string t = MacroTitle(isInt, k, (isInt ? g.intMacros : g.macros)[k - 1].name);
    const size_t p = t.find(" (");
    *name = p == std::string::npos ? t : t.substr(p + 2, t.size() - p - 3);
    return true;
}
}  // namespace

RackValue RackValueOf(const Graph& g, uint32_t node, const std::string& input, int axis, const EvalContext& ctx)
{
    RackValue r;
    const Node* n = g.Find(node);
    const InputSlot* s = n ? n->In(input) : nullptr;
    if (!s) return r;
    Link link = s->link;
    Value constant = s->value;
    const bool row = axis >= 0 && axis < 3;
    auto component = [&](const Value& v) {
        Value x;
        if (!row || !Convert(v, Type::Vector, &x)) return v;
        return Value::F(axis == 0 ? x.v.x : axis == 1 ? x.v.y : x.v.z);
    };
    if (row && !link.from) link = s->part[axis];
    if (!link.from) {
        r.text = ValueText(component(constant));
        return r;
    }
    int code = 0;
    std::string name;
    const Node* from = g.Find(link.from);
    if (!from) return r;
    if (MacroOf(g, link.from, &code, &name)) {
        r.macro = code, r.name = name;
    } else {
        r.formula = true, r.editable = false;
        // a formula of one macro takes its colour
        std::set<uint32_t> macros;
        for (const InputSlot& in : from->inputs)
            if (in.link.from && MacroOf(g, in.link.from, &code, &name)) macros.insert(in.link.from);
        if (macros.size() == 1) MacroOf(g, *macros.begin(), &r.macro, &r.name);
    }
    // one value for every copy, or one per copy (a field: its formula is shown)
    dxg::EvalResult res;
    Evaluator ev(g, ctx, res);
    auto two = std::make_shared<Geometry>(MakePoints(2));
    two->id = {1, 2};
    const Column c = ev.Field(link.from, link.output, two);
    if (c.size() == 1) {
        r.text = ValueText(component(c.Get(0)));
        return r;
    }
    r.field = true;
    r.text = "\xC6\x92 " + (from->type == "expr" ? RackFormulaShown(g, from->id) : ExprText(g, link.from, link.output));
    return r;
}

std::string RackFormulaShown(const Graph& g, uint32_t exprNode)
{
    const Node* e = g.Find(exprNode);
    if (!e || e->type != "expr") return "";
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(e->text, &lines, &d)) return e->text;
    std::map<std::string, std::string> names;  // input -> the macro's name
    for (const InputSlot& in : e->inputs) {
        int code = 0;
        std::string name;
        if (in.link.from && MacroOf(g, in.link.from, &code, &name)) names[in.name] = name;
    }
    std::function<void(Expr&)> rename = [&](Expr& x) {
        if (x.kind == Expr::Name) {
            auto it = names.find(x.text);
            if (it != names.end()) x.text = it->second;
        }
        for (auto& a : x.args) rename(*a);
        for (auto& a : x.named) rename(*a.second);
    };
    std::string s;
    for (const FormulaLine& l : lines) {
        std::unique_ptr<Expr> x;
        if (!ParseExpr(PrintExpr(*l.expr), &x, &d)) return e->text;
        rename(*x);
        const bool named = lines.size() > 1 || l.name != "value";
        s += (s.empty() ? "" : "; ") + (named ? l.name + " = " : std::string()) + PrintExpr(*x);
    }
    return s;
}

std::string RackFormulaTyped(const Graph& g, const std::string& text)
{
    auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    // the macros' names, longest first (one may hold another: "Spread" in "Spread X")
    std::vector<std::pair<std::string, std::string>> names;
    for (int pass = 0; pass < 2; pass++) {
        const bool isInt = pass == 1;
        const auto& ms = isInt ? g.intMacros : g.macros;
        for (int k = 0; k < (isInt ? kNumIntMacros : kNumMacros) && k < 32; k++)
            if (!ms[k].name.empty()) names.push_back({ms[k].name, std::string(isInt ? "i" : "m") + std::to_string(k + 1)});
    }
    std::stable_sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    std::string s = text;
    for (const auto& [name, tag] : names) {
        for (size_t at = 0; (at = s.find(name, at)) != std::string::npos;) {
            const size_t end = at + name.size();
            if ((at > 0 && word(s[at - 1])) || (end < s.size() && word(s[end]))) {
                at = end;
                continue;
            }
            s.replace(at, name.size(), tag);
            at += tag.size();
        }
    }
    // the tags as the rack shows them: M3, I1
    std::string r;
    for (size_t i = 0; i < s.size();) {
        if (!word(s[i])) {
            r += s[i++];
            continue;
        }
        size_t j = i;
        while (j < s.size() && word(s[j])) j++;
        std::string w = s.substr(i, j - i);
        if (w.size() >= 2 && (w[0] == 'M' || w[0] == 'I') && std::all_of(w.begin() + 1, w.end(), [](char c) { return std::isdigit((unsigned char)c); }))
            w[0] = (char)std::tolower((unsigned char)w[0]);
        r += w;
        i = j;
    }
    return r;
}

bool RackSetValueText(Graph& g, uint32_t node, const std::string& input, const std::string& text, std::string* why)
{
    auto fail = [&](const std::string& m) {
        if (why) *why = m;
        return false;
    };
    std::string w;
    if (SetConstText(g, node, input, text, &w)) return true;  // a number, or a formula of numbers
    const std::string formula = RackFormulaTyped(g, text);
    std::vector<FormulaLine> lines;
    Diag d;
    if (!ParseFormula(formula, &lines, &d)) return fail(w.empty() ? "cannot read " + text : w);
    const Graph before = g;
    if (!ConnectExpression(g, node, input)) return fail("no formula goes in " + input);
    // the Expression just wired in: the input's (or its row's) wire
    const Node* n = g.Find(node);
    std::string base = input;
    int axis = -1;
    if (PartName(input, &base, &axis) && !n->In(base)) base = input, axis = -1;
    const InputSlot* s = n->In(base);
    const uint32_t ex = !s ? 0 : axis >= 0 ? s->part[axis].from : s->link.from;
    std::string err;
    if (!ex || !SetFormula(g, ex, formula, &err)) {
        g = before;
        return fail("formula: " + err);
    }
    // a name that is no macro and nothing the element has would be an input wired to nothing
    for (const InputSlot& in : g.Find(ex)->inputs)
        if (!in.link.from) {
            const std::string name = in.name;
            g = before;
            return fail("no macro is called " + name);
        }
    return true;
}

uint32_t MacroColour(int macro)
{
    static const uint32_t palette[8] = {0xE0745A, 0xE3B341, 0x8DC255, 0x45BFB0, 0x5B9BE8, 0xA98BE8, 0xE57FB8, 0xB0B0B0};
    const int k = macro % 100;
    return palette[(std::max(1, k) - 1) % 8];
}

bool RackResetToSimple(Graph& g, int chain)
{
    RackChain c;
    std::vector<RackPart> parts;
    if (chain < 0 || !ChainAt(g, chain, &c, &parts, nullptr) || parts.empty() || parts[0].kind != "nodes") return false;
    const uint32_t top = TopArrangement(parts);
    const Node* p = g.Find(top);
    const InputSlot* elm = p ? p->In("elm") : nullptr;
    if (!elm || !elm->link.from) return false;
    // what the elm reads, through every wire
    std::set<uint32_t> up;
    std::vector<uint32_t> todo = {elm->link.from};
    while (!todo.empty()) {
        const uint32_t id = todo.back();
        todo.pop_back();
        const Node* n = g.Find(id);
        if (!n || !up.insert(id).second) continue;
        for (const InputSlot& s : n->inputs) {
            if (s.link.from) todo.push_back(s.link.from);
            for (const Link& l : s.part)
                if (l.from) todo.push_back(l.from);
        }
    }
    // the layers it reads: the Choose's inputs in order, or the Layer itself
    RackLayerSpec spec;
    auto add = [&](const Node* l) {
        if (!l || l->type != "layer") return;
        const int64_t first = AsInt(l->In("layer")->value), count = std::max<int64_t>(1, AsInt(l->In("count")->value));
        for (int64_t k = 0; k < (first < 1 ? 1 : count); k++) spec.rows.push_back({first < 1 ? -1 : (int)(first + k), 1});
    };
    const Node* src = g.Find(elm->link.from);
    if (src && src->type == "choose") {
        for (int k = 0; k < 16; k++)
            if (const InputSlot* s = src->In("in" + std::to_string(k)); s && s->link.from) add(g.Find(s->link.from));
    } else {
        add(src);
    }
    // the nodes only it reads go (one used elsewhere too stays)
    std::set<uint32_t> gone = up;
    for (bool changed = true; changed;) {
        changed = false;
        for (uint32_t id : std::vector<uint32_t>(gone.begin(), gone.end())) {
            bool outside = false;
            for (const Node& n : g.nodes) {
                if (n.id == top || gone.count(n.id)) continue;
                for (const InputSlot& s : n.inputs) {
                    outside |= s.link.from == id;
                    for (const Link& l : s.part) outside |= l.from == id;
                }
            }
            if (outside) gone.erase(id), changed = true;
        }
    }
    for (uint32_t id : gone) RemoveNode(g, id);
    g.Find(top)->In("elm")->link = {};
    return RackSetLayer(g, chain, spec);
}

}  // namespace dx5
