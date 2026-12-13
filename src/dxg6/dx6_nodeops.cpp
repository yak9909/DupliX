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
    uint32_t view;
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
        boxes.push_back({&frame, frameBox(frame), depth, ViewOf(g, frame.id)});
    }
    return boxes;
}

// the innermost frame of the view around `at` (a frame holds one view: design 09 "開いた画面ごと")
Frame* InnermostFrame(const std::vector<FrameBounds>& boxes, Pt at, uint32_t view)
{
    const FrameBounds* inner = nullptr;
    for (const FrameBounds& box : boxes)
        if (box.view == view && (!inner || box.depth > inner->depth) && Contains(box.box, at)) inner = &box;
    return inner ? inner->frame : nullptr;
}

const char* kAcrossViews = "a wire across views cannot pass a reroute";

Type DeclaredInputType(const Graph& g, const Node& node, const std::string& input)
{
    const InputDef* def = InputDefOf(g, node, input);
    return def ? def->type : Type::Any;
}

int SocketPriority(Type type)
{
    switch (type) {
    case Type::Geometry: return 6;  // (Color, 5, comes with the Color type: after plan E)
    case Type::Vector:
    case Type::Rotation: return 4;
    case Type::Float: return 3;
    case Type::Int: return 2;
    case Type::Bool: return 1;
    default: return 0;
    }
}

bool WireTypesFit(Type from, Type declared, Type mathType, int axis)
{
    if (axis >= 0) return TypeFits(from, Type::Float);
    return TypeFits(from, declared) && (declared == Type::Geometry || TypeFits(from, mathType, true));
}

bool WireTypeFits(const Graph& g, Type from, const Node& to, const WireRef& wire)
{
    const InputSlot* slot = to.In(wire.input);
    if (!slot) return false;
    const Type declared = DeclaredInputType(g, to, wire.input);
    return WireTypesFit(from, declared, MathInputType(g, to, static_cast<int>(slot - to.inputs.data())), wire.axis);
}

double DistanceToSegmentSquared(Pt p, Pt a, Pt b)
{
    const Pt ab = Difference(b, a), ap = Difference(p, a);
    const double lengthSquared = ab.x * ab.x + ab.y * ab.y;
    const double t = lengthSquared ? std::clamp((ap.x * ab.x + ap.y * ab.y) / lengthSquared, 0.0, 1.0) : 0;
    const Pt d = Difference(p, Along(a, b, t));
    return d.x * d.x + d.y * d.y;
}

using NodeLinks = std::unordered_map<uint32_t, std::vector<uint32_t>>;

std::unordered_set<uint32_t> Reachable(const NodeLinks& links, uint32_t start, uint32_t stop = 0)
{
    std::unordered_set<uint32_t> seen;
    if (stop) seen.insert(stop);
    std::vector<uint32_t> pending{start};
    while (!pending.empty()) {
        const uint32_t id = pending.back();
        pending.pop_back();
        if (!seen.insert(id).second) continue;
        const auto it = links.find(id);
        if (it != links.end()) pending.insert(pending.end(), it->second.begin(), it->second.end());
    }
    if (stop) seen.erase(stop);
    return seen;
}

std::vector<uint32_t> UpstreamFirst(const Graph& g, const std::unordered_set<uint32_t>& selected)
{
    NodeLinks upstream;
    ForEachWire(g, [&](uint32_t to, const std::string&, int, const Link& link) {
        if (selected.count(to) && selected.count(link.from)) upstream[to].push_back(link.from);
    });
    std::vector<uint32_t> order;
    std::unordered_set<uint32_t> seen;
    const auto visit = [&](const auto& self, uint32_t id) -> void {
        if (!seen.insert(id).second) return;
        const auto inputs = upstream.find(id);
        if (inputs != upstream.end())
            for (uint32_t from : inputs->second) self(self, from);
        order.push_back(id);
    };
    for (const Node& node : g.nodes)
        if (selected.count(node.id)) visit(visit, node.id);
    return order;
}

bool DissolveNode(Graph& g, uint32_t id)
{
    const Node* node = g.Find(id);
    if (!node) return false;
    std::vector<Link> sources;
    for (const InputSlot& input : node->inputs) {
        if (input.link.from) sources.push_back(input.link);
        for (const Link& part : input.part)
            if (part.from) sources.push_back(part);
    }
    std::vector<WireRef> targets;
    ForEachWire(g, [&](uint32_t to, const std::string& input, int axis, const Link& link) {
        if (link.from == id) targets.push_back({to, input, axis});
    });
    // a lane that gave this node gives what fed its main input (in the same view), as a wire would be kept
    uint32_t feeder = 0;
    if (const int k = MainInput(g, *node); k >= 0)
        if (const Node* f = g.Find(node->inputs[k].link.from); f && f->owner == node->owner) feeder = f->id;
    std::vector<std::pair<uint32_t, size_t>> lanes;
    for (const Node& n : g.nodes)
        for (size_t lane = 0; lane < n.results.size(); lane++)
            if (n.results[lane] == id) lanes.push_back({n.id, lane});
    // Remove the old wires (and a container's inside) before Connect checks the new wires.
    RemoveNode(g, id, false);
    for (const auto& [container, lane] : lanes)
        if (Node* c = g.Find(container)) c->results[lane] = feeder;
    for (const WireRef& wire : targets) {
        const Node* target = g.Find(wire.to);
        if (!target) continue;
        for (const Link& source : sources) {
            const Node* from = g.Find(source.from);
            if (!from || source.output < 0 || source.output >= (int)OutputsOf(g, *from).size()) continue;
            if (!WireTypeFits(g, OutputType(g, *from, source.output), *target, wire)) continue;
            Connect(g, source.from, source.output, wire.to, WireInputName(wire), nullptr);
            // A refused connection leaves the input unwired.
            break;
        }
    }
    return true;
}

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
    // is `node` inside a container that is in the view (at any depth)?
    auto inContainerOfView = [&](uint32_t node) {
        uint32_t c = OwnerOf(g, node);
        for (size_t steps = 0; c && steps <= g.nodes.size(); steps++) {
            if (OwnerOf(g, c) == at.view) return true;
            c = OwnerOf(g, c);
        }
        return false;
    };
    // is the view inside the container `owner` (or owner is the drawn body)?
    auto outsideOfView = [&](uint32_t owner) {
        for (uint32_t c = at.view, steps = 0; c && steps <= g.nodes.size(); steps++) {
            c = OwnerOf(g, c);
            if (c == owner) return true;
        }
        return false;
    };
    ForEachWire(g, [&](uint32_t to, const std::string& input, int axis, const Link& link) {
        if (!g.Find(link.from)) return;
        const uint32_t fromView = OwnerOf(g, link.from), toView = OwnerOf(g, to);
        // a wire across views (plan F3c): its end in the view or in a container of it, its source in the view or
        // outside it, not both in the view
        const bool toHere = toView == at.view || inContainerOfView(to);
        const bool fromHere = fromView == at.view || outsideOfView(fromView);
        if (toHere && fromHere && !(toView == at.view && fromView == at.view)) {
            WireRef wire{to, input, axis};
            auto points = WireCurve(at.outPort(link.from, link.output), at.inPort(wire), at.minDx);
            legs.push_back({0, std::move(wire), std::move(points), 0, true});
            return;
        }
        // a wire whose two ends are in the view (design 09 "開いた画面ごと")
        if (toView != at.view || fromView != at.view) return;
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
        if (leg.across) continue;  // a wire across views passes no reroute (F2)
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
        if (Frame* frame = InnermostFrame(boxes, at, ViewOf(g, id))) frame->reroutes.push_back(id);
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

int MainInput(const Graph& g, const Node& n)
{
    int best = -1, priority = -1;
    for (int k = 0; k < (int)n.inputs.size(); ++k) {
        if (!InputVisible(g, n, k)) continue;
        Type type = MathInputType(g, n, k);
        if (type == Type::Any) type = DeclaredInputType(g, n, n.inputs[k].name);
        const int rank = SocketPriority(type);
        if (rank > priority) best = k, priority = rank;
    }
    return best;
}

int MainOutput(const Graph& g, const Node& n)
{
    const auto outputs = OutputsOf(g, n);
    int best = -1, priority = -1;
    for (int k = 0; k < (int)outputs.size(); ++k) {
        const int rank = SocketPriority(OutputType(g, n, k));
        if (rank > priority) best = k, priority = rank;
    }
    return best;
}

bool CanInsertOnWire(const Graph& g, uint32_t node, bool newlyAdded)
{
    const Node* n = g.Find(node);
    if (!n || MainInput(g, *n) < 0 || MainOutput(g, *n) < 0) return false;
    if (newlyAdded) return true;
    bool wired = false;
    ForEachWire(g, [&](uint32_t to, const std::string&, int, const Link& link) { wired |= to == node || link.from == node; });
    return !wired;
}

bool WireUnderNode(const Graph& g, const std::vector<WireLeg>& legs, uint32_t node, const Box& nodeBox, WireRef* hit)
{
    const Pt corner{nodeBox.l, nodeBox.t};
    const WireLeg* best = nullptr;
    double distance = std::numeric_limits<double>::infinity();
    for (const WireLeg& leg : legs) {
        if (leg.endReroute || leg.across || leg.wire.to == node) continue;
        const Link* link = FindWire(g, leg.wire);
        if (!link || !link->from || link->from == node) continue;
        for (size_t k = 1; k < leg.points.size(); ++k) {
            const Pt a = leg.points[k - 1], b = leg.points[k];
            if (!SegmentHitsBox(a, b, nodeBox)) continue;
            const double candidate = DistanceToSegmentSquared(corner, a, b);
            if (candidate < distance) best = &leg, distance = candidate;
        }
    }
    if (best && hit) *hit = best->wire;
    return best != nullptr;
}

bool InsertOnWire(Graph& g, uint32_t node, const WireRef& wire, std::string* why)
{
    auto refuse = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    const Node* n = g.Find(node);
    if (!n) return refuse("no such node");
    const int input = MainInput(g, *n), output = MainOutput(g, *n);
    if (input < 0 || output < 0) return refuse("node needs an input and an output");
    const Link* link = FindWire(g, wire);
    if (!link || !link->from) return refuse("no such wire");
    Link source = *link;
    const auto chain = ViaChain(g, source);
    if (source.via) {
        RerouteRoot(g, source.via, &source.from, &source.output);
        if (source.from != link->from || source.output != link->output) return refuse("invalid reroute source");
    }
    if (source.from == node || wire.to == node) return refuse("wire already touches the node");
    const Node* from = g.Find(source.from);
    if (!from || source.output < 0 || source.output >= (int)OutputsOf(g, *from).size())
        return refuse("wire has no source output");

    const WireRef main{node, n->inputs[input].name};
    Graph trial = g;
    Node& inserted = *trial.Find(node);
    const Node& target = *trial.Find(wire.to);
    if (WireTypeFits(trial, OutputType(g, *from, source.output), inserted, main)) {
        // The original wire keeps the reroute chain alive while Connect prepares the new input.
        if (!Connect(trial, source.from, source.output, node, main.input, why)) return false;
        if (!chain.empty()) InputLink(trial, node, main.input)->via = chain.front();
    }
    if (WireTypeFits(trial, OutputType(trial, inserted, output), target, wire)) {
        if (!Connect(trial, node, output, wire.to, WireInputName(wire), why)) return false;
    } else {
        *FindWire(trial, wire) = {};
        TidyViewParts(trial);
    }
    g = std::move(trial);
    return true;
}

void AutoOffset(Graph& g, uint32_t inserted, bool towardUpstream, const OffsetLayout& at)
{
    const Node* n = g.Find(inserted);
    if (!n || !at.nodeBox) return;
    const int input = MainInput(g, *n), output = MainOutput(g, *n);
    if (input < 0 || output < 0) return;
    const Node* source = g.Find(n->inputs[input].link.from);
    if (!source) return;
    const uint32_t view = n->owner;

    uint32_t targetId = 0;
    NodeLinks upstream, downstream;
    ForEachWire(g, [&](uint32_t to, const std::string&, int, const Link& link) {
        upstream[to].push_back(link.from);
        downstream[link.from].push_back(to);
        if (!targetId && link.from == inserted && link.output == output) targetId = to;
    });
    const Node* target = g.Find(targetId);
    if (!target) return;
    const Box box = at.nodeBox(*n);
    const double gapL = box.l - at.nodeBox(*source).r;
    const double gapR = at.nodeBox(*target).l - box.r;
    const double shift = 2 * at.margin - (gapL + gapR);
    if (shift <= 0) return;

    // only the nodes of the inserted node's view move (design 09 "開いた画面ごと")
    if (towardUpstream) {
        const auto moved = Reachable(upstream, source->id, inserted);
        for (Node& node : g.nodes)
            if (moved.count(node.id) && node.owner == view) node.x -= shift;
    } else {
        const auto protectedNodes = Reachable(upstream, inserted);
        const auto moved = Reachable(downstream, targetId, inserted);
        for (Node& node : g.nodes)
            if (moved.count(node.id) && !protectedNodes.count(node.id) && node.owner == view) node.x += shift;
    }
}

// a group's input, or an opened Expression's output (its interface: it is written back from them)
bool IsGroupInterfaceNode(const Node& node) { return node.type == "param" || node.type == "expr_output"; }

bool DeleteKeepingLinks(Graph& g, const std::vector<uint32_t>& ids)
{
    std::unordered_set<uint32_t> selectedNodes, selectedReroutes, selectedFrames;
    std::vector<uint32_t> pendingFrames;
    for (uint32_t id : ids) {
        if (const Node* node = g.Find(id); node && !IsGroupInterfaceNode(*node)) selectedNodes.insert(id);
        if (g.FindReroute(id)) selectedReroutes.insert(id);
        if (g.FindFrame(id)) pendingFrames.push_back(id);
    }
    // Collect the full selection before RemoveFrame and RemoveReroute change membership.
    while (!pendingFrames.empty()) {
        const uint32_t id = pendingFrames.back();
        pendingFrames.pop_back();
        if (!selectedFrames.insert(id).second) continue;
        const Frame* frame = g.FindFrame(id);
        for (uint32_t member : frame->nodes)
            if (const Node* node = g.Find(member); node && !IsGroupInterfaceNode(*node)) selectedNodes.insert(member);
        selectedReroutes.insert(frame->reroutes.begin(), frame->reroutes.end());
        for (const Frame& child : g.frames)
            if (child.parent == id) pendingFrames.push_back(child.id);
    }
    bool changed = false;
    for (uint32_t id : selectedReroutes) changed |= RemoveReroute(g, id);
    for (uint32_t id : selectedFrames) changed |= RemoveFrame(g, id);
    for (uint32_t id : UpstreamFirst(g, selectedNodes)) changed |= DissolveNode(g, id);
    if (changed) TidyViewParts(g);
    return changed;
}

bool DetachKeepingLinks(Graph& g, const std::vector<uint32_t>& ids)
{
    std::vector<uint32_t> nodes;
    for (uint32_t id : ids)
        if (const Node* node = g.Find(id); node && !IsGroupInterfaceNode(*node)) nodes.push_back(id);
    if (nodes.empty()) return false;

    // Dissolve on a copy so consecutive nodes bypass in the same order as Ctrl+X. The missing nodes also name the
    // inside of a detached container (taken with it).
    Graph dissolved = g;
    DeleteKeepingLinks(dissolved, nodes);
    std::unordered_set<uint32_t> detached;
    for (const Node& node : g.nodes)
        if (!dissolved.Find(node.id)) detached.insert(node.id);

    bool changed = false;
    const auto fromDetached = [&](const Link& link) { return detached.count(link.from) != 0; };
    const auto clearIncoming = [&](Link& link) {
        if (link.from && !fromDetached(link)) {
            link = {};
            changed = true;
        }
    };
    for (Node& node : g.nodes) {
        const Node* outside = dissolved.Find(node.id);
        for (InputSlot& input : node.inputs) {
            if (!outside) {
                clearIncoming(input.link);
                for (Link& part : input.part) clearIncoming(part);
            } else if (fromDetached(input.link) || std::any_of(input.part, input.part + 3, fromDetached)) {
                const InputSlot& bypass = *outside->In(input.name);
                input.link = bypass.link;
                std::copy_n(bypass.part, 3, input.part);
                changed = true;
            }
        }
    }
    if (changed) TidyViewParts(g);
    return changed;
}

uint32_t LazyNodeAt(const Graph& g, Pt p, const std::function<Box(const Node&)>& nodeBox, uint32_t view)
{
    if (!nodeBox) return 0;
    uint32_t inside = 0, nearest = 0;
    size_t containing = 0;
    double distance = std::numeric_limits<double>::infinity();
    for (const Node& node : g.nodes) {
        if (node.owner != view) continue;
        const Box box = nodeBox(node);
        if (Contains(box, p)) {
            inside = node.id;
            ++containing;
        }
        const Pt tl{box.l, box.t}, tr{box.r, box.t}, br{box.r, box.b}, bl{box.l, box.b};
        const Pt samples[] = {tl, tr, br, bl, Along(tl, tr, 0.5), Along(tr, br, 0.5), Along(br, bl, 0.5), Along(bl, tl, 0.5)};
        for (Pt sample : samples) {
            const Pt d = Difference(p, sample);
            const double candidate = d.x * d.x + d.y * d.y;
            if (!nearest || candidate < distance) distance = candidate, nearest = node.id;
        }
    }
    return containing == 1 ? inside : nearest;
}

bool LazyConnect(Graph& g, uint32_t from, uint32_t to, std::string* why)
{
    auto refuse = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    if (from == to) return refuse("cannot connect a node to itself");
    const Node* source = g.Find(from);
    const Node* target = g.Find(to);
    if (!source || !target) return refuse("no such node");

    enum class Rule { SameName, SameType, Fits, Replace };
    const auto outputs = OutputsOf(g, *source);
    for (Rule rule : {Rule::SameName, Rule::SameType, Rule::Fits, Rule::Replace})
        for (int output = 0; output < (int)outputs.size(); ++output) {
            const Type outType = OutputType(g, *source, output);
            for (int k = 0; k < (int)target->inputs.size(); ++k) {
                if (!InputVisible(g, *target, k)) continue;
                const InputSlot& input = target->inputs[k];
                if (rule != Rule::Replace && (input.link.from || HasAdapter(input))) continue;
                if (input.link.from == from && input.link.output == output) continue;
                switch (rule) {
                case Rule::SameName:
                    if (outputs[output].name != input.name) continue;
                    break;
                case Rule::SameType:
                case Rule::Replace: {
                    Type inType = MathInputType(g, *target, k);
                    if (inType == Type::Any) inType = DeclaredInputType(g, *target, input.name);
                    if (outType != inType) continue;
                    break;
                }
                case Rule::Fits:
                    if (!WireTypeFits(g, outType, *target, {to, input.name})) continue;
                    break;
                }
                if (Connect(g, from, output, to, input.name, nullptr)) return true;
                // Connect may have moved the nodes vector: look them up again
                source = g.Find(from), target = g.Find(to);
            }
        }
    return refuse("no connectable sockets");
}

bool CanConnect(const Graph& g, uint32_t from, int output, uint32_t to, const std::string& input)
{
    Graph trial = g;
    return Connect(trial, from, output, to, input, nullptr);
}

std::vector<const NodeDef*> NodeMenuDefs(const char* category, bool inExpression, bool nested)
{
    std::vector<const NodeDef*> direct;
    std::vector<std::vector<const NodeDef*>> submenus;
    // a category the menu does not show (Hidden: the group's input) has nothing to add
    if (std::none_of(std::begin(kNodeMenuCategories), std::end(kNodeMenuCategories),
                     [&](const char* c) { return std::string_view(c) == category; }))
        return direct;
    for (const NodeDef& def : AllDefs()) {
        if (def.category != category || MacroKindOfNode(def.name)) continue;
        if (inExpression && def.category != "Math" && def.category != "Input" && def.menu != "Read" &&
            def.name != "random" && def.name != "combine_xyz" && def.name != "separate_xyz")
            continue;
        if (nested && def.name == "output") continue;
        if (def.menu.empty()) {
            direct.push_back(&def);
        } else {
            auto sub = std::find_if(submenus.begin(), submenus.end(),
                                    [&](const auto& group) { return group.front()->menu == def.menu; });
            if (sub == submenus.end()) submenus.push_back({&def});
            else sub->push_back(&def);
        }
    }
    for (const auto& group : submenus) direct.insert(direct.end(), group.begin(), group.end());
    return direct;
}

std::string MacroOwnName(const Graph& g, MacroKind kind, int k)
{
    const MacroDef& def = MacroDefFor(kind);
    if (k < 0 || k >= def.count) return "";
    const std::string& name = MacroSettings(g, kind)[k].name;
    return name == std::string(def.label) + " " + std::to_string(k + 1) ? "" : name;
}

std::vector<LinkSearchItem> LinkSearchItems(const Graph& g, uint32_t from, bool fromIsOutput, int socket,
                                            bool inExpression, bool nested, int axis)
{
    const Node* origin = g.Find(from);
    if (!origin || socket < 0) return {};
    const int count = static_cast<int>(fromIsOutput ? OutputsOf(g, *origin).size() : origin->inputs.size());
    if (socket >= count) return {};
    const Type originType =
        fromIsOutput ? OutputType(g, *origin, socket) : DeclaredInputType(g, *origin, origin->inputs[socket].name);
    const Type originMath = fromIsOutput ? Type::Any : MathInputType(g, *origin, socket);

    std::vector<LinkSearchItem> items;
    constexpr auto separator = " ▸ ";
    // Build each menu node in a scratch graph so its sockets match a newly added node.
    Graph scratch;
    scratch.groups = g.groups;
    auto add = [&](const NodeDef& def) {
        if (def.name == "output" && g.OutputNode()) return;
        scratch.nodes.clear();
        const uint32_t id = AddNode(scratch, def.name, 0, 0);
        const Node* node = scratch.Find(id);
        if (!node) return;
        if (fromIsOutput) {
            for (int i = 0; i < static_cast<int>(node->inputs.size()); ++i) {
                if (!InputVisible(scratch, *node, i)) continue;
                const int k = def.Input(node->inputs[i].name);
                const Type declared = k < 0 ? Type::Any : def.inputs[k].type;
                if (WireTypesFit(originType, declared, MathInputType(scratch, *node, i), -1)) {
                    const std::string label = k < 0 ? SocketLabel(node->inputs[i].name) : InputLabel(def.inputs[k]);
                    items.push_back({def.name, def.label + separator + label, i});
                }
            }
        } else {
            const auto outputs = OutputsOf(scratch, *node);
            for (int i = 0; i < static_cast<int>(outputs.size()); ++i)
                if (WireTypesFit(OutputType(scratch, *node, i), originType, originMath, axis))
                    items.push_back({def.name, def.label + separator + SocketLabel(outputs[i].name), i});
        }
    };

    for (const char* category : kNodeMenuCategories) {
        const std::string_view cat(category);
        if (!fromIsOutput && cat == "Input")
            for (MacroKind kind : kMacroKinds) {
                const MacroDef& def = MacroDefFor(kind);
                if (!WireTypesFit(def.type, originType, originMath, axis)) continue;
                for (int k = 0; k < def.count; ++k) {
                    const std::string title = MacroTitle(kind, k + 1, MacroOwnName(g, kind, k));
                    items.push_back({def.nodeType, def.label + (separator + title), 0, k});
                }
            }
        for (const NodeDef* def : NodeMenuDefs(category, inExpression, nested || inExpression)) add(*def);
        if (cat == "Group" && !inExpression)
            for (const UserGroup& group : g.groups) add(group.def);
    }
    items.push_back({"", "Reroute"});
    return items;
}

}  // namespace dx5
