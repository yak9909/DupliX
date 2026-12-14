// DupliX 2 (design 08 "操作"; plan F4d): the rack's edits. A unit goes into its chain by its first geometry input and
// out of it by giving what read it (geometry inputs, a container's results) what it read.
#include <algorithm>
#include <map>
#include <set>

#include "dxg6/edit.h"
#include "dxg6/eval_internal.h"
#include "dxg6/rack2.h"
#include "dxg6/rack_internal.h"

namespace dx5 {

using namespace rackx;

namespace {

bool Refuse(std::string* why, const char* text)
{
    if (why) *why = text;
    return false;
}

void SetGeo(Graph& g, uint32_t node, uint32_t from)
{
    Node* n = g.Find(node);
    const NodeDef* d = n ? DefFor(g, n->type) : nullptr;
    const int k = d ? d->FirstGeometryInput() : -1;
    if (k >= 0) n->In(d->inputs[(size_t)k].name)->link = from ? Link{from, 0, 0} : Link{};
}

// the node whose geometry goes on down from a unit (a Layers of This Layer: none)
uint32_t OutOf(const RackUnit& u) { return u.node; }

// the gap before unit `at`: the node above it and what takes that node's geometry there
struct Gap {
    uint32_t above = 0;
    Takers takers;
};
bool GapAt(const Graph& g, uint32_t owner, int lane, const std::vector<RackUnit>& units, int at, Gap* gap, std::string* why)
{
    if (at < 0 || at > (int)units.size()) return Refuse(why, "no such place");
    if (at == 0 && !units.empty() && units[0].kind == RackUnit::Layers) return Refuse(why, "nothing goes above the Layers");
    if (at == 0 && !owner) return Refuse(why, "nothing goes above the Layers");
    gap->above = at > 0 ? OutOf(units[(size_t)at - 1]) : 0;
    if (at < (int)units.size()) {
        const Node* below = g.Find(units[(size_t)at].node);
        const NodeDef* d = below ? DefFor(g, below->type) : nullptr;
        const int k = d ? d->FirstGeometryInput() : -1;
        if (!below || k < 0 || IsCandidateMerge(*below)) return Refuse(why, "nothing goes above that unit");
        gap->takers.inputs.push_back({below->id, d->inputs[(size_t)k].name});
        return true;
    }
    if (gap->above) {
        gap->takers = TakersOf(g, gap->above);
        return true;
    }
    // the bottom of a chain with nothing in it but This Layer
    if (!owner) {
        if (const Node* out = g.OutputNode()) gap->takers.inputs.push_back({out->id, "geometry"});
        return true;
    }
    const Node* c = g.Find(owner);
    if (!c || lane < 0 || lane >= (int)c->results.size()) return Refuse(why, "no such chain");
    gap->takers.lanes.push_back({owner, (size_t)lane});
    return true;
}

bool HasMergeAbove(const std::vector<RackUnit>& units, int at)
{
    for (int i = 0; i < at && i < (int)units.size(); i++)
        if (units[(size_t)i].kind == RackUnit::Merge) return true;
    return false;
}

// the value nodes wired into a node (whole and component wires), up through other value nodes; not a named value
void ValuesInto(const Graph& g, uint32_t node, std::set<uint32_t>* out)
{
    const Node* n = g.Find(node);
    if (!n) return;
    for (const InputSlot& s : n->inputs)
        for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]}) {
            const Node* v = l.from ? g.Find(l.from) : nullptr;
            if (!v || v->type == "expr" || out->count(v->id)) continue;
            const NodeDef* d = DefFor(g, v->type);
            if (!d || d->FirstGeometryInput() >= 0 || (!d->outputs.empty() && d->outputs[0].type == Type::Geometry)) continue;
            out->insert(v->id);
            ValuesInto(g, v->id, out);
        }
}
bool Read(const Graph& g, uint32_t id)
{
    for (const Node& n : g.nodes) {
        for (const InputSlot& s : n.inputs) {
            if (s.link.from == id) return true;
            for (const Link& l : s.part)
                if (l.from == id) return true;
        }
        for (uint32_t r : n.results)
            if (r == id) return true;
    }
    return false;
}

// the Set Layer units with no Merge unit above them in their chain (D46)
std::set<uint32_t> MisplacedSetLayers(const Graph& g)
{
    std::set<uint32_t> out;
    for (const Node& n : g.nodes) {
        SetLayerSpec s;
        if (n.type != "set_layer" || !ReadSetLayer(g, n.id, &s)) continue;
        const std::vector<RackUnit> units = RackChainUnits(g, n.owner, n.lane);
        for (size_t i = 0; i < units.size(); i++)
            if (units[i].node == n.id && !HasMergeAbove(units, (int)i)) out.insert(n.id);
    }
    return out;
}
// does an edit leave a Set Layer without its Merge (one that had it before)? (final review of plan F4d, I2)
bool LosesMerge(const std::set<uint32_t>& before, const Graph& g)
{
    for (uint32_t id : MisplacedSetLayers(g))
        if (!before.count(id)) return true;
    return false;
}

// the node made for a new unit (0: unknown kind), placed at (x, y) in owner's lane
uint32_t MakeUnit(Graph& g, const std::string& kind, double x, double y, uint32_t owner, int lane, uint32_t above)
{
    if (kind == "merge") {
        const uint32_t m = AddNode(g, "merge", x, y, owner, lane);
        g.Find(m)->fan = above != 0;
        const uint32_t a = AddNode(g, "ident", x - kNodeColumnStep, y, m, 0);
        const uint32_t b = AddNode(g, "ident", x - kNodeColumnStep, y + 70, m, 1);
        g.Find(m)->results = {a, b};
        return m;
    }
    if (kind == "map" || kind == "iterate") {
        const uint32_t c = AddNode(g, kind, x, y, owner, lane);
        const uint32_t in = AddNode(g, kind == "map" ? "rotate" : "move", x, y + 70, c, 0);
        g.Find(c)->results = {in};
        if (kind == "iterate") g.Find(c)->In("count")->value = Value::I(2);
        return c;
    }
    if (kind == "set_layer") return AddNode(g, "set_layer", x, y, owner, lane);
    const NodeDef* d = DefFor(g, kind);
    if (!d || d->FirstGeometryInput() < 0 || d->outputs.empty() || d->outputs[0].type != Type::Geometry || d->category == "Hidden" ||
        d->container || kind == "pick")
        return 0;
    return AddNode(g, kind, x, y, owner, lane);
}

}  // namespace

std::vector<std::string> RackAddKinds(const Graph& g, uint32_t owner, int lane, int at)
{
    std::vector<std::string> kinds, out;
    for (const NodeDef& d : AllDefs())
        if (d.category == "Generate" && d.FirstGeometryInput() >= 0) kinds.push_back(d.name);
    for (const char* k : {"set_attr", "orbit", "align_outward", "rotate", "scale", "move", "fade", "flatten", "merge", "map",
                          "iterate", "pick_layer", "set_layer", "layers"})
        kinds.push_back(k);
    for (const UserGroup& u : g.groups) kinds.push_back(u.name);
    for (const std::string& k : kinds) {
        Graph probe = g;
        std::string why;
        if (RackAddUnit(probe, owner, lane, at, k, &why)) out.push_back(k);
    }
    return out;
}

uint32_t RackAddUnit(Graph& g, uint32_t owner, int lane, int at, const std::string& kind, std::string* why)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (owner && units.empty()) return Refuse(why, "no such chain"), 0;
    if (kind == "layers") {
        if (!owner || at != 0 || units[0].kind == RackUnit::Layers) return Refuse(why, "Layers go at the top of a lane"), 0;
        LayersSpec s;
        s.rows = {LayersRow{}};
        if (!WriteLayers(g, owner, lane, s)) return Refuse(why, "Layers cannot go there"), 0;
        const std::vector<RackUnit> now = RackChainUnits(g, owner, lane);
        return now.empty() ? 0 : now[0].node;
    }
    Gap gap;
    if (!GapAt(g, owner, lane, units, at, &gap, why)) return 0;
    if (kind == "set_layer" && !HasMergeAbove(units, at)) return Refuse(why, "a Set Layer goes below a Merge"), 0;
    const Node* ref = g.Find(gap.above ? gap.above : (at < (int)units.size() ? units[(size_t)at].node : 0));
    const double x = ref ? ref->x + (gap.above ? kNodeColumnStep : -kNodeColumnStep) : 0, y = ref ? ref->y : 0;
    const Graph before = g;
    if (kind == "pick_layer") {
        if (!gap.above) return Refuse(why, "no Layers to pick from"), 0;
        const uint32_t id = AddNode(g, "pick", x, y, owner, lane);
        SetGeo(g, id, gap.above);
        Give(g, gap.takers, id);
        LayersSpec layers;
        PickLayerSpec s;
        if (ReadPickLayerCandidates(g, id, &layers)) {
            s.n.assign(layers.rows.size(), 1);
            if (WritePickLayer(g, id, s)) return id;
        }
        g = before;
        return Refuse(why, "no Layers to pick from"), 0;
    }
    const uint32_t id = MakeUnit(g, kind, x, y, owner, lane, gap.above);
    if (!id) {
        g = before;
        return Refuse(why, "unknown kind"), 0;
    }
    SetGeo(g, id, gap.above);
    Give(g, gap.takers, id);
    if (kind == "set_layer") {
        SetLayerSpec s;
        s.rows = {SetLayerRow{}};
        if (!WriteSetLayer(g, id, s)) {
            g = before;
            return Refuse(why, "the Set Layer cannot be written"), 0;
        }
    }
    return id;
}

bool RackRemoveUnit(Graph& g, uint32_t owner, int lane, int unit, std::string* why)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (unit < 0 || unit >= (int)units.size()) return Refuse(why, "no such unit");
    const RackUnit& u = units[(size_t)unit];
    if (u.kind == RackUnit::Layers) {
        if (!owner) return Refuse(why, "the Layers stay");
        if (!WriteLayers(g, owner, lane, LayersSpec{})) return Refuse(why, "the Layers cannot go");
        return true;
    }
    if (u.kind == RackUnit::Text) return Refuse(why, "a text unit is edited in the code");
    int calls = 0;
    for (const RackUnit& x : units) calls += x.kind != RackUnit::Layers;
    if (owner && calls == 1) {
        // a Map or an Iterate has one chain and no lane to remove (plan G3b1)
        const Node* o = g.Find(owner);
        const std::string what = o && o->type == "map" ? "the Map" : o && o->type == "iterate" ? "the Iterate" : "the lane";
        return Refuse(why, ("the last unit stays (remove " + what + " instead)").c_str());
    }
    const Node* n = g.Find(u.node);
    if (!n) return Refuse(why, "no such unit");
    const Graph before = g;
    const std::set<uint32_t> misplaced = MisplacedSetLayers(g);
    const uint32_t above = Up(g, *n);
    std::set<uint32_t> values;
    ValuesInto(g, u.node, &values);
    Give(g, TakersOf(g, u.node), above);
    RemoveNode(g, u.node);
    for (bool again = true; again;) {
        again = false;
        for (uint32_t v : values)
            if (g.Find(v) && !Read(g, v)) RemoveNode(g, v), again = true;
    }
    if (LosesMerge(misplaced, g)) {
        g = before;
        return Refuse(why, "a Set Layer below needs this Merge");
    }
    return true;
}

namespace {

// does a wire anywhere cross containers the wrong way?
bool WiresAllowed(const Graph& g)
{
    for (const Node& n : g.nodes)
        for (const InputSlot& s : n.inputs)
            for (const Link& l : {s.link, s.part[0], s.part[1], s.part[2]})
                if (l.from && !LinkAllowed(g, l.from, n.id)) return false;
    return true;
}

// is `inner` (a container, or 0) inside node `outer` (or outer itself)?
bool Within(const Graph& g, uint32_t inner, uint32_t outer)
{
    for (size_t steps = 0; inner && steps <= g.nodes.size(); ++steps) {
        if (inner == outer) return true;
        const Node* n = g.Find(inner);
        inner = n ? n->owner : 0;
    }
    return false;
}

}  // namespace

bool RackCanDrop(const Graph& g, uint32_t owner, int lane, int from, uint32_t toOwner, int toLane, int to)
{
    Graph probe = g;
    std::string why;
    return RackMoveUnit(probe, owner, lane, from, toOwner, toLane, to, &why);
}

bool RackMoveUnit(Graph& g, uint32_t owner, int lane, int from, uint32_t toOwner, int toLane, int to, std::string* why)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (from < 0 || from >= (int)units.size()) return Refuse(why, "no such unit");
    const RackUnit& u = units[(size_t)from];
    if (u.kind == RackUnit::Layers) return Refuse(why, "the Layers stay at the top");
    if (u.kind == RackUnit::Text) return Refuse(why, "a text unit is edited in the code");
    const bool same = owner == toOwner && lane == toLane;
    if (same && (to == from || to == from + 1)) return Refuse(why, "it is there already");
    if (Within(g, toOwner, u.node)) return Refuse(why, "a unit cannot go into itself");
    int calls = 0;
    for (const RackUnit& x : units) calls += x.kind != RackUnit::Layers;
    if (owner && !same && calls == 1) return Refuse(why, "the last unit of a chain stays");
    const uint32_t node = u.node;
    const Graph before = g;
    const std::set<uint32_t> misplaced = MisplacedSetLayers(g);
    // out of its chain
    Give(g, TakersOf(g, node), Up(g, *g.Find(node)));
    SetGeo(g, node, 0);
    g.Find(node)->owner = toOwner, g.Find(node)->lane = toLane;
    // into the other chain (its units without this one)
    const std::vector<RackUnit> target = RackChainUnits(g, toOwner, toLane);
    const int at = same && from < to ? to - 1 : to;
    Gap gap;
    std::string reason;
    if (!GapAt(g, toOwner, toLane, target, at, &gap, &reason)) {
        g = before;
        return Refuse(why, "it cannot go there");
    }
    if (g.Find(node)->type == "set_layer" && !HasMergeAbove(target, at)) {
        g = before;
        return Refuse(why, "a Set Layer goes below a Merge");
    }
    SetGeo(g, node, gap.above);
    Give(g, gap.takers, node);
    if (!WiresAllowed(g)) {
        g = before;
        return Refuse(why, "a value wired into it would cross a Map, Iterate or Merge lane");
    }
    if (LosesMerge(misplaced, g)) {
        g = before;
        return Refuse(why, "a Set Layer goes below a Merge");
    }
    return true;
}

namespace {

bool IsMergeUnit(const Graph& g, uint32_t id)
{
    const Node* m = g.Find(id);
    return m && m->type == "merge" && !IsLayersMerge(g, *m);
}

}  // namespace

bool RackAddLane(Graph& g, uint32_t mergeNode, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    Node* m = g.Find(mergeNode);
    const int lane = (int)m->results.size();
    const double x = m->x - kNodeColumnStep, y = m->y + 70.0 * lane;
    const uint32_t id = AddNode(g, "ident", x, y, mergeNode, lane);
    g.Find(mergeNode)->results.push_back(id);
    return true;
}

bool RackRemoveLane(Graph& g, uint32_t mergeNode, int lane, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)g.Find(mergeNode)->results.size()) return Refuse(why, "no such lane");
    if (g.Find(mergeNode)->results.size() <= 2) return Refuse(why, "a Merge keeps two lanes");
    std::vector<uint32_t> gone;
    for (const Node& n : g.nodes)
        if (n.owner == mergeNode && n.lane == lane) gone.push_back(n.id);
    for (uint32_t id : gone) RemoveNode(g, id);
    for (Node& n : g.nodes)
        if (n.owner == mergeNode && n.lane > lane) n.lane--;
    Node* m = g.Find(mergeNode);
    m->results.erase(m->results.begin() + lane);
    return true;
}

bool RackDuplicateLane(Graph& g, uint32_t mergeNode, int lane, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)g.Find(mergeNode)->results.size()) return Refuse(why, "no such lane");
    // the lane's nodes and everything inside them
    std::set<uint32_t> copied;
    for (const Node& n : g.nodes)
        if (n.owner == mergeNode && n.lane == lane) copied.insert(n.id);
    for (bool again = true; again;) {
        again = false;
        for (const Node& n : g.nodes)
            if (n.owner && copied.count(n.owner) && copied.insert(n.id).second) again = true;
    }
    for (Node& n : g.nodes)
        if (n.owner == mergeNode && n.lane > lane) n.lane++;
    std::map<uint32_t, uint32_t> fresh;
    for (uint32_t id : copied) fresh[id] = g.nextId++;
    auto map = [&](uint32_t id) {
        auto it = fresh.find(id);
        return it == fresh.end() ? id : it->second;
    };
    std::vector<Node> made;
    for (uint32_t id : copied) {
        Node c = *g.Find(id);
        c.id = map(id);
        if (c.owner == mergeNode) c.lane = lane + 1;
        else c.owner = map(c.owner);
        c.y += 70;
        for (InputSlot& s : c.inputs) {
            s.link.from = map(s.link.from), s.link.via = 0;
            for (Link& l : s.part) l.from = map(l.from), l.via = 0;
        }
        for (uint32_t& r : c.results) r = map(r);
        made.push_back(c);
    }
    for (Node& c : made) g.nodes.push_back(std::move(c));
    Node* m = g.Find(mergeNode);
    const uint32_t r = m->results[(size_t)lane];
    m->results.insert(m->results.begin() + lane + 1, r ? map(r) : 0u);
    return true;
}

bool RackGroupUpTo(Graph& g, uint32_t owner, int lane, int unit, const std::string& name, uint32_t* groupNode, std::string* why)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (unit < 0 || unit >= (int)units.size()) return Refuse(why, "no such unit");
    std::vector<uint32_t> nodes;
    for (int i = 0; i <= unit; i++) {
        const uint32_t id = units[(size_t)i].node;
        if (!id) continue;  // This Layer: nothing at the head
        nodes.push_back(id);  // a container brings its inside
        // a Layers merge's group row the reader put before it
        if (units[(size_t)i].kind == RackUnit::Layers)
            if (const Node* m = g.Find(id); m && m->type == "merge")
                if (const uint32_t up = Up(g, *m)) nodes.push_back(up);
    }
    if (nodes.empty()) return Refuse(why, "nothing to group");
    // a Pick Layer left below whose Layers would go inside the group would pick nothing (final review of plan F4d, C1)
    std::set<uint32_t> inside(nodes.begin(), nodes.end());
    for (bool again = true; again;) {
        again = false;
        for (const Node& n : g.nodes)
            if (n.owner && inside.count(n.owner) && inside.insert(n.id).second) again = true;
    }
    // the Macro nodes that feed only these units come in too: 08 makes a group without parameters, as a macro in a
    // formula does (vec(m2, 0, 0) reads as a component wire: G3b1 final review I2)
    for (const Node& m : g.nodes) {
        if (!MacroKindOfNode(m.type) || inside.count(m.id)) continue;
        bool used = false, onlyInside = true;
        for (const Node& n : g.nodes)
            for (const InputSlot& in : n.inputs)
                for (const Link* l : {&in.link, &in.part[0], &in.part[1], &in.part[2]})
                    if (l->from == m.id) used = true, onlyInside = onlyInside && inside.count(n.id);
        if (used && onlyInside) nodes.push_back(m.id), inside.insert(m.id);
    }
    for (const Node& n : g.nodes)
        if (n.type == "pick" && !inside.count(n.id))
            if (const Node* c = PickCandidates(g, n); c && inside.count(c->id))
                return Refuse(why, "a Pick Layer below picks from these Layers: include it");
    const Graph before = g;
    uint32_t made = 0;
    if (!GroupSelection(g, nodes, name, &made)) {
        g = before;
        return Refuse(why, "these units cannot become a group");
    }
    if (groupNode) *groupNode = made;
    return true;
}

bool MakeLocalCopy(Graph& g, uint32_t groupNode, std::string* newName)
{
    Node* n = g.Find(groupNode);
    const UserGroup* u = n ? FindUserGroup(g, n->type) : nullptr;
    if (!u) return false;
    std::string name = u->name + "_copy";
    for (int i = 2; FindUserGroup(g, name); i++) name = u->name + "_copy" + std::to_string(i);
    UserGroup c = *u;
    c.name = name;
    c.def.name = name;
    size_t at = 0;
    for (size_t i = 0; i < g.groups.size(); i++)
        if (g.groups[i].name == u->name) at = i + 1;
    g.groups.insert(g.groups.begin() + (long)at, c);
    g.Find(groupNode)->type = name;
    if (newName) *newName = name;
    return true;
}

int RackGroupUses(const Graph& g, const std::string& name)
{
    int k = 0;
    for (const Node& n : g.nodes) k += n.type == name;
    for (const UserGroup& u : g.groups)
        if (u.body && u.name != name)
            for (const Node& n : u.body->nodes) k += n.type == name;
    return k;
}

}  // namespace dx5
