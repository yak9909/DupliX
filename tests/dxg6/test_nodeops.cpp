// Plan F2 Tasks 2-4: wire legs per view, cutting, reroutes; inserting on a wire, keeping links on delete, lazy connect;
// the node menu and link drag search (design 09 "線の操作"). From tests/dxg5/test_nodeops.cpp on the new core.
#include <algorithm>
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

TEST(across_legs_in_both_views)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    auto count = [](const std::vector<WireLeg>& legs, uint32_t to, const std::string& input, bool across) {
        int k = 0;
        for (const WireLeg& leg : legs)
            if (!leg.endReroute && leg.wire.to == to && leg.wire.input == input && leg.across == across) k++;
        return k;
    };
    const auto body = BuildLegs(f.g, Layout(f.g));
    const auto inside = BuildLegs(f.g, Layout(f.g, f.map));
    CHECK(count(body, f.move, "position", true) == 1 && count(inside, f.move, "position", true) == 1);
    CHECK(count(body, f.move, "position", false) == 0 && count(inside, f.move, "position", false) == 0);
    CHECK(count(inside, f.move, "geometry", false) == 1 && count(body, f.move, "geometry", false) == 0);
    CHECK(count(body, f.map, "geometry", false) == 1 && count(inside, f.map, "geometry", false) == 0);
}

TEST(across_legs_nested)
{
    Graph g = Read("grid(count_x: 2) |> map(iterate(move(position: vec(0, 0, 0)), count: 2));");
    const uint32_t map = TypeId(g, "map"), iterate = TypeId(g, "iterate"), move = TypeId(g, "move");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "e = vec(1, 2, 3)", &why) && Connect(g, e, 0, move, "position", &why));
    auto across = [&](uint32_t view) {
        int k = 0;
        for (const WireLeg& leg : BuildLegs(g, Layout(g, view))) k += leg.across && leg.wire.to == move;
        return k;
    };
    CHECK(across(0) == 1 && across(map) == 1 && across(iterate) == 1);
}

TEST(across_legs_take_no_reroute)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    f.g.Find(f.e)->x = -600, f.g.Find(f.e)->y = 0;
    f.g.Find(f.move)->x = 600, f.g.Find(f.move)->y = 0;
    const auto legs = BuildLegs(f.g, Layout(f.g, f.map));
    std::vector<WireLeg> across;
    for (const WireLeg& leg : legs)
        if (leg.across) across.push_back(leg);
    CHECK(across.size() == 1);
    CHECK(AddReroutes(f.g, across, Stroke(0), {}).empty() && f.g.reroutes.empty());
    WireRef hit;
    CHECK(!WireUnderNode(f.g, across, f.rotate, {-50, -200, 50, 200}, &hit));
}

TEST(across_legs_cut)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    f.g.Find(f.e)->x = -600, f.g.Find(f.e)->y = 0;
    f.g.Find(f.move)->x = 600, f.g.Find(f.move)->y = 0;
    std::vector<WireLeg> across;
    for (const WireLeg& leg : BuildLegs(f.g, Layout(f.g, f.map)))
        if (leg.across) across.push_back(leg);
    CHECK(CutWires(f.g, across, Stroke(0)) == 1);
    CHECK(!f.g.Find(f.move)->In("position")->link.from);
}

TEST(dissolve_inside_map_reconnects_across)
{
    Inside f;
    const uint32_t math = AddNodeAt(f.g, "math_add", 0, 0, f.map);
    std::string why;
    CHECK(SetFormula(f.g, f.e, "e = 3", &why));
    CHECK(Connect(f.g, f.e, 0, math, "a", &why) && Connect(f.g, math, 0, f.move, "position.x", &why));
    CHECK(DeleteKeepingLinks(f.g, {math}));
    CHECK(f.g.Find(f.move)->In("position")->part[0].from == f.e);
    int across = 0;
    for (const WireLeg& leg : BuildLegs(f.g, Layout(f.g, f.map))) across += leg.across && leg.wire.to == f.move;
    CHECK(across == 1);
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

// ---- Task 3: insert on a wire, auto-offset, delete and detach keeping links, lazy connect ----

namespace {

const OffsetLayout kOffsetLayout{[](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 100}; }};

uint32_t Attr(Graph& g, const std::string& name, double x, double y)
{
    const uint32_t id = AddNode(g, "attr", x, y);
    g.Find(id)->text = name;
    return id;
}

// grid |> map(rotate |> scale |> move): the inner three
struct Three {
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)) |> scale(scale: vec(50, 50, 50)) "
                   "|> move(position: vec(1, 0, 0)));");
    uint32_t map = TypeId(g, "map"), rotate = TypeId(g, "rotate"), scale = TypeId(g, "scale"), move = TypeId(g, "move");
};

}  // namespace

TEST(main_socket_priority)
{
    Graph g;
    const uint32_t pos = AddNode(g, "move", 0, 0);
    const uint32_t math = AddNode(g, "math", 0, 0);
    const uint32_t out = AddNode(g, "output", 0, 0);
    for (const uint32_t id : {pos, math}) {
        const Node& n = *g.Find(id);
        const int input = MainInput(g, n), output = MainOutput(g, n);
        const auto outputs = OutputsOf(g, n);
        CHECK(input >= 0 && input < (int)n.inputs.size());
        CHECK(output >= 0 && output < (int)outputs.size());
        if (input >= 0 && input < (int)n.inputs.size()) CHECK(n.inputs[input].name == (id == pos ? "geometry" : "a"));
        if (output >= 0 && output < (int)outputs.size()) CHECK(outputs[output].name == (id == pos ? "geometry" : "value"));
    }
    CHECK(MainOutput(g, *g.Find(out)) == -1);
    CHECK(!CanInsertOnWire(g, out, true));
}

TEST(insert_on_geometry_wire)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", 0, 0);
    const uint32_t scale = AddNode(g, "scale", 220, 0);
    const uint32_t out = AddNode(g, "output", 440, 0);
    CHECK(Connect(g, grid, 0, out, "geometry", nullptr));
    CHECK(CanInsertOnWire(g, scale, false));
    CHECK(InsertOnWire(g, scale, {out, "geometry"}, nullptr));
    CHECK(g.Find(scale)->In("geometry")->link.from == grid);
    CHECK(g.Find(out)->In("geometry")->link.from == scale);
}

TEST(insert_refuses_wired_old_node)
{
    Graph g;
    const uint32_t math = AddNode(g, "math", 0, 0);
    const uint32_t grid = AddNode(g, "grid", 440, 0);
    CHECK(Connect(g, math, 0, grid, "count_x", nullptr));
    CHECK(!CanInsertOnWire(g, math, false));
    CHECK(!CanInsertOnWire(g, grid, false));
    CHECK(CanInsertOnWire(g, math, true));
    CHECK(CanInsertOnWire(g, grid, true));
}

TEST(insert_output_does_not_fit)
{
    Graph g;
    const uint32_t math = AddNode(g, "math", 0, 0);
    const uint32_t pos = AddNode(g, "move", 220, 0);
    const uint32_t scale = AddNode(g, "scale", 440, 0);
    CHECK(Connect(g, math, 0, scale, "scale", nullptr));
    CHECK(InsertOnWire(g, pos, {scale, "scale"}, nullptr));
    CHECK(!g.Find(pos)->In("geometry")->link.from);
    CHECK(!g.Find(scale)->In("scale")->link.from);
}

TEST(insert_on_wire_inside_map)
{
    Inside f;
    const uint32_t scale = AddNodeAt(f.g, "scale", 0, 0, f.map);
    CHECK(scale && f.g.Find(scale)->owner == f.map);
    CHECK(InsertOnWire(f.g, scale, {f.move, "geometry"}, nullptr));
    CHECK(f.g.Find(scale)->In("geometry")->link.from == f.rotate);
    CHECK(f.g.Find(f.move)->In("geometry")->link.from == scale);
}

TEST(wire_under_node_picks_nearest)
{
    Branch f;
    const uint32_t inserted = AddNode(f.g, "move", 220, 0);
    const uint32_t reroute = f.Share();
    CHECK(Connect(f.g, f.a, 0, inserted, "geometry", nullptr));
    const uint32_t out = AddNode(f.g, "output", 560, 0);
    CHECK(Connect(f.g, inserted, 0, out, "geometry", nullptr));
    const std::vector<WireLeg> legs{{0, {f.c, "geometry"}, {{210, 70}, {460, 70}}},
                                    {0, {f.b, "geometry"}, {{210, 20}, {460, 20}}},
                                    {0, {inserted, "geometry"}, {{210, 1}, {460, 1}}},
                                    {0, {out, "geometry"}, {{210, 2}, {460, 2}}},
                                    {reroute, {}, {{210, 0}, {460, 0}}}};
    WireRef hit;
    CHECK(WireUnderNode(f.g, legs, inserted, {220, 0, 420, 100}, &hit));
    CHECK(hit.to == f.b && hit.input == "geometry" && hit.axis == -1);
}

TEST(insert_keeps_upstream_reroutes)
{
    Branch f;
    const uint32_t r = f.Share();
    const uint32_t tail = f.Extend(r, f.b, {440, -70});
    CHECK(Disconnect(f.g, f.c, "geometry"));
    const uint32_t inserted = AddNode(f.g, "move", 220, 0);
    CHECK(InsertOnWire(f.g, inserted, {f.b, "geometry"}, nullptr));
    const Link& input = f.g.Find(inserted)->In("geometry")->link;
    CHECK(input.from == f.a && input.via == tail);
    CHECK((ViaChain(f.g, input) == std::vector<uint32_t>{tail, r}));
    CHECK(f.Wire(f.b).from == inserted && !f.Wire(f.b).via);
}

TEST(auto_offset_shifts_downstream)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t inserted = AddNode(g, "move", 230, 0);
    const uint32_t b = AddNode(g, "scale", 450, 10);
    const uint32_t out = AddNode(g, "output", 680, 20);
    CHECK(Connect(g, a, 0, inserted, "geometry", nullptr));
    CHECK(Connect(g, inserted, 0, b, "geometry", nullptr));
    CHECK(Connect(g, b, 0, out, "geometry", nullptr));
    AutoOffset(g, inserted, false, kOffsetLayout);
    CHECK(g.Find(a)->x == 0 && g.Find(inserted)->x == 230);
    CHECK(g.Find(b)->x == 480 && g.Find(b)->y == 10);
    CHECK(g.Find(out)->x == 710 && g.Find(out)->y == 20);
}

TEST(auto_offset_left_with_t)
{
    Graph g;
    const uint32_t root = AddNode(g, "grid", -230, 0);
    const uint32_t a = AddNode(g, "scale", 0, 0);
    const uint32_t inserted = AddNode(g, "move", 230, 0);
    const uint32_t b = AddNode(g, "output", 450, 0);
    CHECK(Connect(g, root, 0, a, "geometry", nullptr));
    CHECK(Connect(g, a, 0, inserted, "geometry", nullptr));
    CHECK(Connect(g, inserted, 0, b, "geometry", nullptr));
    AutoOffset(g, inserted, true, kOffsetLayout);
    CHECK(g.Find(root)->x == -260 && g.Find(a)->x == -30);
    CHECK(g.Find(inserted)->x == 230 && g.Find(b)->x == 450);
}

TEST(auto_offset_no_shift_when_room)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t inserted = AddNode(g, "move", 240, 0);
    const uint32_t b = AddNode(g, "output", 480, 0);
    CHECK(Connect(g, a, 0, inserted, "geometry", nullptr));
    CHECK(Connect(g, inserted, 0, b, "geometry", nullptr));
    const std::string before = Serialize(g);
    AutoOffset(g, inserted, false, kOffsetLayout);
    AutoOffset(g, inserted, true, kOffsetLayout);
    CHECK(Serialize(g) == before);
}

TEST(auto_offset_stays_in_view)
{
    Three t;
    const uint32_t e = AddNodeAt(t.g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(t.g, e, "e = vec(0, 0, 45)", &why));
    CHECK(Connect(t.g, e, 0, t.rotate, "rotation", &why));
    t.g.Find(t.rotate)->x = 0, t.g.Find(t.scale)->x = 230, t.g.Find(t.move)->x = 450;
    AutoOffset(t.g, t.scale, true, kOffsetLayout);
    CHECK(t.g.Find(t.rotate)->x == -30);
    CHECK(t.g.Find(e)->x == -300);  // the body's Expression is not in the map's view
}

TEST(insert_scalar_on_whole_vector_wire)
{
    Graph g;
    const uint32_t source = AddNode(g, "int_macro", 0, 0);
    const uint32_t math = AddNode(g, "math", 220, 0);
    const uint32_t pos = AddNode(g, "move", 440, 0);
    CHECK(Connect(g, source, 0, pos, "position", nullptr));
    CHECK(InsertOnWire(g, math, {pos, "position"}, nullptr));
    CHECK(g.Find(math)->In("a")->link.from == source);
    const InputSlot& position = *g.Find(pos)->In("position");
    CHECK(position.link.from == math && position.link.output == 0);
    CHECK(!HasAdapter(position));
}

TEST(insert_component_rechecks_field_at_target)
{
    Graph g;
    const uint32_t source = Attr(g, "index", 0, 0);
    const uint32_t math = AddNode(g, "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", 440, 0);
    CHECK(Connect(g, math, 0, grid, "count_x", nullptr));
    // This existing wire through Math makes inserting it into the field wire invalid.
    const uint32_t scale = AddNode(g, "scale", 440, 120);
    CHECK(Connect(g, source, 0, scale, "scale.x", nullptr));
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!InsertOnWire(g, math, {scale, "scale", 0}, &why));
    CHECK(why.find("count_x cannot vary per element") != std::string::npos);
    CHECK(Serialize(g) == before);
}

TEST(insert_rolls_back_when_second_connect_refuses)
{
    Graph g;
    const uint32_t count = AddNode(g, "int_macro", 0, 0);
    const uint32_t index = Attr(g, "index", 0, 110);
    const uint32_t math = AddNode(g, "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", 440, 0);
    CHECK(Connect(g, count, 0, grid, "count_x", nullptr));
    CHECK(Connect(g, index, 0, math, "b", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 220, 40, count, 0, 0});
    InputLink(g, grid, "count_x")->via = via;
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!InsertOnWire(g, math, {grid, "count_x"}, &why));
    CHECK(why == "count_x cannot vary per element");
    CHECK(Serialize(g) == before);
}

TEST(dissolve_geometry_chain)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", 0, 0);
    const uint32_t scale = AddNode(g, "scale", 220, 0);
    const uint32_t out = AddNode(g, "output", 440, 0);
    CHECK(Connect(g, grid, 0, scale, "geometry", nullptr));
    CHECK(Connect(g, scale, 0, out, "geometry", nullptr));
    CHECK(DeleteKeepingLinks(g, {scale}));
    CHECK(!g.Find(scale));
    const Link& wire = g.Find(out)->In("geometry")->link;
    CHECK(wire.from == grid && wire.output == 0 && wire.via == 0);
    CHECK(!DeleteKeepingLinks(g, {scale}));
}

TEST(dissolve_value_node)
{
    Graph g;
    const uint32_t m3 = AddNode(g, "macro", 0, 0);
    g.Find(m3)->setting = 3;
    const uint32_t other = AddNode(g, "macro", 0, 100);
    const uint32_t math = AddNode(g, "math", 220, 0);
    const uint32_t scale = AddNode(g, "scale", 440, 0);
    CHECK(Connect(g, m3, 0, math, "a", nullptr));
    CHECK(Connect(g, other, 0, math, "b", nullptr));
    CHECK(Connect(g, math, 0, scale, "scale", nullptr));
    CHECK(DeleteKeepingLinks(g, {math}));
    CHECK(!g.Find(math));
    const InputSlot& input = *g.Find(scale)->In("scale");
    CHECK(input.link.from == m3 && input.link.output == 0);
    CHECK(!HasAdapter(input));
}

TEST(dissolve_consecutive)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t c = AddNode(g, "move", 440, 0);
    const uint32_t b = AddNode(g, "scale", 220, 0);
    const uint32_t d = AddNode(g, "output", 660, 0);
    CHECK(Connect(g, a, 0, b, "geometry", nullptr));
    CHECK(Connect(g, b, 0, c, "geometry", nullptr));
    CHECK(Connect(g, c, 0, d, "geometry", nullptr));
    CHECK(DeleteKeepingLinks(g, {c, b, c}));
    CHECK(!g.Find(b) && !g.Find(c));
    CHECK(g.Find(d)->In("geometry")->link.from == a);
}

TEST(dissolve_no_fitting_input)
{
    // Decompose's only input is a transform: nothing to put in Scale's vector, which keeps its value
    Graph g;
    const uint32_t affine = AddNode(g, "affine", 0, 0);
    const uint32_t decompose = AddNode(g, "decompose", 220, 0);
    const uint32_t scale = AddNode(g, "scale", 440, 0);
    CHECK(SetConst(g, scale, "scale", 25));
    CHECK(Connect(g, affine, 0, decompose, "conv", nullptr));
    CHECK(Connect(g, decompose, 2, scale, "scale", nullptr));
    CHECK(DeleteKeepingLinks(g, {decompose}));
    CHECK(!g.Find(decompose));
    const InputSlot& input = *g.Find(scale)->In("scale");
    CHECK(!input.link.from && input.value.v.x == 25);
}

TEST(dissolve_inside_map)
{
    Three t;
    CHECK(DeleteKeepingLinks(t.g, {t.scale}));
    CHECK(!t.g.Find(t.scale));
    CHECK(t.g.Find(t.move)->In("geometry")->link.from == t.rotate);
}

TEST(detach_geometry_chain)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t b = AddNode(g, "scale", 220, 0);
    const uint32_t c = AddNode(g, "output", 440, 0);
    CHECK(Connect(g, a, 0, b, "geometry", nullptr));
    CHECK(Connect(g, b, 0, c, "geometry", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 350, 40, b, 0, 0});
    InputLink(g, c, "geometry")->via = via;
    CHECK(DetachKeepingLinks(g, {b}));
    CHECK(g.Find(b) && !InputLink(g, b, "geometry")->from);
    CHECK(InputLink(g, c, "geometry")->from == a);
    CHECK(!InputLink(g, c, "geometry")->via && !g.FindReroute(via));
    CHECK(!DetachKeepingLinks(g, {b}));
}

TEST(detach_consecutive_keeps_internal_wire)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t c = AddNode(g, "move", 440, 0);
    const uint32_t b = AddNode(g, "scale", 220, 0);
    const uint32_t d = AddNode(g, "output", 660, 0);
    CHECK(Connect(g, a, 0, b, "geometry", nullptr));
    CHECK(Connect(g, b, 0, c, "geometry", nullptr));
    CHECK(Connect(g, c, 0, d, "geometry", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 350, 40, b, 0, 0});
    InputLink(g, c, "geometry")->via = via;
    CHECK(DetachKeepingLinks(g, {c, b, c}));
    CHECK(g.Find(b) && g.Find(c));
    CHECK(!InputLink(g, b, "geometry")->from);
    CHECK(InputLink(g, c, "geometry")->from == b && InputLink(g, c, "geometry")->via == via);
    CHECK(InputLink(g, d, "geometry")->from == a);
    CHECK(g.FindReroute(via));
}

TEST(detach_no_fitting_input)
{
    Graph g;
    const uint32_t affine = AddNode(g, "affine", 0, 0);
    const uint32_t decompose = AddNode(g, "decompose", 220, 0);
    const uint32_t scale = AddNode(g, "scale", 440, 0);
    CHECK(SetConst(g, scale, "scale", 25));
    CHECK(Connect(g, affine, 0, decompose, "conv", nullptr));
    CHECK(Connect(g, decompose, 2, scale, "scale", nullptr));
    CHECK(DetachKeepingLinks(g, {decompose}));
    CHECK(!InputLink(g, decompose, "conv")->from);
    CHECK(!InputLink(g, scale, "scale")->from && g.Find(scale)->In("scale")->value.v.x == 25);
}

TEST(detach_group_interface_is_protected)
{
    Graph g;
    const uint32_t param = AddNode(g, "param", 0, 0);
    const uint32_t out = AddNode(g, "math", 220, 0);
    CHECK(Connect(g, param, 0, out, "a", nullptr));
    const std::string before = Serialize(g);
    CHECK(!DetachKeepingLinks(g, {param}));
    CHECK(!DeleteKeepingLinks(g, {param}));
    CHECK(Serialize(g) == before);
}

TEST(detach_map_drops_wires_into_inside)
{
    Inside f;
    CHECK(Connect(f.g, f.e, 0, f.move, "position", nullptr));
    const uint32_t grid = TypeId(f.g, "grid"), out = TypeId(f.g, "output");
    CHECK(DetachKeepingLinks(f.g, {f.map}));
    CHECK(!InputLink(f.g, f.map, "geometry")->from);
    CHECK(InputLink(f.g, out, "geometry")->from == grid);
    CHECK(!InputLink(f.g, f.move, "position")->from);                  // from the body: taken off (as the old Each)
    CHECK(InputLink(f.g, f.move, "geometry")->from == f.rotate);        // inside: kept
}

TEST(dissolve_reroute_keeps_wire)
{
    Branch f;
    const uint32_t reroute = f.Share();
    CHECK(DeleteKeepingLinks(f.g, {reroute}));
    CHECK(!f.g.FindReroute(reroute));
    CHECK(f.Wire(f.b).from == f.a && f.Wire(f.b).via == 0);
    CHECK(f.Wire(f.c).from == f.a && f.Wire(f.c).via == 0);
}

TEST(dissolve_frame_and_contents)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", 0, 0);
    const uint32_t scale = AddNode(g, "scale", 220, 120);
    const uint32_t position = AddNode(g, "move", 440, 120);
    const uint32_t out = AddNode(g, "output", 440, 0);
    const uint32_t param = AddNode(g, "param", 0, 240);
    CHECK(Connect(g, grid, 0, scale, "geometry", nullptr));
    CHECK(Connect(g, scale, 0, position, "geometry", nullptr));
    CHECK(Connect(g, grid, 0, out, "geometry", nullptr));
    const uint32_t reroute = NewViewId(g);
    g.reroutes.push_back({reroute, 220, 30, grid, 0, 0});
    const uint32_t tail = NewViewId(g);
    g.reroutes.push_back({tail, 330, 30, 0, 0, reroute});
    InputLink(g, out, "geometry")->via = tail;
    const uint32_t parent = NewViewId(g);
    g.frames.push_back({parent, "Parent", 0, 0, {grid}, {}});
    const uint32_t frame = NewViewId(g);
    g.frames.push_back({frame, "Outer", 0, parent, {}, {reroute}});
    const uint32_t child = NewViewId(g);
    g.frames.push_back({child, "Inner", 0, frame, {scale, param}, {tail}});

    CHECK(DeleteKeepingLinks(g, {frame}));
    CHECK(!g.FindFrame(frame) && !g.FindFrame(child));
    CHECK(!g.Find(scale) && g.Find(param));
    CHECK(!g.FindReroute(reroute) && !g.FindReroute(tail));
    const Frame* remaining = g.FindFrame(parent);
    CHECK(remaining && remaining->reroutes.empty());
    const Link& wire = g.Find(out)->In("geometry")->link;
    CHECK(wire.from == grid && wire.output == 0 && !wire.via);
    CHECK(g.Find(position)->In("geometry")->link.from == grid);
}

TEST(dissolve_vector_part_wire)
{
    Graph g;
    const uint32_t source = AddNode(g, "math", 0, 0);
    const uint32_t math = AddNode(g, "math", 220, 0);
    const uint32_t target = AddNode(g, "move", 440, 0);
    const uint32_t grid = AddNode(g, "grid", 440, 120);
    CHECK(Connect(g, source, 0, math, "a", nullptr));
    CHECK(Connect(g, math, 0, target, "position.x", nullptr));
    CHECK(Connect(g, source, 0, target, "position.y", nullptr));
    CHECK(DeleteKeepingLinks(g, {math}));
    CHECK(!g.Find(math));
    const InputSlot& position = *g.Find(target)->In("position");
    CHECK(!position.link.from && position.part[0].from == source && position.part[1].from == source);

    const uint32_t index = Attr(g, "index", 0, 100);
    const uint32_t reduce = AddNode(g, "reduce", 220, 100);
    CHECK(Connect(g, index, 0, reduce, "value", nullptr));
    CHECK(SetConst(g, grid, "count_x", 9));
    CHECK(Connect(g, reduce, 0, grid, "count_x", nullptr));
    CHECK(DeleteKeepingLinks(g, {reduce}));
    const InputSlot& count = *g.Find(grid)->In("count_x");
    CHECK(!count.link.from);
    CHECK(count.value.i == 9);
}

TEST(lazy_node_inside_one)
{
    Graph g;
    const auto box = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 200}; };
    CHECK(LazyNodeAt(g, {199, 25}, box) == 0);
    const uint32_t inside = AddNode(g, "grid", 0, 0);
    AddNode(g, "grid", 201, 25);
    CHECK(LazyNodeAt(g, {199, 25}, box) == inside);
}

TEST(lazy_node_nearest_edge_point)
{
    Graph g;
    const auto box = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 200}; };
    const uint32_t a = AddNode(g, "grid", 0, 0);
    const uint32_t b = AddNode(g, "grid", 90, -214);
    // B's bottom edge is closer, but A's top midpoint is the closest sampled point.
    CHECK(LazyNodeAt(g, {100, -10}, box) == a);
    CHECK(LazyNodeAt(g, {89, -15}, box) == b);
    g.Find(b)->y = -14;
    CHECK(LazyNodeAt(g, {90, 86}, box) == b);
}

TEST(lazy_node_only_in_view)
{
    Inside f;
    const auto box = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 200}; };
    for (Node& n : f.g.nodes) n.x = 5000, n.y = 5000;
    f.g.Find(f.rotate)->x = 0, f.g.Find(f.rotate)->y = 0;
    const uint32_t body = LazyNodeAt(f.g, {50, 50}, box);
    CHECK(body != f.rotate && f.g.Find(body) && f.g.Find(body)->owner == 0);
    CHECK(LazyNodeAt(f.g, {50, 50}, box, f.map) == f.rotate);
}

TEST(lazy_same_node_does_nothing)
{
    Graph g;
    const uint32_t scale = AddNode(g, "scale", 0, 0);
    const auto before = Serialize(g);
    CHECK(!LazyConnect(g, scale, scale, nullptr));
    CHECK(!CanConnect(g, scale, 0, scale, "geometry"));
    CHECK(Serialize(g) == before);
}

TEST(lazy_rule1_same_name)
{
    Graph g;
    const uint32_t scale = AddNode(g, "scale", 0, 0);
    const uint32_t pos = AddNode(g, "move", 220, 0);
    const auto before = Serialize(g);
    CHECK(CanConnect(g, scale, 0, pos, "geometry"));
    CHECK(Serialize(g) == before);
    CHECK(LazyConnect(g, scale, pos, nullptr));
    CHECK(g.Find(pos)->In("geometry")->link.from == scale);

    const uint32_t decompose = AddNode(g, "decompose", 0, 120);
    CHECK(LazyConnect(g, decompose, scale, nullptr));
    const Link& wire = g.Find(scale)->In("scale")->link;
    // The named scale output takes precedence over the earlier Vector output.
    CHECK(wire.from == decompose && wire.output == 2);
}

TEST(lazy_rule2_same_type)
{
    Graph g;
    const uint32_t length = AddNode(g, "vmath_len", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", 220, 0);
    const uint32_t existing = AddNode(g, "macro", 0, 120);
    CHECK(OutputType(g, *g.Find(length), 0) == Type::Float);
    CHECK(Connect(g, existing, 0, combine, "x", nullptr));
    CHECK(LazyConnect(g, length, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == existing);
    CHECK(g.Find(combine)->In("y")->link.from == length);
    CHECK(!g.Find(combine)->In("z")->link.from);

    const uint32_t vmath = AddNode(g, "vmath_scale", 440, 0);
    CHECK(LazyConnect(g, length, vmath, nullptr));
    CHECK(g.Find(vmath)->In("b")->link.from == length);
    CHECK(!g.Find(vmath)->In("a")->link.from && !HasAdapter(*g.Find(vmath)->In("a")));
}

TEST(lazy_rule3_fits)
{
    Graph g;
    const uint32_t integer = AddNode(g, "int_macro", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", 220, 0);
    CHECK(LazyConnect(g, integer, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == integer);
    CHECK(!g.Find(combine)->In("y")->link.from && !g.Find(combine)->In("z")->link.from);
}

TEST(lazy_rule4_replaces)
{
    Graph g;
    const uint32_t existing = AddNode(g, "macro", 0, 0);
    const uint32_t from = AddNode(g, "time", 0, 120);
    const uint32_t combine = AddNode(g, "combine_xyz", 220, 0);
    for (const char* name : {"x", "y", "z"}) CHECK(Connect(g, existing, 0, combine, name, nullptr));
    CHECK(LazyConnect(g, from, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == from);
    CHECK(g.Find(combine)->In("y")->link.from == existing && g.Find(combine)->In("z")->link.from == existing);

    const uint32_t vmath = AddNode(g, "vmath_len", 440, 0);
    const uint32_t other = AddNode(g, "f3_macro", 220, 120);
    CHECK(Connect(g, other, 0, vmath, "a", nullptr));
    CHECK(!InputVisible(g, *g.Find(vmath), 1));
    CHECK(LazyConnect(g, combine, vmath, nullptr));
    CHECK(g.Find(vmath)->In("a")->link.from == combine);
    CHECK(!g.Find(vmath)->In("b")->link.from);
}

TEST(lazy_rule4_skips_existing_source)
{
    Graph g;
    const uint32_t from = AddNode(g, "time", 0, 0);
    const uint32_t other = AddNode(g, "macro", 0, 120);
    const uint32_t combine = AddNode(g, "combine_xyz", 220, 0);
    CHECK(Connect(g, from, 0, combine, "x", nullptr));
    CHECK(Connect(g, other, 0, combine, "y", nullptr));
    CHECK(Connect(g, from, 0, combine, "z", nullptr));
    CHECK(LazyConnect(g, from, combine, nullptr));
    CHECK(g.Find(combine)->In("y")->link.from == from);
    const std::string before = Serialize(g);
    CHECK(!LazyConnect(g, from, combine, nullptr));
    CHECK(Serialize(g) == before);
}

TEST(lazy_none_fits)
{
    Graph g;
    const uint32_t geometry = AddNode(g, "grid", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", 220, 0);
    const auto before = Serialize(g);
    std::string why;
    CHECK(!LazyConnect(g, geometry, combine, &why));
    CHECK(!why.empty());
    CHECK(!CanConnect(g, geometry, 0, combine, "x"));
    CHECK(Serialize(g) == before);
}

TEST(can_connect_probes_whole_vector)
{
    Graph g;
    const uint32_t field = Attr(g, "opacity", 0, 0);
    const uint32_t flag = AddNode(g, "layer_set", 0, 100);
    const uint32_t pos = AddNode(g, "move", 220, 0);
    const auto before = Serialize(g);
    CHECK(CanConnect(g, field, 0, pos, "position"));
    CHECK(!CanConnect(g, flag, 0, pos, "position"));
    CHECK(Serialize(g) == before);
    CHECK(Connect(g, field, 0, pos, "position", nullptr));
    CHECK(g.Find(pos)->In("position")->link.from == field);
    CHECK(!HasAdapter(*g.Find(pos)->In("position")));
}

TEST(lazy_scalar_links_whole_vector)
{
    Graph g;
    const uint32_t field = Attr(g, "opacity", 0, 0);
    const uint32_t grid = AddNode(g, "grid", 220, 0);
    const auto before = Serialize(g);
    CHECK(!CanConnect(g, field, 0, grid, "count_x"));
    CHECK(CanConnect(g, field, 0, grid, "spacing_x"));
    CHECK(Serialize(g) == before);

    const uint32_t position = AddNode(g, "move", 440, 0);
    CHECK(LazyConnect(g, field, position, nullptr));
    const InputSlot& spacing = *g.Find(position)->In("position");
    CHECK(spacing.link.from == field && spacing.link.output == 0);
    CHECK(!HasAdapter(spacing));
    const InputSlot& count = *g.Find(grid)->In("count_x");
    CHECK(!count.link.from && !HasAdapter(count));
}

// ---- Task 4: the node menu and link drag search ----

TEST(link_search_types_and_socket_order)
{
    Graph g;
    const uint32_t number = AddNode(g, "time", 0, 0);
    const uint32_t grid = AddNode(g, "grid", 0, 0);
    const uint32_t math = AddNode(g, "math", 0, 0);
    const auto has = [](const auto& rows, const std::string& label) {
        for (const auto& row : rows)
            if (row.label == label) return true;
        return false;
    };
    const auto scalar = LinkSearchItems(g, number, true, 0);
    CHECK(has(scalar, "Move ▸ Position"));
    CHECK(!has(scalar, "Move ▸ Geometry"));
    CHECK(!has(scalar, "Flatten ▸ Geometry"));
    CHECK(!scalar.empty() && scalar.back().label == "Reroute");

    const auto geometry = LinkSearchItems(g, grid, true, 0);
    CHECK(has(geometry, "Grid ▸ Geometry"));
    CHECK(has(geometry, "Move ▸ Geometry"));
    CHECK(has(geometry, "Map ▸ Geometry"));
    CHECK(!has(geometry, "Move ▸ Position"));
    CHECK(!geometry.empty() && geometry.front().label == "Points ▸ Geometry");

    g.macros[2].name = "Spacing";
    const auto reverse = LinkSearchItems(g, math, false, 0);
    CHECK(has(reverse, "Math ▸ Value"));
    CHECK(has(reverse, "Macro ▸ M3 (Spacing)"));
    CHECK(!has(reverse, "Grid ▸ Geometry"));
    g.float3Macros[7].name = "Wide";
    const uint32_t position = AddNode(g, "move", 220, 0);
    const Node* posNode = g.Find(position);
    const int k = static_cast<int>(posNode->In("position") - posNode->inputs.data());
    const auto vector = LinkSearchItems(g, position, false, k);
    CHECK(has(vector, "Float3 Macro ▸ F3M8 (Wide)"));
    const auto component = LinkSearchItems(g, position, false, k, false, false, 0);
    CHECK(!has(component, "Float3 Macro ▸ F3M8 (Wide)"));
    const auto expression = LinkSearchItems(g, number, true, 0, true, true);
    CHECK(has(expression, "Math ▸ A"));
    CHECK(!has(expression, "Move ▸ Position"));
}

TEST(link_search_loose_reroutes_round_trip)
{
    Graph g;
    const uint32_t source = AddNode(g, "grid", 0, 0);
    const uint32_t target = AddNode(g, "move", 600, 0);
    const uint32_t from = AddLooseReroute(g, {200, 50}, {source, 0});
    const uint32_t to = AddLooseReroute(g, {400, 50}, {}, target, "geometry");
    CHECK(from && to);
    Graph loaded;
    CHECK(Parse(Serialize(g), &loaded, nullptr));
    CHECK(loaded.FindReroute(from) && loaded.FindReroute(to));
    CHECK(!loaded.Find(target)->In("geometry")->link.from);

    CHECK(ConnectRerouteEnd(loaded, to, {source, 0, from}, nullptr));
    const Link& link = loaded.Find(target)->In("geometry")->link;
    CHECK(link.from == source && link.via == to);
    CHECK(ViaChain(loaded, link) == std::vector<uint32_t>({to, from}));
    CHECK(Disconnect(loaded, target, "geometry"));
    CHECK(loaded.reroutes.empty());
}

TEST(node_menu_has_zones)
{
    const auto zones = NodeMenuDefs("Zone", false, false);
    const auto named = [](const std::vector<const NodeDef*>& defs, const char* name) {
        for (const NodeDef* d : defs)
            if (d->name == name) return true;
        return false;
    };
    CHECK(named(zones, "map") && named(zones, "iterate"));
    CHECK(std::find(std::begin(kNodeMenuCategories), std::end(kNodeMenuCategories), std::string("Zone")) !=
          std::end(kNodeMenuCategories));
    CHECK(NodeMenuDefs("Hidden", false, false).empty());
    for (const char* category : kNodeMenuCategories) CHECK(!named(NodeMenuDefs(category, false, false), "param"));
    CHECK(!named(NodeMenuDefs("Output", false, true), "output"));
}

// ---- plan F2 final review ----

// I1: a reroute added inside a map goes into no body frame (a frame holds one view)
TEST(final_reroute_in_map_takes_no_body_frame)
{
    Three t;
    const uint32_t grid = TypeId(t.g, "grid");
    t.g.Find(t.rotate)->x = 0, t.g.Find(t.rotate)->y = 0;
    t.g.Find(t.scale)->x = 560, t.g.Find(t.scale)->y = -100;
    t.g.Find(t.move)->x = 2000, t.g.Find(t.move)->y = 2000;
    Frame body;
    body.id = NewViewId(t.g);
    body.nodes = {grid};
    t.g.frames.push_back(body);
    const auto ids = AddReroutes(t.g, BuildLegs(t.g, Layout(t.g, t.map)), Stroke(380),
                                 [](const Frame&) { return Box{-1000, -1000, 1000, 1000}; });
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    CHECK(ViewOf(t.g, ids[0]) == t.map);
    CHECK(FrameOfReroute(t.g, ids[0]) == 0);
}

// I2: Ctrl+X on the node a map's lane gives: the lane gives what fed it
TEST(final_dissolve_result_node_inside_map)
{
    Three t;
    const Node* map = t.g.Find(t.map);
    CHECK(map->results.size() == 1 && map->results[0] == t.move);
    CHECK(DeleteKeepingLinks(t.g, {t.move}));
    CHECK(t.g.Find(t.map)->results[0] == t.scale);
    // a plain remove leaves the lane giving nothing, not a node that is gone
    CHECK(RemoveNode(t.g, t.scale));
    CHECK(t.g.Find(t.map)->results[0] == 0);
}
