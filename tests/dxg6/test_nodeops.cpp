// Plan F2 Tasks 2-4: wire legs per view, cutting, reroutes; inserting on a wire, keeping links on delete, lazy connect;
// the node menu and link drag search (design 09 "線の操作"). From tests/dxg5/test_nodeops.cpp on the new core.
#include <cstdio>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}

LegLayout Layout(const Graph& g, uint32_t view = 0)
{
    LegLayout at{[&g](uint32_t id, int output) {
                     const Node& n = *g.Find(id);
                     return Pt{n.x + 200, n.y + 30 + 20 * output};
                 },
                 [&g](const WireRef& wire) {
                     const Node& n = *g.Find(wire.to);
                     const auto k = n.In(wire.input) - n.inputs.data();
                     return Pt{n.x, n.y + 30 + 20 * (k + (wire.axis < 0 ? 0 : wire.axis))};
                 },
                 40};
    at.view = view;
    return at;
}

std::vector<Pt> Stroke(double x) { return {{x, -150}, {x, 200}}; }

// a grid feeding two scales
struct Branch {
    Graph g;
    uint32_t a = AddNode(g, "grid", 0, 0);
    uint32_t b = AddNode(g, "scale", 560, -100);
    uint32_t c = AddNode(g, "scale", 560, 100);

    Branch()
    {
        CHECK(Connect(g, a, 0, b, "geometry", nullptr));
        CHECK(Connect(g, a, 0, c, "geometry", nullptr));
    }

    Link& Wire(uint32_t to) { return g.Find(to)->In("geometry")->link; }

    uint32_t Share()
    {
        const uint32_t r = NewViewId(g);
        g.reroutes.push_back({r, 320, 30, a, 0, 0});
        Wire(b).via = Wire(c).via = r;
        return r;
    }

    uint32_t Extend(uint32_t parent, uint32_t to, Pt at)
    {
        const uint32_t r = NewViewId(g);
        g.reroutes.push_back({r, at.x, at.y, 0, 0, parent});
        Wire(to).via = r;
        return r;
    }

    std::vector<WireLeg> Legs() const { return BuildLegs(g, Layout(g)); }
};

// grid |> map(rotate |> move), with a body Expression `e` wired into the inner move's position
struct Inside {
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)) |> move(position: vec(0, 0, 0)));");
    uint32_t map = TypeId(g, "map"), rotate = TypeId(g, "rotate"), move = TypeId(g, "move");
    uint32_t e = 0;

    Inside()
    {
        e = AddNodeAt(g, "expr", -300, 0);
        std::string why;
        CHECK(SetFormula(g, e, "e = vec(1, 2, 3)", &why));
    }
};

}  // namespace

// ---- Task 2: legs, cutting, reroutes ----

TEST(cut_direct_wire)
{
    Branch f;
    const auto legs = f.Legs();
    CHECK(legs.size() == 2);
    CHECK(CutWires(f.g, legs, {{380, -60}, {380, 0}}) == 1);
    CHECK(!f.Wire(f.b).from && f.Wire(f.c).from == f.a);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", 0, 0);
    const uint32_t dst = AddNode(g, "move", 560, 0);
    CHECK(Connect(g, src, 0, dst, "position.x", nullptr));
    CHECK(Connect(g, src, 1, dst, "position.y", nullptr));
    const auto parts = BuildLegs(g, Layout(g));
    CHECK(parts.size() == 2);
    if (parts.size() != 2) return;
    CHECK(parts[0].wire.input == "position" && parts[0].wire.axis == 0 && parts[1].wire.axis == 1);
    const Pt middle = parts[0].points[12];
    CHECK(CutWires(g, parts, {{middle.x, middle.y - 1}, {middle.x, middle.y + 1}}) == 1);
    const InputSlot& in = *g.Find(dst)->In("position");
    CHECK(!in.part[0].from && in.part[1].from == src);
}

TEST(cut_after_reroute_cuts_one)
{
    Branch f;
    const uint32_t r = f.Share();
    CHECK(f.Legs().size() == 3);
    CHECK(CutWires(f.g, f.Legs(), {{440, -40}, {440, 0}}) == 1);
    CHECK(!f.Wire(f.b).from && f.Wire(f.c).via == r && f.g.FindReroute(r));
}

TEST(cut_before_reroute_cuts_all)
{
    Branch f;
    const uint32_t r = f.Share();
    CHECK(CutWires(f.g, f.Legs(), {{260, 0}, {260, 60}}) == 2);
    CHECK(!f.Wire(f.b).from && !f.Wire(f.c).from && !f.g.FindReroute(r));
}

TEST(cut_middle_leg_cuts_all_through_it)
{
    Branch f;
    const uint32_t r1 = f.Share();
    const uint32_t r2 = f.Extend(r1, f.b, {440, -70});
    CHECK(CutWires(f.g, f.Legs(), {{380, -40}, {380, 0}}) == 1);
    CHECK(!f.Wire(f.b).from && f.Wire(f.c).via == r1);
    CHECK(f.g.FindReroute(r1) && !f.g.FindReroute(r2));
}

TEST(cut_needs_crossing_not_distance)
{
    Branch f;
    CHECK(MoveNode(f.g, f.b, 560, 0));
    CHECK(CutWires(f.g, f.Legs(), {{240, 29}, {340, 29}}) == 0);
    CHECK(f.Wire(f.b).from == f.a);
    const auto controls = WireControls({10, 20}, {50, 60}, 40);
    CHECK(controls[1].x == 50 && controls[1].y == 20 && controls[2].x == 10 && controls[2].y == 60);
    const auto curve = WireCurve({560, 40}, {200, 70}, 40);
    CHECK(curve.size() == 25);
    CHECK(curve.front().x == 560 && curve.front().y == 40 && curve.back().x == 200 && curve.back().y == 70);
    Pt at;
    CHECK(SegmentsCross({0, 0}, {8, 0}, {4, -2}, {4, 2}, &at));
    CHECK(at.x == 4 && at.y == 0);
    const Box box{0, 0, 10, 10};
    CHECK(SegmentHitsBox({-2, 5}, {12, 5}, box));
    CHECK(SegmentHitsBox({1, 1}, {2, 2}, box));
    CHECK(!SegmentHitsBox({-2, 1}, {1, -2}, box));
}

TEST(add_reroute_bundles_same_source)
{
    Branch f;
    const auto ids = AddReroutes(f.g, f.Legs(), Stroke(380), {});
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    const Reroute* r = f.g.FindReroute(ids[0]);
    CHECK(r && r->fromNode == f.a && r->fromOutput == 0);
    if (!r) return;
    CHECK_NEAR(r->x, 380, 1e-9);
    CHECK_NEAR(r->y, 30, 1e-9);
    CHECK(f.Wire(f.b).via == ids[0] && f.Wire(f.c).via == ids[0]);

    const uint32_t downstream = f.Extend(ids[0], f.c, {500, 70});
    const auto nested = AddReroutes(f.g, f.Legs(), Stroke(440), {});
    CHECK(nested.size() == 1);
    if (nested.size() != 1) return;
    CHECK(f.g.FindReroute(nested[0])->fromReroute == ids[0]);
    CHECK(f.Wire(f.b).via == nested[0] && f.Wire(f.c).via == downstream);
    CHECK(f.g.FindReroute(downstream)->fromReroute == nested[0]);
}

TEST(add_reroute_splits_by_source)
{
    Branch f;
    const uint32_t d = AddNode(f.g, "grid", 0, 140);
    CHECK(Connect(f.g, d, 0, f.c, "geometry", nullptr));
    const auto ids = AddReroutes(f.g, f.Legs(), Stroke(380), {});
    CHECK(ids.size() == 2);
    CHECK(f.Wire(f.b).via != f.Wire(f.c).via);
    const auto* b = f.g.FindReroute(f.Wire(f.b).via);
    const auto* c = f.g.FindReroute(f.Wire(f.c).via);
    CHECK(b && b->fromNode == f.a && c && c->fromNode == d);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", 0, 0);
    const uint32_t dst = AddNode(g, "move", 560, 0);
    CHECK(Connect(g, src, 0, dst, "position.x", nullptr));
    CHECK(Connect(g, src, 1, dst, "position.y", nullptr));
    const auto outputs = AddReroutes(g, BuildLegs(g, Layout(g)), Stroke(380), {});
    CHECK(outputs.size() == 2);
    const InputSlot& in = *g.Find(dst)->In("position");
    const auto* x = g.FindReroute(in.part[0].via);
    const auto* y = g.FindReroute(in.part[1].via);
    CHECK(x && x->fromNode == src && x->fromOutput == 0);
    CHECK(y && y->fromNode == src && y->fromOutput == 1);
}

TEST(add_reroute_first_crossing_only)
{
    Branch f;
    CHECK(Disconnect(f.g, f.c, "geometry"));
    const auto legs = f.Legs();
    const std::vector<Pt> path = {{460, -100}, {460, 80}, {280, 80}, {280, -100}};
    std::vector<Pt> longPath(256, path.front());
    longPath.push_back(path[1]);
    CHECK(PathCrossings(legs, longPath).empty());
    CHECK(PathCrossings(legs, path).size() == 1);
    const auto ids = AddReroutes(f.g, legs, path, {});
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    const Reroute* r = f.g.FindReroute(ids[0]);
    CHECK(r && f.Wire(f.b).via == r->id);
    if (r) CHECK_NEAR(r->x, 460, 1e-9);
}

TEST(add_reroute_inside_frame)
{
    Branch f;
    Frame parent, child;
    parent.id = NewViewId(f.g);
    child.id = NewViewId(f.g);
    child.parent = parent.id;
    parent.nodes = {f.b};
    child.nodes = {f.c};
    f.g.frames = {parent, child};
    const auto ids = AddReroutes(f.g, f.Legs(), Stroke(380), [&](const Frame& frame) {
        return frame.id == child.id ? Box{350, 20, 410, 40} : Box{300, -100, 500, 150};
    });
    CHECK(ids.size() == 1);
    if (ids.size() == 1) CHECK(FrameOfReroute(f.g, ids[0]) == child.id);
}

TEST(remove_middle_reroute_keeps_chain)
{
    Branch f;
    const uint32_t r1 = f.Share();
    const uint32_t r2 = f.Extend(r1, f.b, {440, -70});
    const uint32_t r3 = f.Extend(r2, f.b, {500, -70});
    CHECK(MoveReroute(f.g, r2, 450, -80));
    const Reroute* moved = f.g.FindReroute(r2);
    CHECK(moved && moved->x == 450 && moved->y == -80);
    CHECK(RemoveReroute(f.g, r2));
    const Reroute* leaf = f.g.FindReroute(r3);
    CHECK(leaf && leaf->fromReroute == r1 && f.Wire(f.b).via == r3);
    CHECK(RemoveReroute(f.g, r1));
    leaf = f.g.FindReroute(r3);
    CHECK(leaf && !leaf->fromReroute && leaf->fromNode == f.a);
    CHECK(f.Wire(f.b).from == f.a && f.Wire(f.b).via == r3);
    CHECK(f.Wire(f.c).from == f.a && !f.Wire(f.c).via);
    CHECK(!MoveReroute(f.g, r1, 0, 0) && !RemoveReroute(f.g, r1));
}

TEST(connect_via_reroute)
{
    Branch f;
    const uint32_t r = f.Share();
    const uint32_t tail = f.Extend(r, f.b, {440, -70});
    CHECK(Disconnect(f.g, f.c, "geometry"));
    const uint32_t third = AddNode(f.g, "scale", 560, 100);
    CHECK(ConnectVia(f.g, tail, third, "geometry", nullptr));
    const Link& wire = f.g.Find(third)->In("geometry")->link;
    CHECK(wire.from == f.a && wire.output == 0 && wire.via == tail);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", 0, 0);
    const uint32_t dst = AddNode(g, "move", 560, 0);
    CHECK(Connect(g, src, 1, dst, "position.x", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 1, 0});
    g.Find(dst)->In("position")->part[0].via = via;
    Frame frame;
    frame.id = NewViewId(g);
    frame.reroutes = {via};
    g.frames.push_back(frame);
    CHECK(ConnectVia(g, via, dst, "position.x", nullptr));
    const Link& part = g.Find(dst)->In("position")->part[0];
    CHECK(part.from == src && part.output == 1 && part.via == via);
    CHECK(g.FindReroute(via) && FrameOfReroute(g, via) == frame.id);
    std::string why;
    CHECK(!ConnectVia(g, via, dst, "missing", &why));
    CHECK(!why.empty() && g.Find(dst)->In("position")->part[0].via == via);
}

TEST(connect_via_reroute_links_whole_vector)
{
    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", 0, 0);
    const uint32_t dst = AddNode(g, "move", 560, 0);
    CHECK(Connect(g, src, 1, dst, "position.x", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 1, 0});
    InputLink(g, dst, "position.x")->via = via;

    CHECK(ConnectVia(g, via, dst, "position", nullptr));
    const InputSlot& position = *g.Find(dst)->In("position");
    CHECK(position.link.from == src && position.link.output == 1 && position.link.via == via);
    CHECK(!HasAdapter(position));
    CHECK(g.FindReroute(via));
}

TEST(connect_via_reroute_component)
{
    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", 0, 0);
    const uint32_t dst = AddNode(g, "move", 560, 0);
    CHECK(Connect(g, src, 1, dst, "position.y", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 2, 0});

    CHECK(InputLink(g, dst, "position.x") == &g.Find(dst)->In("position")->part[0]);
    CHECK(ConnectVia(g, via, dst, "position.x", nullptr));
    const InputSlot& position = *g.Find(dst)->In("position");
    CHECK(!position.link.from);
    CHECK(position.part[0].from == src && position.part[0].output == 2 && position.part[0].via == via);
    CHECK(position.part[1].from == src && position.part[1].output == 1 && !position.part[1].via);
    CHECK(ConnectVia(g, via, dst, "position.z", nullptr));
    CHECK(position.part[2].from == src && position.part[2].output == 2 && position.part[2].via == via);
}

TEST(legs_stay_in_their_view)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    auto hasWire = [](const std::vector<WireLeg>& legs, uint32_t to, const std::string& input) {
        for (const WireLeg& leg : legs)
            if (!leg.endReroute && leg.wire.to == to && leg.wire.input == input) return true;
        return false;
    };
    const auto body = BuildLegs(f.g, Layout(f.g));
    const auto inside = BuildLegs(f.g, Layout(f.g, f.map));
    CHECK(!hasWire(body, f.move, "position") && !hasWire(inside, f.move, "position"));
    CHECK(hasWire(inside, f.move, "geometry") && !hasWire(body, f.move, "geometry"));
    CHECK(hasWire(body, f.map, "geometry") && !hasWire(inside, f.map, "geometry"));
}

TEST(connect_via_refuses_across_views)
{
    Inside f;
    std::string why;
    const uint32_t open = AddLooseReroute(f.g, {-100, 0}, Link{f.e, 0});
    CHECK(open != 0);
    const std::string before = Serialize(f.g);
    CHECK(!ConnectVia(f.g, open, f.move, "position", &why) && !why.empty());
    CHECK(Serialize(f.g) == before);
    const uint32_t waiting = AddLooseReroute(f.g, {-50, 0}, Link{}, f.move, "position");
    CHECK(waiting != 0);
    const std::string before2 = Serialize(f.g);
    why.clear();
    CHECK(!ConnectRerouteEnd(f.g, waiting, Link{f.e, 0}, &why) && !why.empty());
    CHECK(Serialize(f.g) == before2);
}

TEST(tidy_drops_via_across_views)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    const uint32_t r = NewViewId(f.g);
    f.g.reroutes.push_back({r, 0, 0, f.e, 0, 0});
    f.g.Find(f.move)->In("position")->link.via = r;
    CHECK(TidyViewParts(f.g));
    CHECK(f.g.Find(f.move)->In("position")->link.via == 0 && f.g.Find(f.move)->In("position")->link.from == f.e);
    CHECK(!f.g.FindReroute(r));
}
