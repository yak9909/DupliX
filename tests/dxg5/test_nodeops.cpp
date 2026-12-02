#include "dxg5/edit.h"
#include "dxg5/viewparts.h"
#include "test.h"

using namespace dx5;

namespace {

LegLayout Layout(const Graph& g)
{
    return {
        [&g](uint32_t id, int output) {
            const Node& n = *g.Find(id);
            return Pt{n.x + 200, n.y + 30 + 20 * output};
        },
        [&g](const WireRef& wire) {
            const Node& n = *g.Find(wire.to);
            const auto k = n.In(wire.input) - n.inputs.data();
            return Pt{n.x, n.y + 30 + 20 * (k + (wire.axis < 0 ? 0 : wire.axis))};
        },
        40
    };
}

std::vector<Pt> Stroke(double x) { return {{x, -150}, {x, 200}}; }

struct Branch {
    Graph g;
    uint32_t a = AddNode(g, "grid", "a", 0, 0);
    uint32_t b = AddNode(g, "set_scale", "b", 560, -100);
    uint32_t c = AddNode(g, "set_scale", "c", 560, 100);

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

}  // namespace

TEST(cut_direct_wire)
{
    Branch f;
    const auto legs = f.Legs();
    CHECK(legs.size() == 2);
    CHECK(CutWires(f.g, legs, {{380, -60}, {380, 0}}) == 1);
    CHECK(!f.Wire(f.b).from && f.Wire(f.c).from == f.a);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t dst = AddNode(g, "grid", "dst", 560, 0);
    CHECK(Connect(g, src, 0, dst, "count.x", nullptr));
    CHECK(Connect(g, src, 1, dst, "count.y", nullptr));
    const auto parts = BuildLegs(g, Layout(g));
    CHECK(parts.size() == 2);
    if (parts.size() != 2) return;
    CHECK(parts[0].wire.input == "count" && parts[0].wire.axis == 0 && parts[1].wire.axis == 1);
    const Pt middle = parts[0].points[12];
    CHECK(CutWires(g, parts, {{middle.x, middle.y - 1}, {middle.x, middle.y + 1}}) == 1);
    const InputSlot& in = *g.Find(dst)->In("count");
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
    CHECK(CutWires(f.g, f.Legs(), {{260, 0}, {260, 60}, {440, 60}, {440, -40}}) == 2);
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
    const uint32_t d = AddNode(f.g, "grid", "d", 0, 140);
    CHECK(Connect(f.g, d, 0, f.c, "geometry", nullptr));
    const auto ids = AddReroutes(f.g, f.Legs(), Stroke(380), {});
    CHECK(ids.size() == 2);
    CHECK(f.Wire(f.b).via != f.Wire(f.c).via);
    const auto* b = f.g.FindReroute(f.Wire(f.b).via);
    const auto* c = f.g.FindReroute(f.Wire(f.c).via);
    CHECK(b && b->fromNode == f.a && c && c->fromNode == d);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t dst = AddNode(g, "grid", "dst", 560, 0);
    CHECK(Connect(g, src, 0, dst, "count.x", nullptr));
    CHECK(Connect(g, src, 1, dst, "count.y", nullptr));
    const auto outputs = AddReroutes(g, BuildLegs(g, Layout(g)), Stroke(380), {});
    CHECK(outputs.size() == 2);
    const InputSlot& in = *g.Find(dst)->In("count");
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
    parent.nodes = {"b"};
    child.nodes = {"c"};
    f.g.frames = {child, parent};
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
    const uint32_t merge = AddNode(f.g, "merge", "merge", 560, 100);
    CHECK(ConnectVia(f.g, tail, merge, "a", nullptr));
    const Link& wire = f.g.Find(merge)->In("a")->link;
    CHECK(wire.from == f.a && wire.output == 0 && wire.via == tail);

    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t dst = AddNode(g, "grid", "dst", 560, 0);
    CHECK(Connect(g, src, 1, dst, "count.x", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 1, 0});
    Link& part = g.Find(dst)->In("count")->part[0];
    part.via = via;
    Frame frame;
    frame.id = NewViewId(g);
    frame.reroutes = {via};
    g.frames.push_back(frame);
    CHECK(ConnectVia(g, via, dst, "count.x", nullptr));
    CHECK(part.from == src && part.output == 1 && part.via == via);
    CHECK(g.FindReroute(via) && FrameOfReroute(g, via) == frame.id);
    std::string why;
    CHECK(!ConnectVia(g, via, dst, "missing", &why));
    CHECK(!why.empty() && part.via == via);
}

TEST(connect_via_reroute_component)
{
    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t dst = AddNode(g, "grid", "dst", 560, 0);
    CHECK(Connect(g, src, 1, dst, "spacing.y", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 2, 0});

    const InputSlot& spacing = *g.Find(dst)->In("spacing");
    CHECK(InputLink(g, dst, "spacing.x") == &spacing.part[0]);
    CHECK(ConnectVia(g, via, dst, "spacing.x", nullptr));
    CHECK(!spacing.link.from);
    CHECK(spacing.part[0].from == src && spacing.part[0].output == 2 && spacing.part[0].via == via);
    CHECK(spacing.part[1].from == src && spacing.part[1].output == 1 && !spacing.part[1].via);

    CHECK(ConnectVia(g, via, dst, "sz", nullptr));  // legacy name for spacing.z
    CHECK(spacing.part[2].from == src && spacing.part[2].output == 2 && spacing.part[2].via == via);
}
