// DupliX 2 (design 09 "Frame と Reroute"; plan F2 Task 1): frames and reroutes kept, tidied and carried, and the
// frame operations, per view. From src/dxg5/dx5_viewparts.cpp with node ids for keys.
#include "dxg6/viewparts.h"

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "dxg6/edit.h"

namespace dx5 {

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

uint32_t OwnerOf(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    return n ? n->owner : 0;
}

uint32_t FrameView(const Graph& g, const Frame& f, std::unordered_set<uint32_t>& seen)
{
    if (!seen.insert(f.id).second) return 0;
    for (uint32_t id : f.nodes)
        if (g.Find(id)) return OwnerOf(g, id);
    for (uint32_t id : f.reroutes)
        if (g.FindReroute(id)) return ViewOf(g, id);
    for (const Frame& child : g.frames)
        if (child.parent == f.id && child.id != f.id) return FrameView(g, child, seen);
    return 0;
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

uint32_t ViewOf(const Graph& g, uint32_t part)
{
    if (const Node* n = g.Find(part)) return n->owner;
    if (const Reroute* r = g.FindReroute(part)) {
        uint32_t node = 0;
        RerouteRoot(g, part, &node, nullptr);
        if (node) return OwnerOf(g, node);
        return OwnerOf(g, r->toNode);
    }
    if (const Frame* f = g.FindFrame(part)) {
        std::unordered_set<uint32_t> seen;
        return FrameView(g, *f, seen);
    }
    return 0;
}

bool TidyViewParts(Graph& g)
{
    bool changed = false;
    std::unordered_set<uint32_t> used;
    auto checkLink = [&](Link& link, uint32_t owner) {
        if (!link.via) return;
        std::vector<uint32_t> chain;
        const Link root = TraceReroute(g, link.via, &chain);
        // a wire across views passes no reroute (design 09 "開いた画面ごと")
        if (!root.from || root.from != link.from || root.output != link.output || OwnerOf(g, root.from) != owner) {
            link.via = 0;
            changed = true;
            return;
        }
        used.insert(chain.begin(), chain.end());
    };
    for (Node& n : g.nodes)
        for (InputSlot& in : n.inputs) {
            checkLink(in.link, n.owner);
            for (Link& part : in.part) checkLink(part, n.owner);
        }
    for (const Reroute& r : g.reroutes) {
        if (r.openEnd) {
            std::vector<uint32_t> chain;
            if (TraceReroute(g, r.id, &chain).from) used.insert(chain.begin(), chain.end());
        } else if (r.toNode) {
            const Link* link = InputLink(g, r.toNode, r.toInput);
            if (link && !link->from) used.insert(r.id);
        }
    }
    // Marking whole valid chains leaves broken chains and unused branches out in one pass.
    changed |= EraseIf(g.reroutes, [&](const Reroute& r) { return used.count(r.id) == 0; });

    for (Frame& f : g.frames) {
        changed |= EraseIf(f.nodes, [&](uint32_t id) { return !g.Find(id); });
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
        auto empty = [&](const Frame& f) { return f.nodes.empty() && f.reroutes.empty() && parents.count(f.id) == 0; };
        if (!EraseIf(g.frames, empty)) break;
        changed = true;
    }
    return changed;
}

void CarryViewParts(const Graph& previous, Graph* out)
{
    out->frames = previous.frames;
    out->reroutes = previous.reroutes;
    // the reader keeps a node's id when it matches (05 "ノードの位置"); a new node's id is above previous.nextId
    auto kept = [&](uint32_t id) -> uint32_t { return id && out->Find(id) ? id : 0; };
    for (Reroute& r : out->reroutes) {
        if (r.fromNode) r.fromNode = kept(r.fromNode);
        if (r.toNode) r.toNode = kept(r.toNode);
    }
    auto carriedVia = [&](const Link& old, const Link& link) {
        return old.via && link.from && old.output == link.output && old.from == link.from ? old.via : 0u;
    };
    for (Node& node : out->nodes) {
        const Node* old = previous.Find(node.id);
        for (InputSlot& in : node.inputs) {
            const InputSlot* slot = old ? old->In(in.name) : nullptr;
            in.link.via = slot ? carriedVia(slot->link, in.link) : 0;
            for (int axis = 0; axis < 3; ++axis) in.part[axis].via = slot ? carriedVia(slot->part[axis], in.part[axis]) : 0;
        }
    }
    for (const Frame& f : out->frames) out->nextId = std::max(out->nextId, f.id + 1);
    for (const Reroute& r : out->reroutes) out->nextId = std::max(out->nextId, r.id + 1);
    TidyViewParts(*out);
}

uint32_t FrameOfNode(const Graph& g, uint32_t node)
{
    for (const Frame& f : g.frames)
        if (std::find(f.nodes.begin(), f.nodes.end(), node) != f.nodes.end()) return f.id;
    return 0;
}

uint32_t FrameOfReroute(const Graph& g, uint32_t reroute)
{
    for (const Frame& f : g.frames)
        if (std::find(f.reroutes.begin(), f.reroutes.end(), reroute) != f.reroutes.end()) return f.id;
    return 0;
}

namespace {

std::vector<uint32_t> FrameAncestors(const Graph& g, uint32_t id)
{
    std::vector<uint32_t> ancestors;
    std::unordered_set<uint32_t> seen;
    while (id && seen.insert(id).second) {
        const Frame* frame = g.FindFrame(id);
        if (!frame) break;
        ancestors.push_back(id);
        id = frame->parent;
    }
    return ancestors;
}

uint32_t FrameOfPart(const Graph& g, uint32_t id)
{
    if (g.Find(id)) return FrameOfNode(g, id);
    if (const Frame* frame = g.FindFrame(id)) return frame->parent;
    return FrameOfReroute(g, id);
}

bool IsWithinFrame(const std::vector<uint32_t>& ancestors, uint32_t frame)
{
    return std::find(ancestors.begin(), ancestors.end(), frame) != ancestors.end();
}

void DetachMembers(std::vector<uint32_t>& members, const std::unordered_set<uint32_t>& selected,
                   std::vector<uint32_t>& detached)
{
    EraseIf(members, [&](uint32_t member) {
        if (!selected.count(member)) return false;
        detached.push_back(member);
        return true;
    });
}

using FrameBoundsCache = std::unordered_map<uint32_t, std::optional<Box>>;

std::optional<Box> CollectFrameBounds(const Graph& g, const Frame& frame, const FrameLayout& at, FrameBoundsCache& boxes)
{
    const auto [entry, inserted] = boxes.try_emplace(frame.id);
    // An unfinished entry also stops recursion if a parent cycle has not been tidied.
    auto& cached = entry->second;
    if (!inserted) return cached;

    std::optional<Box> bounds;
    auto include = [&](Box box) {
        if (!bounds) {
            bounds = box;
            return;
        }
        bounds->l = std::min(bounds->l, box.l);
        bounds->t = std::min(bounds->t, box.t);
        bounds->r = std::max(bounds->r, box.r);
        bounds->b = std::max(bounds->b, box.b);
    };
    if (at.nodeBox)
        for (uint32_t id : frame.nodes)
            if (const Node* node = g.Find(id)) include(at.nodeBox(*node));
    for (uint32_t id : frame.reroutes)
        if (const Reroute* reroute = g.FindReroute(id)) {
            const double x = reroute->x, y = reroute->y, radius = at.rerouteR;
            include({x - radius, y - radius, x + radius, y + radius});
        }
    for (const Frame& child : g.frames) {
        if (child.parent != frame.id) continue;
        if (const auto box = CollectFrameBounds(g, child, at, boxes)) include(*box);
    }
    if (bounds) cached = Box{bounds->l - at.pad, bounds->t - (at.titleH + at.pad), bounds->r + at.pad, bounds->b + at.pad};
    return cached;
}

}  // namespace

uint32_t JoinInFrame(Graph& g, const std::vector<uint32_t>& nodes, const std::vector<uint32_t>& reroutes)
{
    // the first part's view: the others of another view are left out (design 09 "開いた画面ごと")
    uint32_t first = 0;
    for (uint32_t id : nodes)
        if (!first && g.Find(id)) first = id;
    for (uint32_t id : reroutes)
        if (!first && g.FindReroute(id)) first = id;
    if (!first) return 0;
    const uint32_t view = ViewOf(g, first);
    Frame joined;
    std::unordered_set<uint32_t> selectedNodes, selectedReroutes;
    for (uint32_t id : nodes)
        if (g.Find(id) && ViewOf(g, id) == view && selectedNodes.insert(id).second) joined.nodes.push_back(id);
    for (uint32_t id : reroutes)
        if (g.FindReroute(id) && ViewOf(g, id) == view && selectedReroutes.insert(id).second) joined.reroutes.push_back(id);

    const uint32_t firstFrame = joined.nodes.empty() ? FrameOfReroute(g, joined.reroutes.front())
                                                     : FrameOfNode(g, joined.nodes.front());
    auto common = FrameAncestors(g, firstFrame);
    auto intersect = [&](uint32_t id) {
        if (common.empty()) return;
        const auto ancestors = FrameAncestors(g, id);
        EraseIf(common, [&](uint32_t candidate) {
            return std::find(ancestors.begin(), ancestors.end(), candidate) == ancestors.end();
        });
    };
    for (uint32_t id : joined.nodes) intersect(FrameOfNode(g, id));
    for (uint32_t id : joined.reroutes) intersect(FrameOfReroute(g, id));

    for (Frame& frame : g.frames) {
        EraseIf(frame.nodes, [&](uint32_t id) { return selectedNodes.count(id) != 0; });
        EraseIf(frame.reroutes, [&](uint32_t id) { return selectedReroutes.count(id) != 0; });
    }
    const uint32_t id = NewViewId(g);
    joined.id = id;
    joined.parent = common.empty() ? 0 : common.front();
    g.frames.push_back(std::move(joined));
    TidyViewParts(g);
    return g.FindFrame(id) ? id : 0;
}

bool RemoveFrame(Graph& g, uint32_t frame)
{
    const Frame* removed = g.FindFrame(frame);
    if (!removed) return false;
    Frame* parent = g.FindFrame(removed->parent);
    if (parent == removed) parent = nullptr;
    if (parent) {
        parent->nodes.insert(parent->nodes.end(), removed->nodes.begin(), removed->nodes.end());
        parent->reroutes.insert(parent->reroutes.end(), removed->reroutes.begin(), removed->reroutes.end());
    }
    for (Frame& child : g.frames)
        if (child.parent == frame) child.parent = parent ? parent->id : 0;
    EraseIf(g.frames, [&](const Frame& f) { return f.id == frame; });
    TidyViewParts(g);
    return true;
}

bool RemoveFromFrame(Graph& g, const std::vector<uint32_t>& nodes, const std::vector<uint32_t>& reroutes)
{
    const std::unordered_set<uint32_t> selectedNodes(nodes.begin(), nodes.end());
    const std::unordered_set<uint32_t> selectedReroutes(reroutes.begin(), reroutes.end());
    // Collect each frame's selection before adding it to its parent.
    std::vector<Frame> detached;
    for (Frame& frame : g.frames) {
        Frame members;
        members.parent = frame.parent;
        DetachMembers(frame.nodes, selectedNodes, members.nodes);
        DetachMembers(frame.reroutes, selectedReroutes, members.reroutes);
        if (!members.nodes.empty() || !members.reroutes.empty()) detached.push_back(std::move(members));
    }
    if (detached.empty()) return false;
    for (const Frame& members : detached)
        if (Frame* parent = g.FindFrame(members.parent)) {
            parent->nodes.insert(parent->nodes.end(), members.nodes.begin(), members.nodes.end());
            parent->reroutes.insert(parent->reroutes.end(), members.reroutes.begin(), members.reroutes.end());
        }
    TidyViewParts(g);
    return true;
}

bool CanAttachToFrame(const Graph& g, uint32_t part, uint32_t frame)
{
    if (!g.FindFrame(frame) || (!g.Find(part) && !g.FindReroute(part) && !g.FindFrame(part))) return false;
    const auto ancestors = FrameAncestors(g, frame);
    if (IsWithinFrame(ancestors, part)) return false;  // Self or descendant.
    if (ViewOf(g, part) != ViewOf(g, frame)) return false;
    const uint32_t parent = FrameOfPart(g, part);
    return !parent || (parent != frame && IsWithinFrame(ancestors, parent));
}

bool AttachToFrame(Graph& g, const std::vector<uint32_t>& ids, uint32_t frame)
{
    if (!g.FindFrame(frame)) return false;
    bool changed = false;
    for (uint32_t id : ids) {
        if (!CanAttachToFrame(g, id, frame)) continue;
        Frame* parent = g.FindFrame(FrameOfPart(g, id));
        Frame* target = g.FindFrame(frame);
        if (g.Find(id)) {
            target->nodes.push_back(id);
            if (parent) EraseIf(parent->nodes, [&](uint32_t member) { return member == id; });
        } else if (Frame* child = g.FindFrame(id)) {
            child->parent = frame;
        } else {
            target->reroutes.push_back(id);
            if (parent) EraseIf(parent->reroutes, [&](uint32_t member) { return member == id; });
        }
        changed = true;
    }
    if (changed) TidyViewParts(g);
    return changed;
}

bool DetachFromFrames(Graph& g, const std::vector<uint32_t>& ids)
{
    bool changed = false;
    for (uint32_t id : ids) {
        Frame* parent = g.FindFrame(FrameOfPart(g, id));
        if (!parent) continue;
        if (g.Find(id)) {
            EraseIf(parent->nodes, [&](uint32_t member) { return member == id; });
        } else if (Frame* child = g.FindFrame(id)) {
            child->parent = 0;
        } else {
            EraseIf(parent->reroutes, [&](uint32_t member) { return member == id; });
        }
        changed = true;
    }
    if (changed) TidyViewParts(g);
    return changed;
}

bool RenameFrame(Graph& g, uint32_t frame, const std::string& name)
{
    Frame* target = g.FindFrame(frame);
    if (!target) return false;
    target->name = name.empty() ? "Frame" : name;
    return true;
}

bool MoveFrame(Graph& g, uint32_t frame, double dx, double dy)
{
    const Frame* root = g.FindFrame(frame);
    if (!root) return false;
    std::vector<const Frame*> pending{root};
    std::unordered_set<uint32_t> seenFrames, movedReroutes, movedNodes;
    while (!pending.empty()) {
        const Frame* current = pending.back();
        pending.pop_back();
        if (!seenFrames.insert(current->id).second) continue;
        for (uint32_t id : current->nodes)
            if (Node* node = g.Find(id); node && movedNodes.insert(id).second) node->x += dx, node->y += dy;
        for (uint32_t id : current->reroutes)
            if (Reroute* reroute = g.FindReroute(id); reroute && movedReroutes.insert(id).second)
                reroute->x += dx, reroute->y += dy;
        for (const Frame& child : g.frames)
            if (child.parent == current->id) pending.push_back(&child);
    }
    return true;
}

Box FrameBox(const Graph& g, uint32_t frame, const FrameLayout& at)
{
    const Frame* target = g.FindFrame(frame);
    if (!target) return {};
    FrameBoundsCache boxes;
    return CollectFrameBounds(g, *target, at, boxes).value_or(Box{});
}

uint32_t FrameAt(const Graph& g, Pt p, const FrameLayout& at)
{
    FrameBoundsCache boxes;
    uint32_t hit = 0;
    size_t deepest = 0;
    for (const Frame& frame : g.frames) {
        if (ViewOf(g, frame.id) != at.view) continue;
        const auto box = CollectFrameBounds(g, frame, at, boxes);
        if (box && p.x >= box->l && p.x <= box->r && p.y >= box->t && p.y <= box->b) {
            const size_t depth = FrameAncestors(g, frame.id).size();
            if (depth > deepest) deepest = depth, hit = frame.id;
        }
    }
    return hit;
}

// Keep frames at the same depth in stored order.
std::vector<const Frame*> FramesInDrawOrder(const Graph& g, uint32_t view)
{
    std::vector<std::pair<size_t, const Frame*>> byDepth;
    for (const Frame& f : g.frames)
        if (ViewOf(g, f.id) == view) byDepth.emplace_back(FrameAncestors(g, f.id).size(), &f);
    std::stable_sort(byDepth.begin(), byDepth.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<const Frame*> order;
    order.reserve(byDepth.size());
    for (const auto& [depth, frame] : byDepth) order.push_back(frame);
    return order;
}

uint32_t FrameToAttach(const Graph& g, Pt p, const FrameLayout& at, const std::vector<uint32_t>& excluded)
{
    const auto order = FramesInDrawOrder(g, at.view);
    FrameBoundsCache boxes;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const Frame& frame = **it;
        if (std::find(excluded.begin(), excluded.end(), frame.id) != excluded.end()) continue;
        const auto box = CollectFrameBounds(g, frame, at, boxes);
        if (box && p.x >= box->l && p.x <= box->r && p.y >= box->t && p.y <= box->b) return frame.id;
    }
    return 0;
}

}  // namespace dx5
