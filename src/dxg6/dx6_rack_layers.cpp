// DupliX 2 (design 08 "Layers", "Pick Layer"; plan F4b): the candidates at a chain's head, and what picks from them.
#include <algorithm>
#include <utility>

#include "dxg6/edit.h"
#include "dxg6/rack2.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

using namespace rackx;

namespace {

// a candidate node's row
LayersRow RowOf(const Node& n)
{
    LayersRow r;
    if (n.type == "layer") {
        r.layer = n.setting < 0 ? -1 : n.setting + 1;
    } else if (n.type == "layer_range") {
        const InputSlot* k = n.In("k");
        const InputSlot* c = n.In("count");
        r.layer = k ? (int)AsInt(k->value) + 1 : 1;
        r.count = c ? (int)AsInt(c->value) : 1;
    } else {
        r.group = n.type;
    }
    return r;
}

// the inputs and container lanes that take node id's geometry
struct Takers {
    std::vector<std::pair<uint32_t, std::string>> inputs;
    std::vector<std::pair<uint32_t, size_t>> lanes;
};
Takers TakersOf(const Graph& g, uint32_t id)
{
    Takers t;
    for (const Node& n : g.nodes) {
        const NodeDef* d = DefFor(g, n.type);
        for (size_t i = 0; d && i < d->inputs.size(); i++)
            if (d->inputs[i].type == Type::Geometry)
                if (const InputSlot* s = n.In(d->inputs[i].name); s && s->link.from == id) t.inputs.push_back({n.id, s->name});
        for (size_t k = 0; k < n.results.size(); k++)
            if (n.results[k] == id) t.lanes.push_back({n.id, k});
    }
    return t;
}
void Give(Graph& g, const Takers& t, uint32_t id)
{
    for (const auto& [node, input] : t.inputs) g.Find(node)->In(input)->link = id ? Link{id, 0, 0} : Link{};
    for (const auto& [node, k] : t.lanes) g.Find(node)->results[k] = id;
}

// the end of the chain in owner's lane (0: none)
uint32_t EndOf(const Graph& g, uint32_t owner, int lane)
{
    if (!owner) {
        const Node* out = g.OutputNode();
        const InputSlot* s = out ? out->In("geometry") : nullptr;
        return s ? s->link.from : 0;
    }
    const Node* c = g.Find(owner);
    return c && lane >= 0 && lane < (int)c->results.size() ? c->results[(size_t)lane] : 0;
}

bool RowFits(const Graph& g, const LayersRow& r)
{
    if (!r.group.empty()) {
        Node probe;
        probe.type = r.group;
        return IsSourceGroupCall(g, probe);
    }
    if (r.layer == -1) return r.count == 1;
    return r.layer >= 1 && r.layer <= kNumLayers && r.count >= 1 && r.layer + r.count - 1 <= kNumLayers;
}

uint32_t AddRow(Graph& g, const LayersRow& r, double x, double y, uint32_t owner, int lane)
{
    if (!r.group.empty()) return AddNode(g, r.group, x, y, owner, lane);
    if (r.count > 1) {
        const uint32_t id = AddNode(g, "layer_range", x, y, owner, lane);
        g.Find(id)->In("k")->value = Value::I(r.layer - 1);
        g.Find(id)->In("count")->value = Value::I(r.count);
        return id;
    }
    const uint32_t id = AddNode(g, "layer", x, y, owner, lane);
    g.Find(id)->setting = r.layer < 1 ? -1 : r.layer - 1;
    return id;
}

// the Layers' own nodes: a merge's lanes and the call before it; or the one node
void RemoveLayersNodes(Graph& g, uint32_t layers, bool keepMerge)
{
    const Node* l = g.Find(layers);
    if (!l) return;
    std::vector<uint32_t> gone;
    if (l->type == "merge") {
        for (const Node& n : g.nodes)
            if (n.owner == layers) gone.push_back(n.id);
        if (const uint32_t up = Up(g, *l)) gone.push_back(up);
        if (!keepMerge) gone.push_back(layers);
    } else {
        gone.push_back(layers);
    }
    for (uint32_t id : gone) RemoveNode(g, id);
    if (keepMerge) {
        Node* m = g.Find(layers);
        std::fill(m->results.begin(), m->results.end(), 0u);
        if (InputSlot* s = m->In("geometry")) s->link = {};
    }
}

}  // namespace

bool ReadLayers(const Graph& g, uint32_t owner, int lane, LayersSpec* out)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (units.empty() || units[0].kind != RackUnit::Layers) return false;
    LayersSpec s;
    const Node* l = g.Find(units[0].node);
    if (!l) {
        s.rows = {LayersRow{}};
    } else if (l->type == "merge") {
        const Node* shared = Up(g, *l) ? g.Find(Up(g, *l)) : nullptr;
        for (uint32_t r : l->results) {
            const Node* x = r ? g.Find(r) : shared;
            if (!x) return false;
            s.rows.push_back(RowOf(*x));
        }
    } else {
        s.rows = {RowOf(*l)};
    }
    *out = s;
    return true;
}

bool WriteLayers(Graph& g, uint32_t owner, int lane, const LayersSpec& spec)
{
    for (const LayersRow& r : spec.rows)
        if (!RowFits(g, r)) return false;
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    const bool hasLayers = !units.empty() && units[0].kind == RackUnit::Layers;
    if (!owner && !hasLayers) return false;  // the body's walk stopped at a step read twice (plan F4a, Ruling 1)
    if (owner && units.empty()) return false;
    const uint32_t layers = hasLayers ? units[0].node : 0;
    const size_t top = hasLayers ? 1 : 0;  // the first unit below the Layers
    const Node* ref = top < units.size() ? g.Find(units[top].node) : nullptr;
    const double x = ref ? ref->x - kNodeColumnStep : 0, y = ref ? ref->y : 0;

    // who takes the Layers' geometry now
    Takers takers;
    if (layers) {
        takers = TakersOf(g, layers);
    } else if (ref) {
        const NodeDef* d = DefFor(g, ref->type);
        const int k = d ? d->FirstGeometryInput() : -1;
        if (k < 0) return false;
        takers.inputs.push_back({ref->id, d->inputs[(size_t)k].name});
    } else if (const Node* out = g.OutputNode(); !owner && out) {
        takers.inputs.push_back({out->id, "geometry"});
    }

    const bool thisLayerOnly = spec.rows.empty() || (spec.rows.size() == 1 && spec.rows[0].group.empty() && spec.rows[0].layer == -1);
    const Node* old = g.Find(layers);
    const bool keepMerge = old && old->type == "merge" && spec.rows.size() >= 2;
    RemoveLayersNodes(g, layers, keepMerge);
    if (spec.rows.empty() || (!owner && thisLayerOnly)) {
        Give(g, takers, 0);
        return true;
    }
    uint32_t head = 0;
    if (spec.rows.size() == 1) {
        head = AddRow(g, spec.rows[0], x, y, owner, lane);
    } else {
        head = keepMerge ? layers : AddNode(g, "merge", x, y, owner, lane);
        Node* m = g.Find(head);
        const double mx = m->x, my = m->y;
        std::vector<uint32_t> results;
        for (size_t i = 0; i < spec.rows.size(); i++)
            results.push_back(AddRow(g, spec.rows[i], mx - kNodeColumnStep, my + 70.0 * (double)i, head, (int)i));
        g.Find(head)->results = results;
    }
    Give(g, takers, head);
    return true;
}

}  // namespace dx5
