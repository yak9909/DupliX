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

// The group call the reader put before candidate merge `merge` put into the lanes that start with it, a copy per lane
// (the rack shows it there): the lanes can then be edited one by one. The code and the picture stay the same.
void SplitShared(Graph& g, uint32_t merge)
{
    const Node* m = g.Find(merge);
    const uint32_t shared = m && m->type == "merge" ? SharedCall(g, *m) : 0;
    if (!shared) return;
    SetGeo(g, merge, 0);
    const size_t lanes = g.Find(merge)->results.size();
    bool used = false;
    for (size_t k = 0; k < lanes; k++) {
        const uint32_t end = g.Find(merge)->results[k];
        const Node* head = g.Find(end);
        for (size_t steps = 0; head && Up(g, *head) && steps <= g.nodes.size(); ++steps) head = g.Find(Up(g, *head));
        if (head && IsLayerSource(*head)) continue;
        const uint32_t headId = head ? head->id : 0;
        uint32_t id = shared;
        if (used) {
            Node c = *g.Find(shared);
            c.id = id = g.nextId++;
            c.y += 70.0 * (double)k;
            for (InputSlot& s : c.inputs) {
                s.link.via = 0;
                for (Link& l : s.part) l.via = 0;
            }
            g.nodes.push_back(std::move(c));
        }
        used = true;
        g.Find(id)->owner = merge, g.Find(id)->lane = (int)k;
        if (headId) {
            SetGeo(g, headId, id);
            if (Node* h = g.Find(headId); h->type == "merge") h->fan = true;  // `h() |> merge(...)` stays so
        }
        else g.Find(merge)->results[k] = id;
    }
    if (!used) RemoveNode(g, shared);
}

// does every lane of the merge start with a layer (it takes nothing from above)?
bool TakesNothing(const Graph& g, const Node& m)
{
    for (size_t k = 0; k < m.results.size(); k++) {
        const std::vector<RackUnit> units = RackChainUnits(g, m.id, (int)k);
        const Node* head = units.empty() ? nullptr : g.Find(units[0].node);
        if (!head || !IsLayerSource(*head)) return false;
    }
    return true;
}

// the gap before unit `at`: the node above it and what takes that node's geometry there
struct Gap {
    uint32_t above = 0;
    Takers takers;
};
bool GapAt(const Graph& g, uint32_t owner, int lane, const std::vector<RackUnit>& units, int at, Gap* gap, std::string* why)
{
    if (at < 0 || at > (int)units.size()) return Refuse(why, "no such place");
    if (at == 0 && !units.empty() && units[0].kind == RackUnit::Layer) return Refuse(why, "nothing goes above a Layer");
    gap->above = at > 0 ? units[(size_t)at - 1].node : 0;
    if (at < (int)units.size()) {
        const Node* below = g.Find(units[(size_t)at].node);
        const NodeDef* d = below ? DefFor(g, below->type) : nullptr;
        const int k = d ? d->FirstGeometryInput() : -1;
        if (!below || k < 0) return Refuse(why, "nothing goes above that unit");
        if (IsCandidateMerge(*below) && (Up(g, *below) || TakesNothing(g, *below)))
            return Refuse(why, "nothing goes above that Merge: its lanes start with their own");
        gap->takers.inputs.push_back({below->id, d->inputs[(size_t)k].name});
        return true;
    }
    if (gap->above) {
        gap->takers = TakersOf(g, gap->above);
        return true;
    }
    // the bottom of a chain with nothing in it (the drawn body: the current layer)
    if (!owner) {
        if (const Node* out = g.OutputNode()) gap->takers.inputs.push_back({out->id, "geometry"});
        return true;
    }
    const Node* c = g.Find(owner);
    if (!c || lane < 0 || lane >= (int)c->results.size()) return Refuse(why, "no such chain");
    gap->takers.lanes.push_back({owner, (size_t)lane});
    return true;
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

// a merge nothing comes into any more is a candidate merge; not one a lane starts with that takes its merge's shared call
void ClearFans(Graph& g)
{
    std::vector<uint32_t> clear;
    for (const Node& n : g.nodes) {
        if (n.type != "merge" || !n.fan || Up(g, n)) continue;
        const Node* box = n.owner ? g.Find(n.owner) : nullptr;
        if (!(box && box->type == "merge" && SharedCall(g, *box))) clear.push_back(n.id);
    }
    for (uint32_t id : clear) g.Find(id)->fan = false;
}

// An edit with what follows it: the lanes split where they are edited, a merge a fan (it takes what comes from above) or a
// candidate merge by where it is now, the Picks carried. False: refused, the graph as before.
template <class F>
bool Edit(Graph& g, const std::vector<uint32_t>& split, uint32_t merge, const std::vector<int>& origin, std::string* why, F change)
{
    const Graph before = g;
    const std::vector<HeldPick> held = HoldPicks(g);
    for (uint32_t m : split) SplitShared(g, m);
    if (change()) {
        ClearFans(g);
        if (FollowPicks(g, held, merge, origin, why)) {
            ClearFans(g);  // a Pick that went may have been above a merge
            return true;
        }
    }
    g = before;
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
                          "iterate", "pick", "layer"})
        kinds.push_back(k);
    for (const UserGroup& u : g.groups) kinds.push_back(u.name);
    for (const std::string& k : kinds) {
        Graph probe = g;
        std::string why;
        if (RackAddUnit(probe, owner, lane, at, k, &why)) out.push_back(k);
    }
    return out;
}

namespace {

uint32_t AddUnit(Graph& g, uint32_t owner, int lane, int at, const std::string& kind, std::string* why)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    if (owner && units.empty()) return Refuse(why, "no such chain"), 0;
    if (kind == "layer" && at != 0) return Refuse(why, "a Layer goes at the top of a chain"), 0;
    Gap gap;
    if (!GapAt(g, owner, lane, units, at, &gap, why)) return 0;
    const Node* ref = g.Find(gap.above ? gap.above : (at < (int)units.size() ? units[(size_t)at].node : 0));
    const double x = ref ? ref->x + (gap.above ? kNodeColumnStep : -kNodeColumnStep) : 0, y = ref ? ref->y : 0;
    if (kind == "layer") {
        const Node* box = g.Find(owner);
        if (box && box->type == "merge" && units.size() == 1 && ref && ref->type == "ident") {
            // a new lane's Ident only holds the place: the Layer goes there (08 "Layer")
            const uint32_t ident = ref->id;
            const double ix = ref->x;
            const uint32_t id = AddNode(g, "layer", ix, y, owner, lane);
            Give(g, TakersOf(g, ident), id);
            RemoveNode(g, ident);
            return id;
        }
        const uint32_t id = AddNode(g, "layer", x, y, owner, lane);
        Give(g, gap.takers, id);
        if (at < (int)units.size())
            if (Node* below = g.Find(units[(size_t)at].node); below->type == "merge") below->fan = true;
        return id;
    }
    if (kind == "pick") {
        if (!gap.above) return Refuse(why, "no Merge above to pick from"), 0;
        const uint32_t id = AddNode(g, "pick", x, y, owner, lane);
        SetGeo(g, id, gap.above);
        Give(g, gap.takers, id);
        std::vector<PickRow> lanes;
        PickLayerSpec s;
        if (!ReadPickRows(g, id, &lanes)) return Refuse(why, "no Merge above to pick from"), 0;
        s.n.assign(lanes.size(), 1);
        return WritePickLayer(g, id, s) ? id : (Refuse(why, "the Pick cannot be written"), 0);
    }
    const uint32_t id = MakeUnit(g, kind, x, y, owner, lane, gap.above);
    if (!id) return Refuse(why, "unknown kind"), 0;
    SetGeo(g, id, gap.above);
    Give(g, gap.takers, id);
    // a Merge below that had nothing above now takes this unit
    if (at < (int)units.size())
        if (Node* below = g.Find(units[(size_t)at].node); below->type == "merge") below->fan = true;
    return id;
}

// the candidate merge right below the gap, whose shared call the edit would replace
uint32_t MergeAt(const Graph& g, uint32_t owner, int lane, int at)
{
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    return at >= 0 && at < (int)units.size() && units[(size_t)at].kind == RackUnit::Merge ? units[(size_t)at].node : 0;
}

}  // namespace

uint32_t RackAddUnit(Graph& g, uint32_t owner, int lane, int at, const std::string& kind, std::string* why)
{
    uint32_t id = 0;
    const bool ok = Edit(g, {owner, MergeAt(g, owner, lane, at)}, 0, {}, why,
                         [&] { return (id = AddUnit(g, owner, lane, at, kind, why)) != 0; });
    return ok ? id : 0;
}

uint32_t RackOwnNode(Graph& g, uint32_t owner, int lane, uint32_t node)
{
    const Node* m = g.Find(owner);
    if (!m || m->type != "merge" || SharedCall(g, *m) != node) return node;
    SplitShared(g, owner);
    const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
    return units.empty() ? node : units[0].node;
}

bool RackRemoveUnit(Graph& g, uint32_t owner, int lane, int unit, std::string* why)
{
    return Edit(g, {owner, MergeAt(g, owner, lane, unit), MergeAt(g, owner, lane, unit + 1)}, 0, {}, why, [&] {
        const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
        if (unit < 0 || unit >= (int)units.size()) return Refuse(why, "no such unit");
        const RackUnit& u = units[(size_t)unit];
        if (u.kind == RackUnit::Text) return Refuse(why, "a text unit is edited in the code");
        if (owner && units.size() == 1) {
            // a Map or an Iterate has one chain and no lane to remove (plan G3b1)
            const Node* o = g.Find(owner);
            const std::string what = o && o->type == "map" ? "the Map" : o && o->type == "iterate" ? "the Iterate" : "the lane";
            return Refuse(why, ("the last unit stays (remove " + what + " instead)").c_str());
        }
        const Node* n = g.Find(u.node);
        if (!n) return Refuse(why, "no such unit");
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
        return true;
    });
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
    const std::vector<uint32_t> split = {owner, toOwner, MergeAt(g, owner, lane, from), MergeAt(g, toOwner, toLane, to)};
    return Edit(g, split, 0, {}, why, [&] {
        const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
        if (from < 0 || from >= (int)units.size()) return Refuse(why, "no such unit");
        const RackUnit& u = units[(size_t)from];
        if (u.kind == RackUnit::Layer) return Refuse(why, "a Layer stays at the top of its chain");
        if (u.kind == RackUnit::Text) return Refuse(why, "a text unit is edited in the code");
        const bool same = owner == toOwner && lane == toLane;
        if (same && (to == from || to == from + 1)) return Refuse(why, "it is there already");
        if (Within(g, toOwner, u.node)) return Refuse(why, "a unit cannot go into itself");
        if (owner && !same && units.size() == 1) return Refuse(why, "the last unit of a chain stays");
        const uint32_t node = u.node;
        // out of its chain
        Give(g, TakersOf(g, node), Up(g, *g.Find(node)));
        SetGeo(g, node, 0);
        g.Find(node)->owner = toOwner, g.Find(node)->lane = toLane;
        ClearFans(g);
        // into the other chain (its units without this one)
        const std::vector<RackUnit> target = RackChainUnits(g, toOwner, toLane);
        const int at = same && from < to ? to - 1 : to;
        Gap gap;
        if (!GapAt(g, toOwner, toLane, target, at, &gap, why)) return false;
        SetGeo(g, node, gap.above);
        Give(g, gap.takers, node);
        if (Node* n = g.Find(node); n->type == "merge") n->fan = gap.above != 0;
        if (at < (int)target.size())
            if (Node* below = g.Find(target[(size_t)at].node); below->type == "merge") below->fan = true;
        if (!WiresAllowed(g)) return Refuse(why, "a value wired into it would cross a Map, Iterate or Merge lane");
        return true;
    });
}

namespace {

bool IsMergeUnit(const Graph& g, uint32_t id)
{
    const Node* m = g.Find(id);
    return m && m->type == "merge";
}

// the lanes 0..n-1 as they are
std::vector<int> Lanes(const Graph& g, uint32_t merge)
{
    std::vector<int> v;
    for (size_t k = 0; k < g.Find(merge)->results.size(); k++) v.push_back((int)k);
    return v;
}

}  // namespace

bool RackAddLane(Graph& g, uint32_t mergeNode, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    std::vector<int> origin = Lanes(g, mergeNode);
    origin.push_back(-1);
    return Edit(g, {mergeNode}, mergeNode, origin, why, [&] {
        const Node* m = g.Find(mergeNode);
        const int lane = (int)m->results.size();
        const double x = m->x - kNodeColumnStep, y = m->y + 70.0 * lane;
        const uint32_t id = AddNode(g, "ident", x, y, mergeNode, lane);
        g.Find(mergeNode)->results.push_back(id);
        return true;
    });
}

bool RackRemoveLane(Graph& g, uint32_t mergeNode, int lane, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)g.Find(mergeNode)->results.size()) return Refuse(why, "no such lane");
    if (g.Find(mergeNode)->results.size() <= 2) return Refuse(why, "a Merge keeps two lanes");
    std::vector<int> origin = Lanes(g, mergeNode);
    origin.erase(origin.begin() + lane);
    return Edit(g, {mergeNode}, mergeNode, origin, why, [&] {
        std::vector<uint32_t> gone;
        for (const Node& n : g.nodes)
            if (n.owner == mergeNode && n.lane == lane) gone.push_back(n.id);
        for (uint32_t id : gone) RemoveNode(g, id);
        for (Node& n : g.nodes)
            if (n.owner == mergeNode && n.lane > lane) n.lane--;
        Node* m = g.Find(mergeNode);
        m->results.erase(m->results.begin() + lane);
        return true;
    });
}

bool RackDuplicateLane(Graph& g, uint32_t mergeNode, int lane, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)g.Find(mergeNode)->results.size()) return Refuse(why, "no such lane");
    std::vector<int> origin = Lanes(g, mergeNode);
    origin.insert(origin.begin() + lane + 1, -1);
    return Edit(g, {mergeNode}, mergeNode, origin, why, [&] {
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
    });
}

bool RackWrapLane(Graph& g, uint32_t mergeNode, int lane, std::string* why)
{
    if (!IsMergeUnit(g, mergeNode)) return Refuse(why, "not a Merge unit");
    if (lane < 0 || lane >= (int)g.Find(mergeNode)->results.size()) return Refuse(why, "no such lane");
    const uint32_t id = RackAddUnit(g, mergeNode, lane, (int)RackChainUnits(g, mergeNode, lane).size(), "points", why);
    if (!id) return false;
    g.Find(id)->In("count")->value = Value::I(1);
    return true;
}

bool RackGroupUpTo(Graph& g, uint32_t owner, int lane, int unit, const std::string& name, uint32_t* groupNode, std::string* why)
{
    return Edit(g, {owner}, 0, {}, why, [&] {
        const std::vector<RackUnit> units = RackChainUnits(g, owner, lane);
        if (unit < 0 || unit >= (int)units.size()) return Refuse(why, "no such unit");
        std::vector<uint32_t> nodes;
        for (int i = 0; i <= unit; i++) {
            const uint32_t id = units[(size_t)i].node;
            nodes.push_back(id);  // a container brings its inside
            // a group call the reader put before a candidate merge
            if (const Node* m = g.Find(id); m && IsCandidateMerge(*m))
                if (const uint32_t up = SharedCall(g, *m)) nodes.push_back(up);
        }
        if (nodes.empty()) return Refuse(why, "nothing to group");
        // a Pick left below whose Merge would go inside the group would pick nothing (final review of plan F4d, C1)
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
            if (n.type == "pick")
                if (const Node* c = PickCandidates(g, n); c && inside.count(c->id) != inside.count(n.id))
                    return Refuse(why, inside.count(c->id) ? "a Pick below picks from this Merge: include it"
                                                           : "a Pick in the group picks from a Merge outside it");
        uint32_t made = 0;
        if (!GroupSelection(g, nodes, name, &made)) return Refuse(why, "these units cannot become a group");
        if (groupNode) *groupNode = made;
        return true;
    });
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
