// DupliX 2 (design 09 "線の操作"; plan F2 Tasks 2-4): wire legs per view, cutting, reroutes, inserting on a wire,
// keeping links on delete, lazy connect, the node menu and link drag search. From src/dxg5/dx5_nodeops.cpp.
#include "dxg6/viewparts.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "dxg6/edit.h"

namespace dx5 {
namespace {

Pt Difference(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }

double Cross(Pt a, Pt b) { return a.x * b.y - a.y * b.x; }

bool Contains(const Box& box, Pt p) { return box.l <= p.x && p.x <= box.r && box.t <= p.y && p.y <= box.b; }

bool RangesOverlap(double a, double b, double c, double d)
{
    return std::max(a, b) >= std::min(c, d) && std::max(c, d) >= std::min(a, b);
}

// On overlap, return the first intersection measured from a.
bool Intersection(Pt a, Pt b, Pt c, Pt d, double& t)
{
    if (!RangesOverlap(a.x, b.x, c.x, d.x) || !RangesOverlap(a.y, b.y, c.y, d.y)) return false;
    const Pt ab = Difference(b, a), cd = Difference(d, c), offset = Difference(c, a);
    const double denominator = Cross(ab, cd);
    if (denominator != 0) {
        t = Cross(offset, cd) / denominator;
        const double u = Cross(offset, ab) / denominator;
        return t >= 0 && t <= 1 && u >= 0 && u <= 1;
    }
    if (Cross(offset, ab) != 0 || Cross(offset, cd) != 0) return false;
    t = 0;
    if (ab.x != 0 || ab.y != 0) {
        const bool useX = std::abs(ab.x) >= std::abs(ab.y);
        const Pt end = Difference(d, a);
        const double startT = useX ? offset.x / ab.x : offset.y / ab.y;
        const double endT = useX ? end.x / ab.x : end.y / ab.y;
        t = std::max(0.0, std::min(startT, endT));
    }
    return true;
}

Pt Along(Pt a, Pt b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }

template <class G, class Visitor>
void ForEachWire(G& g, Visitor visit)
{
    for (auto& node : g.nodes)
        for (auto& in : node.inputs) {
            if (in.link.from) visit(node.id, in.name, -1, in.link);
            for (int axis = 0; axis < 3; ++axis)
                if (in.part[axis].from) visit(node.id, in.name, axis, in.part[axis]);
        }
}

template <class G>
auto FindWire(G& g, const WireRef& wire)
{
    auto* node = g.Find(wire.to);
    auto* in = node ? node->In(wire.input) : nullptr;
    return !in || wire.axis < -1 || wire.axis >= 3 ? nullptr : wire.axis == -1 ? &in->link : &in->part[wire.axis];
}

std::string WireInputName(const WireRef& wire) { return wire.axis < 0 ? wire.input : wire.input + "." + "xyz"[wire.axis]; }

Link RerouteSource(const Reroute& r)
{
    if (r.fromReroute) return {0, 0, r.fromReroute};
    return {r.fromNode, r.fromOutput};
}

uint32_t OwnerOf(const Graph& g, uint32_t node)
{
    const Node* n = g.Find(node);
    return n ? n->owner : 0;
}

struct FrameBounds {
    Frame* frame;
    Box box;
    size_t depth;
};

std::vector<FrameBounds> FrameBoxes(Graph& g, const std::function<Box(const Frame&)>& frameBox)
{
    std::vector<FrameBounds> boxes;
    if (!frameBox) return boxes;
    for (Frame& frame : g.frames) {
        size_t depth = 0;
        const Frame* parent = &frame;
        while (parent->parent && depth < g.frames.size()) {
            parent = g.FindFrame(parent->parent);
            if (!parent) break;
            ++depth;
        }
        boxes.push_back({&frame, frameBox(frame), depth});
    }
    return boxes;
}

Frame* InnermostFrame(const std::vector<FrameBounds>& boxes, Pt at)
{
    const FrameBounds* inner = nullptr;
    for (const FrameBounds& box : boxes)
        if ((!inner || box.depth > inner->depth) && Contains(box.box, at)) inner = &box;
    return inner ? inner->frame : nullptr;
}

const char* kAcrossViews = "a wire across views cannot pass a reroute";

}  // namespace

std::array<Pt, 4> WireControls(Pt a, Pt b, double minDx)
{
    const double dx = std::max(minDx, std::abs(b.x - a.x) / 2);
    return {a, Pt{a.x + dx, a.y}, Pt{b.x - dx, b.y}, b};
}

std::vector<Pt> WireCurve(Pt a, Pt b, double minDx)
{
    constexpr int segments = 24;
    const auto controls = WireControls(a, b, minDx);
    std::vector<Pt> points;
    points.reserve(segments + 1);
    points.push_back(a);
    for (int i = 1; i < segments; ++i) {
        const double t = static_cast<double>(i) / segments;
        const double u = 1 - t;
        const double w0 = u * u * u, w1 = 3 * u * u * t;
        const double w2 = 3 * u * t * t, w3 = t * t * t;
        points.push_back({w0 * a.x + w1 * controls[1].x + w2 * controls[2].x + w3 * b.x,
                          w0 * a.y + w1 * controls[1].y + w2 * controls[2].y + w3 * b.y});
    }
    points.push_back(b);
    return points;
}

bool SegmentsCross(Pt a, Pt b, Pt c, Pt d, Pt* at)
{
    double t;
    if (!Intersection(a, b, c, d, t)) return false;
    if (at) *at = Along(a, b, t);
    return true;
}

bool SegmentHitsBox(Pt a, Pt b, const Box& box)
{
    if (Contains(box, a) || Contains(box, b)) return true;
    const Pt tl{box.l, box.t}, tr{box.r, box.t}, bl{box.l, box.b}, br{box.r, box.b};
    return SegmentsCross(a, b, tl, tr, nullptr) || SegmentsCross(a, b, tr, br, nullptr) ||
           SegmentsCross(a, b, br, bl, nullptr) || SegmentsCross(a, b, bl, tl, nullptr);
}

std::vector<WireLeg> BuildLegs(const Graph& g, const LegLayout& at)
{
    std::vector<WireLeg> legs;
    for (const Reroute& r : g.reroutes) {
        if (r.toNode) {
            const Node* node = g.Find(r.toNode);
            WireRef wire{r.toNode, r.toInput};
            PartName(r.toInput, &wire.input, &wire.axis);
            if (!node || !node->In(wire.input) || node->owner != at.view) continue;
            auto points = WireCurve({r.x, r.y}, at.inPort(wire), at.minDx);
            legs.push_back({0, std::move(wire), std::move(points), r.id});
            continue;
        }
        const Reroute* previous = g.FindReroute(r.fromReroute);
        if (!previous && (r.fromReroute || !g.Find(r.fromNode))) continue;
        if (ViewOf(g, r.id) != at.view) continue;
        const Pt source = previous ? Pt{previous->x, previous->y} : at.outPort(r.fromNode, r.fromOutput);
        legs.push_back({r.id, {}, WireCurve(source, {r.x, r.y}, at.minDx)});
    }
    ForEachWire(g, [&](uint32_t to, const std::string& input, int axis, const Link& link) {
        // a wire whose two ends are in the view (design 09 "開いた画面ごと")
        if (OwnerOf(g, to) != at.view || !g.Find(link.from) || OwnerOf(g, link.from) != at.view) return;
        const Reroute* previous = g.FindReroute(link.via);
        const Pt source = previous ? Pt{previous->x, previous->y} : at.outPort(link.from, link.output);
        WireRef wire{to, input, axis};
        auto points = WireCurve(source, at.inPort(wire), at.minDx);
        legs.push_back({0, std::move(wire), std::move(points)});
    });
    return legs;
}

std::vector<Crossing> PathCrossings(const std::vector<WireLeg>& legs, const std::vector<Pt>& path)
{
    constexpr size_t maxPathPoints = 256;
    const size_t pointCount = std::min(path.size(), maxPathPoints);
    std::vector<Crossing> crossings;
    for (size_t i = 0; i < legs.size(); ++i) {
        const auto& points = legs[i].points;
        for (size_t j = 1; j < pointCount; ++j) {
            const Pt a = path[j - 1], b = path[j];
            if (a.x == b.x && a.y == b.y) continue;
            double first = 2;
            for (size_t k = 1; k < points.size(); ++k) {
                double t;
                if (Intersection(a, b, points[k - 1], points[k], t)) first = std::min(first, t);
            }
            if (first > 1) continue;
            crossings.push_back({i, Along(a, b, first)});
            break;
        }
    }
    return crossings;
}

int CutWires(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path)
{
    std::vector<WireRef> cuts;
    std::unordered_set<uint32_t> shared, openInputs;
    for (const Crossing& crossing : PathCrossings(legs, path)) {
        const WireLeg& leg = legs[crossing.leg];
        if (leg.endReroute) shared.insert(leg.endReroute);
        else if (leg.openInput) openInputs.insert(leg.openInput);
        else cuts.push_back(leg.wire);
    }
    // Disconnect can prune reroutes, so collect every affected input while the chains are intact.
    if (!shared.empty())
        ForEachWire(g, [&](uint32_t to, const std::string& input, int axis, const Link& link) {
            if (!link.via) return;
            const auto chain = ViaChain(g, link);
            if (std::any_of(chain.begin(), chain.end(), [&](uint32_t id) { return shared.count(id) != 0; }))
                cuts.push_back({to, input, axis});
        });
    int count = 0;
    for (Reroute& r : g.reroutes) {
        if (openInputs.count(r.id)) {
            r.toNode = 0;
            ++count;
        } else if (r.openEnd) {
            const auto chain = ViaChain(g, {0, 0, r.id});
            if (std::any_of(chain.begin(), chain.end(), [&](uint32_t id) { return shared.count(id) != 0; })) {
                r.openEnd = false;
                ++count;
            }
        }
    }
    for (const WireRef& wire : cuts) {
        Link* link = FindWire(g, wire);
        if (!link || !link->from) continue;
        if (Disconnect(g, wire.to, WireInputName(wire))) {
            ++count;
        } else if (wire.axis >= 0) {
            // A stored component can outlive the math operation that allowed editing it.
            *link = {};
            ++count;
        }
    }
    TidyViewParts(g);
    return count;
}

std::vector<uint32_t> AddReroutes(Graph& g, const std::vector<WireLeg>& legs, const std::vector<Pt>& path,
                                  const std::function<Box(const Frame&)>& frameBox)
{
    struct Group {
        Link source;
        Pt sum;
        std::vector<size_t> legs;
    };
    std::map<std::tuple<uint32_t, uint32_t, int>, size_t> bySource;
    std::vector<Group> groups;
    for (const Crossing& crossing : PathCrossings(legs, path)) {
        const WireLeg& leg = legs[crossing.leg];
        Link source;
        if (leg.endReroute) {
            const Reroute* r = g.FindReroute(leg.endReroute);
            if (!r) continue;
            source = RerouteSource(*r);
        } else {
            const Link* wire = FindWire(g, leg.wire);
            if (!wire || !wire->from) continue;
            source = wire->via ? Link{0, 0, wire->via} : *wire;
        }
        const auto [it, inserted] = bySource.try_emplace({source.via, source.from, source.output}, groups.size());
        if (inserted) groups.push_back({source, {}, {}});
        Group& group = groups[it->second];
        group.sum.x += crossing.at.x;
        group.sum.y += crossing.at.y;
        group.legs.push_back(crossing.leg);
    }
    if (groups.empty()) return {};

    const auto boxes = FrameBoxes(g, frameBox);
    std::vector<uint32_t> added;
    for (const Group& group : groups) {
        const auto count = static_cast<double>(group.legs.size());
        const Pt at{group.sum.x / count, group.sum.y / count};
        const uint32_t id = NewViewId(g);
        g.reroutes.push_back({id, at.x, at.y, group.source.from, group.source.output, group.source.via});
        for (size_t index : group.legs) {
            const WireLeg& leg = legs[index];
            if (leg.endReroute) {
                Reroute* r = g.FindReroute(leg.endReroute);
                r->fromNode = 0;
                r->fromOutput = 0;
                r->fromReroute = id;
            } else {
                FindWire(g, leg.wire)->via = id;
            }
        }
        if (Frame* frame = InnermostFrame(boxes, at)) frame->reroutes.push_back(id);
        added.push_back(id);
    }
    return added;
}

bool RemoveReroute(Graph& g, uint32_t reroute)
{
    const Reroute* removed = g.FindReroute(reroute);
    if (!removed) return false;
    const Link source = RerouteSource(*removed);
    for (Reroute& r : g.reroutes) {
        if (r.fromReroute != reroute) continue;
        r.fromNode = source.from;
        r.fromOutput = source.output;
        r.fromReroute = source.via;
    }
    ForEachWire(g, [&](uint32_t, const std::string&, int, Link& link) {
        if (link.via == reroute) link.via = source.via;
    });
    g.reroutes.erase(std::remove_if(g.reroutes.begin(), g.reroutes.end(), [&](const Reroute& r) { return r.id == reroute; }),
                     g.reroutes.end());
    TidyViewParts(g);
    return true;
}

bool MoveReroute(Graph& g, uint32_t reroute, double x, double y)
{
    Reroute* r = g.FindReroute(reroute);
    if (!r) return false;
    r->x = x;
    r->y = y;
    return true;
}

uint32_t AddLooseReroute(Graph& g, Pt at, const Link& source, uint32_t to, const std::string& input)
{
    Reroute r;
    if (to) {
        const Link* target = InputLink(g, to, input);
        if (!target || target->from) return 0;
        r.toNode = to;
        r.toInput = input;
    } else {
        uint32_t from = source.from;
        int output = source.output;
        if (source.via) RerouteRoot(g, source.via, &from, &output);
        const Node* node = g.Find(from);
        if (!node || output < 0 || output >= static_cast<int>(OutputsOf(g, *node).size())) return 0;
        r.fromNode = source.via ? 0 : from;
        r.fromOutput = output;
        r.fromReroute = source.via;
        r.openEnd = true;
    }
    r.id = NewViewId(g);
    r.x = at.x;
    r.y = at.y;
    g.reroutes.push_back(std::move(r));
    return g.reroutes.back().id;
}

bool ConnectVia(Graph& g, uint32_t reroute, uint32_t to, const std::string& input, std::string* why)
{
    uint32_t from;
    int output;
    RerouteRoot(g, reroute, &from, &output);
    if (!from) {
        if (why) *why = "reroute has no source";
        return false;
    }
    if (g.Find(to) && OwnerOf(g, from) != OwnerOf(g, to)) {
        if (why) *why = kAcrossViews;
        return false;
    }
    // Connecting may temporarily orphan the chosen reroute when it replaces its only wire.
    auto reroutes = g.reroutes;
    auto frames = g.frames;
    if (!Connect(g, from, output, to, input, why)) return false;
    Link* link = InputLink(g, to, input);
    if (!link) {
        if (why) *why = "no such input: " + input;
        return false;
    }
    link->via = reroute;
    if (!g.FindReroute(reroute)) {
        g.reroutes = std::move(reroutes);
        g.frames = std::move(frames);
    }
    for (uint32_t id : ViaChain(g, *link)) g.FindReroute(id)->openEnd = false;
    TidyViewParts(g);
    return true;
}

bool ConnectRerouteEnd(Graph& g, uint32_t reroute, const Link& source, std::string* why)
{
    const Reroute* end = g.FindReroute(reroute);
    if (!end || !end->toNode) {
        if (why) *why = "reroute has no destination";
        return false;
    }
    const uint32_t to = end->toNode;
    const std::string input = end->toInput;
    uint32_t from = source.from;
    int output = source.output;
    if (source.via) RerouteRoot(g, source.via, &from, &output);
    if (g.Find(from) && OwnerOf(g, from) != OwnerOf(g, to)) {
        if (why) *why = kAcrossViews;
        return false;
    }
    auto reroutes = g.reroutes;
    auto frames = g.frames;
    if (!Connect(g, from, output, to, input, why)) return false;
    g.reroutes = std::move(reroutes);
    g.frames = std::move(frames);
    Reroute& joined = *g.FindReroute(reroute);
    joined.toNode = 0;
    joined.toInput.clear();
    joined.fromNode = source.via ? 0 : from;
    joined.fromOutput = output;
    joined.fromReroute = source.via;
    Link& link = *InputLink(g, to, input);
    link.via = reroute;
    for (uint32_t id : ViaChain(g, link)) g.FindReroute(id)->openEnd = false;
    TidyViewParts(g);
    return true;
}

}  // namespace dx5
