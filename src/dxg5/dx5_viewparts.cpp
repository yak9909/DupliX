#include "dxg5/viewparts.h"

#include <algorithm>
#include <unordered_set>

namespace dx5 {

Frame* Graph::FindFrame(uint32_t id)
{
    for (Frame& f : frames)
        if (f.id == id) return &f;
    return nullptr;
}

const Frame* Graph::FindFrame(uint32_t id) const
{
    for (const Frame& f : frames)
        if (f.id == id) return &f;
    return nullptr;
}

Reroute* Graph::FindReroute(uint32_t id)
{
    for (Reroute& r : reroutes)
        if (r.id == id) return &r;
    return nullptr;
}

const Reroute* Graph::FindReroute(uint32_t id) const
{
    for (const Reroute& r : reroutes)
        if (r.id == id) return &r;
    return nullptr;
}

uint32_t NewViewId(Graph& g) { return g.nextId++; }

namespace {

Link TraceReroute(const Graph& g, uint32_t id, std::vector<uint32_t>* chain)
{
    std::unordered_set<uint32_t> seen;
    while (id && seen.insert(id).second) {
        const Reroute* r = g.FindReroute(id);
        if (!r) break;
        if (chain) chain->push_back(id);
        if (!r->fromReroute) {
            if (r->fromNode && g.Find(r->fromNode)) return {r->fromNode, r->fromOutput};
            break;
        }
        id = r->fromReroute;
    }
    return {};
}

template <class T, class Predicate>
bool EraseIf(std::vector<T>& items, Predicate remove)
{
    const auto first = std::remove_if(items.begin(), items.end(), remove);
    if (first == items.end()) return false;
    items.erase(first, items.end());
    return true;
}

}  // namespace

void RerouteRoot(const Graph& g, uint32_t reroute, uint32_t* node, int* output)
{
    const Link root = TraceReroute(g, reroute, nullptr);
    if (node) *node = root.from;
    if (output) *output = root.output;
}

std::vector<uint32_t> ViaChain(const Graph& g, const Link& l)
{
    std::vector<uint32_t> chain;
    TraceReroute(g, l.via, &chain);
    return chain;
}

bool TidyViewParts(Graph& g)
{
    bool changed = false;
    std::unordered_set<uint32_t> used;
    auto checkLink = [&](Link& link) {
        if (!link.via) return;
        std::vector<uint32_t> chain;
        const Link root = TraceReroute(g, link.via, &chain);
        if (!root.from || root.from != link.from || root.output != link.output) {
            link.via = 0;
            changed = true;
            return;
        }
        used.insert(chain.begin(), chain.end());
    };
    for (Node& n : g.nodes)
        for (InputSlot& in : n.inputs) {
            checkLink(in.link);
            for (Link& part : in.part) checkLink(part);
        }
    // Marking whole valid chains leaves broken chains and unused branches out in one pass.
    changed |= EraseIf(g.reroutes, [&](const Reroute& r) { return used.count(r.id) == 0; });

    for (Frame& f : g.frames) {
        changed |= EraseIf(f.nodes, [&](const std::string& key) { return !g.FindKey(key); });
        changed |= EraseIf(f.reroutes, [&](uint32_t id) { return !g.FindReroute(id); });
        std::unordered_set<uint32_t> seen;
        for (Frame* child = &f; child->parent;) {
            seen.insert(child->id);
            Frame* parent = g.FindFrame(child->parent);
            if (!parent || seen.count(parent->id)) {
                child->parent = 0;
                changed = true;
                break;
            }
            child = parent;
        }
    }
    while (!g.frames.empty()) {
        std::unordered_set<uint32_t> parents;
        for (const Frame& f : g.frames)
            if (f.parent) parents.insert(f.parent);
        // Removing empty leaves can make their parents empty on the next pass.
        auto empty = [&](const Frame& f) {
            return f.nodes.empty() && f.reroutes.empty() && parents.count(f.id) == 0;
        };
        if (!EraseIf(g.frames, empty)) break;
        changed = true;
    }
    return changed;
}

void CarryViewParts(const Graph& previous, Graph* out)
{
    out->frames = previous.frames;
    out->reroutes = previous.reroutes;
    auto sourceInOut = [&](uint32_t id) -> uint32_t {
        const Node* old = previous.Find(id);
        const Node* current = old ? out->FindKey(old->key) : nullptr;
        return current ? current->id : 0;
    };
    for (Reroute& r : out->reroutes)
        if (r.fromNode) r.fromNode = sourceInOut(r.fromNode);

    if (!out->reroutes.empty()) {
        auto carriedVia = [&](const Link& old, const Link& link) {
            return old.via && link.from && old.output == link.output && sourceInOut(old.from) == link.from
                ? old.via : 0u;
        };
        for (Node& node : out->nodes) {
            const Node* old = previous.FindKey(node.key);
            for (InputSlot& in : node.inputs) {
                const InputSlot* slot = old ? old->In(in.name) : nullptr;
                in.link.via = slot ? carriedVia(slot->link, in.link) : 0;
                for (int axis = 0; axis < 3; ++axis)
                    in.part[axis].via = slot ? carriedVia(slot->part[axis], in.part[axis]) : 0;
            }
        }
    }
    TidyViewParts(*out);
}

uint32_t FrameOfNode(const Graph& g, const std::string& key)
{
    for (const Frame& f : g.frames)
        if (std::find(f.nodes.begin(), f.nodes.end(), key) != f.nodes.end()) return f.id;
    return 0;
}

uint32_t FrameOfReroute(const Graph& g, uint32_t reroute)
{
    for (const Frame& f : g.frames)
        if (std::find(f.reroutes.begin(), f.reroutes.end(), reroute) != f.reroutes.end()) return f.id;
    return 0;
}

}  // namespace dx5
