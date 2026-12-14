// DupliX 2 (design 08; plan F4a): the rack's units from the graph.
#include "dxg6/rack2.h"

#include <algorithm>
#include <cstdlib>
#include <map>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

namespace rackx {

constexpr int kMaxGroupDepth = 32;

// the node in n's first geometry input (0: none)
uint32_t Up(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    const int k = d ? d->FirstGeometryInput() : -1;
    const InputSlot* s = k >= 0 ? n.In(d->inputs[(size_t)k].name) : nullptr;
    return s ? s->link.from : 0;
}

int GeoInputs(const NodeDef& d)
{
    int k = 0;
    for (const InputDef& in : d.inputs) k += in.type == Type::Geometry;
    return k;
}

// the places that take id's geometry: geometry inputs, and a container's results
int GeoReaders(const Graph& g, uint32_t id)
{
    int k = 0;
    for (const Node& n : g.nodes) {
        const NodeDef* d = DefFor(g, n.type);
        for (size_t i = 0; d && i < d->inputs.size(); i++)
            if (d->inputs[i].type == Type::Geometry)
                if (const InputSlot* s = n.In(d->inputs[i].name); s && s->link.from == id) k++;
        for (uint32_t r : n.results) k += r == id;
    }
    return k;
}

bool IsLayerSource(const Node& n) { return n.type == "layer" || n.type == "layer_range"; }


// the head of the chain that ends at `end`: walking up, stopping at a candidate merge (what it receives is its lanes')
const Node* HeadOf(const Graph& g, uint32_t end)
{
    const Node* x = g.Find(end);
    for (size_t steps = 0; x && !IsCandidateMerge(*x) && steps <= g.nodes.size(); ++steps) {
        const uint32_t up = Up(g, *x);
        if (!up) break;
        x = g.Find(up);
    }
    return x;
}

// a user's group called as a source: given no geometry (08 "自分のグループを並べた候補の merge"; every group read from
// code has a geometry parameter, so it is the call that tells: final review of plan F4a, I4; plan F4b Ruling)
bool IsSourceGroupCall(const Graph& g, const Node& n, int guard)
{
    (void)guard;
    return FindUserGroup(g, n.type) && !Up(g, n);
}

// a candidate merge whose every lane is one source (08 "Layers"; D46). The reader puts a group call that only one lane
// starts with before the merge (plan E, decision 3): that lane's result is 0 and the call is the merge's input.
bool IsLayersMerge(const Graph& g, const Node& m, int guard)
{
    if (!IsCandidateMerge(m) || m.results.empty()) return false;
    const Node* shared = Up(g, m) ? g.Find(Up(g, m)) : nullptr;
    if (shared && (Up(g, *shared) || GeoReaders(g, shared->id) != 1 || !IsSourceGroupCall(g, *shared, guard))) return false;
    for (uint32_t r : m.results) {
        if (!r && shared) continue;
        const Node* x = g.Find(r);
        if (!x || x->owner != m.id || Up(g, *x) || !(IsLayerSource(*x) || IsSourceGroupCall(g, *x, guard))) return false;
    }
    return true;
}


// the change of depth along the chain that ends at `end` (stopping at a candidate merge, whose lanes count)
int ChainDepth(const Graph& g, uint32_t end, int guard)
{
    int sum = 0;
    const Node* x = g.Find(end);
    for (size_t steps = 0; x && steps <= g.nodes.size(); ++steps) {
        sum += DepthOfNode(g, *x, guard);
        if (IsCandidateMerge(*x)) break;
        const uint32_t up = Up(g, *x);
        x = up ? g.Find(up) : nullptr;
    }
    return sum;
}

// the change of depth of a unit (02 "3 つの種類"): a map's is its chain's, a merge's its deepest lane's, an iterate's
// the sign of its chain's (Ruling), a user's group's the sum along its body
int DepthOfNode(const Graph& g, const Node& n, int guard)
{
    if (guard > kMaxGroupDepth) return 0;
    if (n.type == "flatten") return -1;
    if (n.type == "map" || n.type == "iterate") {
        const int inner = n.results.empty() || !n.results[0] ? 0 : ChainDepth(g, n.results[0], guard + 1);
        return n.type == "map" ? inner : (inner > 0) - (inner < 0);
    }
    if (n.type == "merge") {
        bool any = false;
        int best = 0;
        for (uint32_t r : n.results) {
            const uint32_t end = r ? r : (IsCandidateMerge(n) ? Up(g, n) : 0);
            const int d = end ? ChainDepth(g, end, guard + 1) : 0;
            best = any ? std::max(best, d) : d, any = true;
        }
        return best;
    }
    if (const UserGroup* u = FindUserGroup(g, n.type)) return u->body ? ChainDepth(*u->body, u->result, guard + 1) : 0;
    const NodeDef* d = DefFor(g, n.type);
    return d && d->category == "Generate" ? 1 : 0;
}

int Sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

// a value the rack can show in a field: a constant, a formula, or a wire from a macro, a named value or a parameter
bool FieldSource(const Graph& g, uint32_t from)
{
    if (!from) return true;
    const Node* n = g.Find(from);
    return n && (MacroKindOfNode(n->type) || n->type == "expr" || n->type == "param");
}
bool FieldInput(const Graph& g, const InputSlot& s)
{
    if (!FieldSource(g, s.link.from)) return false;
    for (const Link& l : s.part)
        if (!FieldSource(g, l.from)) return false;
    return true;
}

std::string Title(const Graph& g, const Node& n)
{
    if (FindUserGroup(g, n.type)) return n.type;
    const NodeDef* d = DefFor(g, n.type);
    return d && !d->label.empty() ? d->label : n.type;
}

std::vector<RackField> FieldsOf(const Graph& g, const Node& n, const NodeDef& d)
{
    std::vector<RackField> f;
    if (n.type == "map") f.push_back({"#level", -1, "Level", false});
    bool selection = false;
    for (const InputDef& in : d.inputs) {
        if (in.type == Type::Geometry) continue;
        if (in.name == "selection") {
            selection = true;
            continue;
        }
        const std::string label = InputLabel(in);
        if (in.HasXYZComponents())
            for (int a = 0; a < in.dims && a < 3; a++) f.push_back({in.name, a, label, false});
        else
            f.push_back({in.name, -1, label, false});
    }
    (void)g;
    if (selection) f.push_back({"selection", -1, "Selection", true});
    return f;
}

RackUnit TextUnit(const Graph& g, const Node& n)
{
    RackUnit u;
    u.kind = RackUnit::Text, u.node = n.id, u.text = UnitCode(g, n.id);
    return u;
}

std::vector<RackUnit> Chain(const Graph& g, uint32_t end, uint32_t owner, int lane, bool bodyLayers, bool inMap);

RackUnit UnitOf(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    if (n.type == "pick") {
        // a Pick Layer: its value in the fixed shape over a Layers upstream (plan F4b)
        PickLayerSpec s;
        if (!ReadPickLayer(g, n.id, &s)) return TextUnit(g, n);
        RackUnit u;
        u.kind = RackUnit::Call, u.node = n.id, u.name = "Pick Layer";
        u.fields = {{"selection", -1, "Selection", true}};
        return u;
    }
    if (n.type == "set_layer") {
        // a Set Layer: its value in the fixed shape (plan F4d)
        SetLayerSpec s;
        if (!ReadSetLayer(g, n.id, &s)) return TextUnit(g, n);
        RackUnit u;
        u.kind = RackUnit::Call, u.node = n.id, u.name = "Set Layer";
        u.fields = {{"selection", -1, "Selection", true}};
        return u;
    }
    if (!d || GeoInputs(*d) != 1) return TextUnit(g, n);
    for (const InputDef& in : d->inputs)
        if (in.type != Type::Geometry)
            if (const InputSlot* s = n.In(in.name); s && !FieldInput(g, *s)) return TextUnit(g, n);
    RackUnit u;
    u.node = n.id, u.name = Title(g, n), u.fields = FieldsOf(g, n, *d), u.canOpen = d->group;
    if (n.type == "merge") {
        u.kind = RackUnit::Merge;
        for (size_t k = 0; k < n.results.size(); k++)
            u.lanes.push_back(Chain(g, n.results[k], n.id, (int)k, false, false));
        return u;
    }
    if (n.type == "map" || n.type == "iterate") {
        u.kind = n.type == "map" ? RackUnit::Map : RackUnit::Iterate;
        u.lanes.push_back(Chain(g, n.results.empty() ? 0 : n.results[0], n.id, 0, false, n.type == "map"));
        return u;
    }
    u.depth = Sign(DepthOfNode(g, n));
    if (n.type == "set_attr") u.text = n.text;
    if (n.type == "flatten") u.text = n.level;
    if (u.depth > 0) u.kind = RackUnit::Placement;
    else if (FindUserGroup(g, n.type)) u.kind = RackUnit::Group;
    else u.kind = RackUnit::Call;
    return u;
}

// the units of the chain that ends at `end` in container owner's lane (top first)
std::vector<RackUnit> Chain(const Graph& g, uint32_t end, uint32_t owner, int lane, bool bodyLayers, bool inMap)
{
    std::vector<const Node*> nodes;  // bottom first
    bool stopped = false;
    for (const Node* x = g.Find(end); x && x->owner == owner && x->lane == lane && nodes.size() <= g.nodes.size();) {
        if (x->id != end && GeoReaders(g, x->id) >= 2) {
            stopped = true;  // read in two places: shown as text, and the walk stops
            nodes.push_back(x);
            break;
        }
        nodes.push_back(x);
        if (IsCandidateMerge(*x)) break;  // what it receives is its lanes' (a call the reader put before it)
        const uint32_t up = Up(g, *x);
        x = up ? g.Find(up) : nullptr;
    }
    // inside a map, which units write each copy: along the whole chain, as dx6_map.cpp evaluates it (its head and what
    // lies past a text unit count too: final review of plan F4a, I1)
    std::map<uint32_t, bool> eachOf;
    if (inMap) {
        std::vector<const Node*> all;  // bottom first
        for (const Node* x = g.Find(end); x && x->owner == owner && x->lane == lane && all.size() <= g.nodes.size();) {
            all.push_back(x);
            const uint32_t up = Up(g, *x);
            x = up ? g.Find(up) : nullptr;
        }
        bool each = true;
        for (size_t i = all.size(); i-- > 0;) eachOf[all[i]->id] = each = each && EachCopyIn(g, all[i]->type);
    }
    std::vector<RackUnit> units;
    size_t first = nodes.size();
    if (stopped) {
        units.push_back(TextUnit(g, *nodes.back()));
        first--;
    } else if (!nodes.empty() && (IsLayerSource(*nodes.back()) || IsLayersMerge(g, *nodes.back()))) {
        RackUnit l;
        l.kind = RackUnit::Layers, l.node = nodes.back()->id, l.name = "Layers";
        units.push_back(l);
        first--;
    } else if (bodyLayers) {
        RackUnit l;
        l.kind = RackUnit::Layers, l.name = "Layers";
        units.push_back(l);
    }
    for (size_t i = first; i-- > 0;) units.push_back(UnitOf(g, *nodes[i]));
    for (RackUnit& u : units)
        if (auto it = eachOf.find(u.node); u.node && it != eachOf.end()) u.eachCopy = it->second;
    return units;
}

uint32_t BodyEnd(const Graph& g)
{
    const Node* out = g.OutputNode();
    const InputSlot* s = out ? out->In("geometry") : nullptr;
    return s ? s->link.from : 0;
}

}  // namespace rackx

using namespace rackx;

std::vector<RackUnit> RackModel(const Graph& g) { return RackChainUnits(g, 0, 0); }

std::vector<RackUnit> RackChainUnits(const Graph& g, uint32_t owner, int lane)
{
    if (!owner) return Chain(g, BodyEnd(g), 0, 0, true, false);
    const Node* c = g.Find(owner);
    if (!c || lane < 0 || lane >= (int)c->results.size()) return {};
    return Chain(g, c->results[(size_t)lane], owner, lane, false, c->type == "map");
}

std::vector<RackUnit> RackGroupBody(const Graph& g, uint32_t groupNode, Graph* body, bool* readOnly)
{
    Graph inside;
    bool ro = false;
    if (!OpenGroup(g, groupNode, &inside, &ro)) return {};
    std::vector<RackUnit> units = Chain(inside, BodyEnd(inside), 0, 0, false, false);
    if (body) *body = std::move(inside);
    if (readOnly) *readOnly = ro;
    return units;
}

namespace {

// does the text call random(…) or weighted_random(…) (a name followed by "(")?
bool CallsRandom(const std::string& t)
{
    auto ident = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    for (size_t i = 0; i < t.size();) {
        if (!ident(t[i]) || (i && ident(t[i - 1]))) {
            i++;
            continue;
        }
        size_t e = i;
        while (e < t.size() && ident(t[e])) e++;
        const std::string name = t.substr(i, e - i);
        size_t p = e;
        while (p < t.size() && std::isspace((unsigned char)t[p])) p++;
        if ((name == "random" || name == "weighted_random") && p < t.size() && t[p] == '(') return true;
        i = e;
    }
    return false;
}

bool HasSeed(const Graph& g, const Node& n)
{
    const NodeDef* d = DefFor(g, n.type);
    return d && d->group && d->Input("seed") >= 0;
}

}  // namespace

std::vector<uint32_t> GroupSeedReaders(const Graph& g, uint32_t groupNode)
{
    const Node* call = g.Find(groupNode);
    if (!call || !HasSeed(g, *call)) return {};
    Graph body;
    bool readOnly = false;
    if (!OpenGroup(g, groupNode, &body, &readOnly)) return {};
    std::vector<uint32_t> out;
    for (const Node& n : body.nodes) {
        bool reads = n.type == "random" || n.type == "weighted_random" || CallsRandom(n.text);
        for (const InputSlot& in : n.inputs) reads = reads || CallsRandom(in.expr);
        if (!reads && HasSeed(body, n)) reads = !GroupSeedReaders(body, n.id).empty();
        if (reads) out.push_back(n.id);
    }
    return out;
}

bool GroupSeedChangesDraw(const Graph& g, uint32_t groupNode, const EvalContext& ctx)
{
    const Node* call = g.Find(groupNode);
    if (!call || !HasSeed(g, *call)) return false;
    // two Seeds other than the default (0: D47), so the body's seeds are mixed both times
    dxg::EvalResult r[2];
    for (int k = 0; k < 2; k++) {
        Graph h = g;
        InputSlot* s = h.Find(groupNode)->In("seed");
        if (!s) return false;
        s->link = {};
        s->expr.clear();
        s->value = Value::I(1 + k);
        r[k] = Evaluate(h, ctx);
    }
    if (r[0].elements.size() != r[1].elements.size() || r[0].copyScale != r[1].copyScale) return true;
    for (size_t i = 0; i < r[0].elements.size(); i++) {
        // the ids are not compared: what reads them shows in the rest
        const dxg::Element& a = r[0].elements[i];
        const dxg::Element& b = r[1].elements[i];
        if (a.index != b.index || a.opacity != b.opacity || a.source != b.source || a.weight != b.weight ||
            a.visible != b.visible || !std::equal(a.pos, a.pos + 3, b.pos) || !std::equal(a.basis, a.basis + 9, b.basis) ||
            !std::equal(a.scale, a.scale + 3, b.scale))
            return true;
    }
    return false;
}

namespace {

// every unit of a Map's chain, in the drawn body and inside containers: node id -> eachCopy
void MapUnits(const std::vector<RackUnit>& units, bool inMap, std::map<uint32_t, bool>* out)
{
    for (const RackUnit& u : units) {
        if (inMap && u.node) (*out)[u.node] = u.eachCopy;
        for (const std::vector<RackUnit>& lane : u.lanes) MapUnits(lane, u.kind == RackUnit::Map, out);
    }
}

}  // namespace

std::vector<MapApplyChange> MapApplyChanged(const Graph& before, const Graph& after)
{
    std::vector<MapApplyChange> out;
    // a stored body has no Output: its chain ends at the group's result (as RackGroupBody reads it)
    auto compare = [&](const Graph& a, uint32_t aEnd, const Graph& b, uint32_t bEnd, const std::string& group) {
        std::map<uint32_t, bool> was, now;
        MapUnits(Chain(a, aEnd, 0, 0, group.empty(), false), false, &was);
        MapUnits(Chain(b, bEnd, 0, 0, group.empty(), false), false, &now);
        for (const auto& [id, each] : now)
            if (auto it = was.find(id); it != was.end() && it->second != each) out.push_back({group, id, each});
    };
    compare(before, BodyEnd(before), after, BodyEnd(after), "");
    // the user's groups' bodies (a map there applies a group edited elsewhere too: G3b1 final review M2)
    for (const UserGroup& u : after.groups)
        if (const UserGroup* v = FindUserGroup(before, u.name); v && v->body && u.body)
            compare(*v->body, v->result, *u.body, u.result, u.name);
    return out;
}

std::string RackStepCode(const Graph& g, uint32_t node) { return UnitCode(g, node); }

std::string RackLevelLabel(const Graph& g, uint32_t mapNode)
{
    const Node* m = g.Find(mapNode);
    if (!m || m->type != "map" || m->level == "leaves") return "";
    int k = m->level.empty() ? 1 : std::atoi(m->level.c_str());
    if (k < 1) return "";
    const Node* cur = m;
    for (size_t steps = 0; cur && steps <= 2 * g.nodes.size() + 2; ++steps) {
        if (const uint32_t up = Up(g, *cur)) {
            const Node* x = g.Find(up);
            if (!x || x->type == "merge" || x->type == "flatten") return "";
            // a unit that adds more than one level, or a container that changes them: no name rather than a wrong one
            // (final review of plan F4a, I3)
            const int d = DepthOfNode(g, *x);
            if (d < 0 || d > 1 || (d != 0 && (x->type == "map" || x->type == "iterate"))) return "";
            if (d == 1 && --k == 0) return Title(g, *x);
            cur = x;
            continue;
        }
        if (!cur->owner) break;
        cur = g.Find(cur->owner);  // out of a container's chain, into what the container receives
    }
    return "";
}

}  // namespace dx5
