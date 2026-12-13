// DupliX 2 (design 08; plan F4a): the rack's units from the graph.
#include "dxg6/rack2.h"

#include <cstdlib>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/lang.h"

namespace dx5 {

namespace {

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

// a user's group called as a source: it takes no geometry
bool IsSourceGroupCall(const Graph& g, const Node& n)
{
    const UserGroup* u = FindUserGroup(g, n.type);
    return u && u->def.FirstGeometryInput() < 0;
}

// a candidate merge whose every lane is one source (08 "Layers"; D46)
bool IsLayersMerge(const Graph& g, const Node& m)
{
    if (!IsCandidateMerge(m) || m.results.empty() || Up(g, m)) return false;
    for (uint32_t r : m.results) {
        const Node* x = g.Find(r);
        if (!x || x->owner != m.id || Up(g, *x) || !(IsLayerSource(*x) || IsSourceGroupCall(g, *x))) return false;
    }
    return true;
}

// the change of depth of a unit of this type (02 "3 つの種類"); a user's group: the sum along its body
int DepthOf(const Graph& g, const std::string& type, int guard = 0)
{
    if (guard > kMaxGroupDepth) return 0;
    if (type == "flatten") return -1;
    if (const UserGroup* u = FindUserGroup(g, type)) {
        if (!u->body) return 0;
        const Graph& b = *u->body;
        int sum = 0;
        size_t steps = 0;
        for (const Node* x = b.Find(u->result); x && steps <= b.nodes.size(); ++steps) {
            sum += DepthOf(b, x->type, guard + 1);
            const uint32_t up = Up(b, *x);
            x = up ? b.Find(up) : nullptr;
        }
        return sum;
    }
    const NodeDef* d = DefFor(g, type);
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
    // a Pick Layer and a Set Layer come with plan F4b and F4d
    if (!d || n.type == "pick" || n.type == "set_layer" || GeoInputs(*d) != 1) return TextUnit(g, n);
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
    u.depth = Sign(DepthOf(g, n.type));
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
        const uint32_t up = Up(g, *x);
        x = up ? g.Find(up) : nullptr;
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
    bool each = inMap;
    for (size_t i = first; i-- > 0;) {
        RackUnit u = UnitOf(g, *nodes[i]);
        if (inMap) {
            each = each && EachCopyIn(g, nodes[i]->type);
            u.eachCopy = each;
        }
        units.push_back(std::move(u));
    }
    return units;
}

uint32_t BodyEnd(const Graph& g)
{
    const Node* out = g.OutputNode();
    const InputSlot* s = out ? out->In("geometry") : nullptr;
    return s ? s->link.from : 0;
}

}  // namespace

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
            if (DepthOf(g, x->type) > 0 && --k == 0) return Title(g, *x);
            cur = x;
            continue;
        }
        if (!cur->owner) break;
        cur = g.Find(cur->owner);  // out of a container's chain, into what the container receives
    }
    return "";
}

}  // namespace dx5
