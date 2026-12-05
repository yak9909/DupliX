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

TEST(link_search_types_and_socket_order)
{
    Graph g;
    const uint32_t number = AddNode(g, "time", "time", 0, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t math = AddNode(g, "math", "math", 0, 0);
    const auto has = [](const auto& rows, const std::string& label) {
        for (const auto& row : rows)
            if (row.label == label) return true;
        return false;
    };
    const auto scalar = LinkSearchItems(g, number, true, 0);
    CHECK(has(scalar, "Set Position ▸ Position"));
    CHECK(!has(scalar, "Set Position ▸ Geometry"));
    CHECK(!has(scalar, "Flatten ▸ Geometry"));
    CHECK(!scalar.empty() && scalar.back().label == "Reroute");

    const auto geometry = LinkSearchItems(g, grid, true, 0);
    CHECK(has(geometry, "Grid ▸ Element"));
    CHECK(has(geometry, "Set Position ▸ Geometry"));
    CHECK(!has(geometry, "Set Position ▸ Position"));
    CHECK(!geometry.empty() && geometry.front().label == "Points ▸ Element");

    g.macros[2].name = "Spacing";
    const auto reverse = LinkSearchItems(g, math, false, 0);
    CHECK(has(reverse, "Math ▸ Value"));
    CHECK(has(reverse, "Macro ▸ M3 (Spacing)"));
    CHECK(!has(reverse, "Grid ▸ Geometry"));
    g.float3Macros[7].name = "Wide";
    const Node* gridNode = g.Find(grid);
    const int spacing = static_cast<int>(gridNode->In("spacing") - gridNode->inputs.data());
    const auto vector = LinkSearchItems(g, grid, false, spacing);
    CHECK(has(vector, "Float3 Macro ▸ F3M8 (Wide)"));
    CHECK(has(vector, "Int3 Macro ▸ I3M8"));
    const auto component = LinkSearchItems(g, grid, false, spacing, false, false, 0);
    CHECK(!has(component, "Float3 Macro ▸ F3M8 (Wide)"));
    CHECK(!has(component, "Int3 Macro ▸ I3M8"));
    const auto expression = LinkSearchItems(g, number, true, 0, true, true);
    CHECK(has(expression, "Math ▸ A"));
    CHECK(!has(expression, "Set Position ▸ Position"));
}

TEST(link_search_loose_reroutes_round_trip)
{
    Graph g;
    const uint32_t source = AddNode(g, "grid", "source", 0, 0);
    const uint32_t target = AddNode(g, "set_position", "target", 600, 0);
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

TEST(connect_via_reroute_links_whole_vector)
{
    Graph g;
    const uint32_t src = AddNode(g, "separate_xyz", "src", 0, 0);
    const uint32_t dst = AddNode(g, "grid", "dst", 560, 0);
    CHECK(Connect(g, src, 1, dst, "spacing.x", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 380, 40, src, 1, 0});
    InputLink(g, dst, "spacing.x")->via = via;

    CHECK(ConnectVia(g, via, dst, "spacing", nullptr));
    const InputSlot& spacing = *g.Find(dst)->In("spacing");
    CHECK(spacing.link.from == src && spacing.link.output == 1 && spacing.link.via == via);
    CHECK(!HasAdapter(spacing));
    CHECK(g.FindReroute(via));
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

    CHECK(ConnectVia(g, via, dst, "spacing.z", nullptr));
    CHECK(spacing.part[2].from == src && spacing.part[2].output == 2 && spacing.part[2].via == via);
}

namespace {

const OffsetLayout kOffsetLayout{[](const Node& n) {
    return Box{n.x, n.y, n.x + 200, n.y + 100};
}};

}  // namespace

TEST(main_socket_priority)
{
    Graph g;
    const uint32_t pos = AddNode(g, "set_position", "pos", 0, 0);
    const uint32_t math = AddNode(g, "math", "math", 0, 0);
    const uint32_t out = AddNode(g, "output", "out", 0, 0);
    for (const uint32_t id : {pos, math}) {
        const Node& n = *g.Find(id);
        const int input = MainInput(g, n), output = MainOutput(g, n);
        const auto outputs = OutputsOf(g, n);
        CHECK(input >= 0 && input < (int)n.inputs.size());
        CHECK(output >= 0 && output < (int)outputs.size());
        if (input >= 0 && input < (int)n.inputs.size())
            CHECK(n.inputs[input].name == (id == pos ? "geometry" : "a"));
        if (output >= 0 && output < (int)outputs.size())
            CHECK(outputs[output].name == (id == pos ? "geometry" : "value"));
    }
    CHECK(MainOutput(g, *g.Find(out)) == -1);
    CHECK(!CanInsertOnWire(g, out, true));
}

TEST(insert_on_geometry_wire)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 220, 0);
    const uint32_t out = AddNode(g, "output", "out", 440, 0);
    CHECK(Connect(g, grid, 0, out, "geometry", nullptr));
    CHECK(CanInsertOnWire(g, scale, false));
    CHECK(InsertOnWire(g, scale, {out, "geometry"}, nullptr));
    CHECK(g.Find(scale)->In("geometry")->link.from == grid);
    CHECK(g.Find(out)->In("geometry")->link.from == scale);
}

TEST(insert_refuses_wired_old_node)
{
    Graph g;
    const uint32_t math = AddNode(g, "math", "math", 0, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 440, 0);
    CHECK(Connect(g, math, 0, grid, "count.x", nullptr));
    CHECK(!CanInsertOnWire(g, math, false));
    CHECK(!CanInsertOnWire(g, grid, false));
    CHECK(CanInsertOnWire(g, math, true));
    CHECK(CanInsertOnWire(g, grid, true));
}

TEST(insert_output_does_not_fit)
{
    Graph g;
    const uint32_t math = AddNode(g, "math", "math", 0, 0);
    const uint32_t pos = AddNode(g, "set_position", "pos", 220, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 440, 0);
    CHECK(Connect(g, math, 0, scale, "scale", nullptr));
    CHECK(InsertOnWire(g, pos, {scale, "scale"}, nullptr));
    CHECK(!g.Find(pos)->In("geometry")->link.from);
    CHECK(!g.Find(scale)->In("scale")->link.from);
}

TEST(insert_takes_target_zone)
{
    Branch f;
    const uint32_t zone = AddNode(f.g, "each", "zone", 0, 0);
    const uint32_t inserted = AddNode(f.g, "set_position", "pos", 220, 0);
    f.g.Find(f.b)->zone = zone;
    CHECK(InsertOnWire(f.g, inserted, {f.b, "geometry"}, nullptr));
    CHECK(f.g.Find(inserted)->zone == zone);
}

TEST(insert_on_each_inner_wire)
{
    Graph g;
    const uint32_t each = AddNode(g, "each", "each", 0, 0);
    const uint32_t body = AddNode(g, "set_scale", "body", 440, 0);
    const uint32_t inserted = AddNode(g, "set_position", "pos", 220, 0);
    g.Find(body)->zone = each;
    g.Find(body)->In("geometry")->link = {each, 1};
    g.Find(each)->In("body")->link = {body, 0};

    CHECK(InsertOnWire(g, inserted, {body, "geometry"}, nullptr));
    const Link& inner = g.Find(inserted)->In("geometry")->link;
    CHECK(inner.from == each && inner.output == 1);
    CHECK(g.Find(body)->In("geometry")->link.from == inserted);
    CHECK(g.Find(each)->In("body")->link.from == body);
}

TEST(connect_each_body_checks_output_dependencies)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t each = AddNode(g, "each", "each", 220, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 440, 0);
    const uint32_t pos = AddNode(g, "set_position", "pos", 660, 0);
    const uint32_t outside = AddNode(g, "set_scale", "outside", 880, 0);
    g.Find(scale)->zone = g.Find(pos)->zone = each;
    CHECK(Connect(g, grid, 0, each, "geometry", nullptr));
    CHECK(Connect(g, each, 1, scale, "geometry", nullptr));
    CHECK(Connect(g, scale, 0, pos, "geometry", nullptr));
    CHECK(Connect(g, pos, 0, each, "body", nullptr));

    std::string why;
    CHECK(!Connect(g, pos, 0, each, "geometry", &why));
    CHECK(why == "that would make a loop");
    CHECK(Connect(g, each, 1, outside, "geometry", nullptr));
    why.clear();
    CHECK(!Connect(g, outside, 0, each, "geometry", &why));
    CHECK(why == "that would make a loop");
    CHECK(g.Find(each)->In("geometry")->link.from == grid);

    why.clear();
    CHECK(!Connect(g, pos, 0, scale, "geometry", &why));
    CHECK(why == "that would make a loop");
    why.clear();
    CHECK(!Connect(g, each, 0, scale, "geometry", &why));
    CHECK(why == "that would make a loop");
    CHECK(Connect(g, each, 0, outside, "geometry", nullptr));
    why.clear();
    CHECK(!Connect(g, outside, 0, each, "body", &why));
    CHECK(why == "that would make a loop");
}

TEST(dissolve_middle_of_each_body)
{
    Graph g;
    const uint32_t each = AddNode(g, "each", "each", 0, 0);
    const uint32_t first = AddNode(g, "set_scale", "first", 220, 0);
    const uint32_t middle = AddNode(g, "set_position", "middle", 440, 0);
    const uint32_t last = AddNode(g, "set_scale", "last", 660, 0);
    g.Find(first)->zone = g.Find(middle)->zone = g.Find(last)->zone = each;
    g.Find(first)->In("geometry")->link = {each, 1};
    g.Find(middle)->In("geometry")->link = {first, 0};
    g.Find(last)->In("geometry")->link = {middle, 0};
    g.Find(each)->In("body")->link = {last, 0};

    CHECK(DeleteKeepingLinks(g, {middle}));
    CHECK(!g.Find(middle));
    CHECK(g.Find(last)->In("geometry")->link.from == first);
    CHECK(g.Find(each)->In("body")->link.from == last);
}

TEST(wire_under_node_picks_nearest)
{
    Branch f;
    const uint32_t inserted = AddNode(f.g, "set_position", "pos", 220, 0);
    const uint32_t reroute = f.Share();
    CHECK(Connect(f.g, f.a, 0, inserted, "geometry", nullptr));
    const uint32_t out = AddNode(f.g, "output", "out", 560, 0);
    CHECK(Connect(f.g, inserted, 0, out, "geometry", nullptr));
    const std::vector<WireLeg> legs{
        {0, {f.c, "geometry"}, {{210, 70}, {460, 70}}},
        {0, {f.b, "geometry"}, {{210, 20}, {460, 20}}},
        {0, {inserted, "geometry"}, {{210, 1}, {460, 1}}},
        {0, {out, "geometry"}, {{210, 2}, {460, 2}}},
        {reroute, {}, {{210, 0}, {460, 0}}}
    };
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
    const uint32_t inserted = AddNode(f.g, "set_position", "pos", 220, 0);
    CHECK(InsertOnWire(f.g, inserted, {f.b, "geometry"}, nullptr));
    const Link& input = f.g.Find(inserted)->In("geometry")->link;
    CHECK(input.from == f.a && input.via == tail);
    CHECK((ViaChain(f.g, input) == std::vector<uint32_t>{tail, r}));
    CHECK(f.Wire(f.b).from == inserted && !f.Wire(f.b).via);
}

TEST(auto_offset_shifts_downstream)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t inserted = AddNode(g, "set_position", "pos", 230, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 450, 10);
    const uint32_t out = AddNode(g, "output", "out", 680, 20);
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
    const uint32_t root = AddNode(g, "grid", "root", -230, 0);
    const uint32_t a = AddNode(g, "set_scale", "a", 0, 0);
    const uint32_t inserted = AddNode(g, "set_position", "pos", 230, 0);
    const uint32_t b = AddNode(g, "output", "b", 450, 0);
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
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t inserted = AddNode(g, "set_position", "pos", 240, 0);
    const uint32_t b = AddNode(g, "output", "b", 480, 0);
    CHECK(Connect(g, a, 0, inserted, "geometry", nullptr));
    CHECK(Connect(g, inserted, 0, b, "geometry", nullptr));
    const std::string before = Serialize(g);
    AutoOffset(g, inserted, false, kOffsetLayout);
    AutoOffset(g, inserted, true, kOffsetLayout);
    CHECK(Serialize(g) == before);
}

TEST(insert_scalar_on_whole_vector_wire)
{
    Graph g;
    const uint32_t source = AddNode(g, "int_macro", "source", 0, 0);
    const uint32_t math = AddNode(g, "math", "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 440, 0);
    CHECK(Connect(g, source, 0, grid, "count", nullptr));
    CHECK(InsertOnWire(g, math, {grid, "count"}, nullptr));
    CHECK(g.Find(math)->In("a")->link.from == source);
    const InputSlot& count = *g.Find(grid)->In("count");
    CHECK(count.link.from == math && count.link.output == 0);
    CHECK(!HasAdapter(count));
}

TEST(insert_component_rechecks_field_at_target)
{
    Graph g;
    const uint32_t source = AddNode(g, "index", "index", 0, 0);
    const uint32_t math = AddNode(g, "math", "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 440, 0);
    CHECK(Connect(g, math, 0, grid, "count.x", nullptr));
    // This existing wire through Math makes inserting it into the field wire invalid.
    const uint32_t scale = AddNode(g, "set_scale", "scale", 440, 120);
    CHECK(Connect(g, source, 0, scale, "scale.x", nullptr));
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!InsertOnWire(g, math, {scale, "scale", 0}, &why));
    CHECK(why.find("count.x cannot vary per element") != std::string::npos);
    CHECK(Serialize(g) == before);
}

TEST(insert_rolls_back_when_second_connect_refuses)
{
    Graph g;
    const uint32_t count = AddNode(g, "int_macro", "count", 0, 0);
    const uint32_t index = AddNode(g, "index", "index", 0, 110);
    const uint32_t math = AddNode(g, "math", "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 440, 0);
    CHECK(Connect(g, count, 0, grid, "count.x", nullptr));
    CHECK(Connect(g, index, 0, math, "b", nullptr));
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 220, 40, count, 0, 0});
    InputLink(g, grid, "count.x")->via = via;
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!InsertOnWire(g, math, {grid, "count", 0}, &why));
    CHECK(why == "count.x cannot vary per element");
    CHECK(Serialize(g) == before);
}

TEST(dissolve_geometry_chain)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 220, 0);
    const uint32_t out = AddNode(g, "output", "out", 440, 0);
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
    const uint32_t m3 = AddNode(g, "macro", "m3", 0, 0);
    g.Find(m3)->setting = 3;
    const uint32_t other = AddNode(g, "macro", "other", 0, 100);
    const uint32_t math = AddNode(g, "math", "math", 220, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 440, 0);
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
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t c = AddNode(g, "set_position", "c", 440, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 220, 0);
    const uint32_t d = AddNode(g, "output", "d", 660, 0);
    CHECK(Connect(g, a, 0, b, "geometry", nullptr));
    CHECK(Connect(g, b, 0, c, "geometry", nullptr));
    CHECK(Connect(g, c, 0, d, "geometry", nullptr));

    CHECK(DeleteKeepingLinks(g, {c, b, c}));
    CHECK(!g.Find(b) && !g.Find(c));
    CHECK(g.Find(d)->In("geometry")->link.from == a);
}

TEST(dissolve_no_fitting_input)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t capture = AddNode(g, "capture", "capture", 220, 0);
    const uint32_t opacity = AddNode(g, "set_opacity", "opacity", 440, 0);
    CHECK(SetConst(g, opacity, "opacity", 0.25));
    CHECK(Connect(g, grid, 0, capture, "geometry", nullptr));
    CHECK(Connect(g, capture, 0, opacity, "geometry", nullptr));
    CHECK(Connect(g, capture, 1, opacity, "opacity", nullptr));

    CHECK(DeleteKeepingLinks(g, {capture}));
    CHECK(!g.Find(capture));
    const Node& target = *g.Find(opacity);
    CHECK(target.In("geometry")->link.from == grid);
    CHECK(!target.In("opacity")->link.from);
    CHECK_NEAR(target.In("opacity")->value.f, 0.25, 1e-9);
}

TEST(dissolve_each_zone)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t each = AddNode(g, "each", "each", 220, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 250, 100);
    const uint32_t position = AddNode(g, "set_position", "position", 450, 100);
    const uint32_t out = AddNode(g, "output", "out", 660, 0);
    g.Find(scale)->zone = g.Find(position)->zone = each;
    CHECK(Connect(g, grid, 0, each, "geometry", nullptr));
    CHECK(Connect(g, each, 0, out, "geometry", nullptr));
    // The lowered Each body feeds back into its owner.
    g.Find(scale)->In("geometry")->link = {each, 1};
    g.Find(position)->In("geometry")->link = {scale, 0};
    g.Find(each)->In("body")->link = {position, 0};

    CHECK(DeleteKeepingLinks(g, {each, position}));
    CHECK(!g.Find(each) && !g.Find(scale) && !g.Find(position));
    CHECK(g.Find(out)->In("geometry")->link.from == grid);
}

TEST(detach_geometry_chain)
{
    Graph g;
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 220, 0);
    const uint32_t c = AddNode(g, "output", "c", 440, 0);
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
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t c = AddNode(g, "set_position", "c", 440, 0);
    const uint32_t b = AddNode(g, "set_scale", "b", 220, 0);
    const uint32_t d = AddNode(g, "output", "d", 660, 0);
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
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t capture = AddNode(g, "capture", "capture", 220, 0);
    const uint32_t opacity = AddNode(g, "set_opacity", "opacity", 440, 0);
    CHECK(SetConst(g, opacity, "opacity", 0.25));
    CHECK(Connect(g, grid, 0, capture, "geometry", nullptr));
    CHECK(Connect(g, capture, 0, opacity, "geometry", nullptr));
    CHECK(Connect(g, capture, 1, opacity, "opacity", nullptr));

    CHECK(DetachKeepingLinks(g, {capture}));
    CHECK(!InputLink(g, capture, "geometry")->from);
    CHECK(InputLink(g, opacity, "geometry")->from == grid);
    CHECK(!InputLink(g, opacity, "opacity")->from);
    CHECK_NEAR(g.Find(opacity)->In("opacity")->value.f, 0.25, 1e-9);
}

TEST(detach_group_interface_is_protected)
{
    Graph g;
    const uint32_t param = AddNode(g, "param_geo", "param", 0, 0);
    const uint32_t out = AddNode(g, "group_output", "out", 220, 0);
    InputSlot returned;
    returned.name = "geometry";
    returned.link = {param, 0};
    g.Find(out)->inputs.push_back(returned);
    const std::string before = Serialize(g);

    CHECK(!DetachKeepingLinks(g, {param, out}));
    CHECK(Serialize(g) == before);
}

TEST(detach_middle_of_each_body)
{
    Graph g;
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t each = AddNode(g, "each", "each", 220, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 250, 100);
    const uint32_t position = AddNode(g, "set_position", "position", 450, 100);
    const uint32_t out = AddNode(g, "output", "out", 660, 0);
    g.Find(scale)->zone = g.Find(position)->zone = each;
    CHECK(Connect(g, grid, 0, each, "geometry", nullptr));
    CHECK(Connect(g, each, 0, out, "geometry", nullptr));
    g.Find(scale)->In("geometry")->link = {each, 1};
    g.Find(position)->In("geometry")->link = {scale, 0};
    g.Find(each)->In("body")->link = {position, 0};

    CHECK(DetachKeepingLinks(g, {scale}));
    CHECK(g.Find(scale)->zone == each && !InputLink(g, scale, "geometry")->from);
    CHECK(InputLink(g, position, "geometry")->from == each);
    CHECK(InputLink(g, position, "geometry")->output == 1);
    CHECK(InputLink(g, each, "body")->from == position);
    CHECK(InputLink(g, out, "geometry")->from == each);

    CHECK(DetachKeepingLinks(g, {each, position}));
    CHECK(!InputLink(g, each, "geometry")->from);
    CHECK(InputLink(g, each, "body")->from == position);
    CHECK(InputLink(g, position, "geometry")->from == each);
    CHECK(g.Find(position)->zone == each && g.Find(scale)->zone == each);
    CHECK(InputLink(g, out, "geometry")->from == grid);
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
    const uint32_t grid = AddNode(g, "grid", "grid", 0, 0);
    const uint32_t scale = AddNode(g, "set_scale", "scale", 220, 120);
    const uint32_t position = AddNode(g, "set_position", "position", 440, 120);
    const uint32_t out = AddNode(g, "output", "out", 440, 0);
    const uint32_t param = AddNode(g, "param", "param", 0, 240);
    const uint32_t geo = AddNode(g, "param_geo", "geo", 0, 360);
    const uint32_t ret = AddNode(g, "group_output", "return", 660, 120);
    CHECK(Connect(g, grid, 0, scale, "geometry", nullptr));
    CHECK(Connect(g, scale, 0, position, "geometry", nullptr));
    CHECK(Connect(g, grid, 0, out, "geometry", nullptr));
    const uint32_t reroute = NewViewId(g);
    g.reroutes.push_back({reroute, 220, 30, grid, 0, 0});
    const uint32_t tail = NewViewId(g);
    g.reroutes.push_back({tail, 330, 30, 0, 0, reroute});
    InputLink(g, out, "geometry")->via = tail;
    const uint32_t parent = NewViewId(g);
    g.frames.push_back({parent, "Parent", 0, 0, {"grid"}, {}});
    const uint32_t frame = NewViewId(g);
    g.frames.push_back({frame, "Outer", 0, parent, {}, {reroute}});
    const uint32_t child = NewViewId(g);
    g.frames.push_back({child, "Inner", 0, frame, {"scale", "param", "geo"}, {tail}});

    CHECK(DeleteKeepingLinks(g, {frame, ret}));
    CHECK(!g.FindFrame(frame));
    CHECK(!g.FindFrame(child));
    CHECK(!g.Find(scale));
    CHECK(g.Find(param) && g.Find(geo) && g.Find(ret));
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
    const uint32_t source = AddNode(g, "math", "source", 0, 0);
    const uint32_t math = AddNode(g, "math", "math", 220, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 440, 0);
    CHECK(Connect(g, source, 0, math, "a", nullptr));
    CHECK(Connect(g, math, 0, grid, "spacing.x", nullptr));
    CHECK(Connect(g, source, 0, grid, "spacing.y", nullptr));

    CHECK(DeleteKeepingLinks(g, {math}));
    CHECK(!g.Find(math));
    const InputSlot& spacing = *g.Find(grid)->In("spacing");
    CHECK(!spacing.link.from && spacing.part[0].from == source && spacing.part[1].from == source);

    const uint32_t index = AddNode(g, "index", "index", 0, 100);
    const uint32_t reduce = AddNode(g, "reduce", "reduce", 220, 100);
    CHECK(Connect(g, index, 0, reduce, "value", nullptr));
    CHECK(SetConst(g, grid, "count.x", 9));
    CHECK(Connect(g, reduce, 0, grid, "count.x", nullptr));

    CHECK(DeleteKeepingLinks(g, {reduce}));
    const InputSlot& count = *g.Find(grid)->In("count");
    CHECK(!count.link.from && !count.part[0].from);
    CHECK_NEAR(count.value.v.x, 9, 1e-9);
}

TEST(lazy_node_inside_one)
{
    Graph g;
    const auto box = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 200}; };
    CHECK(LazyNodeAt(g, {199, 25}, box) == 0);

    const uint32_t inside = AddNode(g, "grid", "inside", 0, 0);
    AddNode(g, "grid", "nearby", 201, 25);
    CHECK(LazyNodeAt(g, {199, 25}, box) == inside);
}

TEST(lazy_node_nearest_edge_point)
{
    Graph g;
    const auto box = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 200}; };
    const uint32_t a = AddNode(g, "grid", "a", 0, 0);
    const uint32_t b = AddNode(g, "grid", "b", 90, -214);
    // B's bottom edge is closer, but A's top midpoint is the closest sampled point.
    CHECK(LazyNodeAt(g, {100, -10}, box) == a);
    CHECK(LazyNodeAt(g, {89, -15}, box) == b);

    g.Find(b)->y = -14;
    CHECK(LazyNodeAt(g, {90, 86}, box) == b);
}

TEST(lazy_same_node_does_nothing)
{
    Graph g;
    const uint32_t scale = AddNode(g, "set_scale", "scale", 0, 0);
    const auto before = Serialize(g);
    CHECK(!LazyConnect(g, scale, scale, nullptr));
    CHECK(!CanConnect(g, scale, 0, scale, "geometry"));
    CHECK(Serialize(g) == before);
}

TEST(lazy_rule1_same_name)
{
    Graph g;
    const uint32_t scale = AddNode(g, "set_scale", "scale", 0, 0);
    const uint32_t pos = AddNode(g, "set_position", "pos", 220, 0);
    const auto before = Serialize(g);
    CHECK(CanConnect(g, scale, 0, pos, "geometry"));
    CHECK(Serialize(g) == before);
    CHECK(LazyConnect(g, scale, pos, nullptr));
    CHECK(g.Find(pos)->In("geometry")->link.from == scale);

    const uint32_t decompose = AddNode(g, "decompose", "decompose", 0, 120);
    CHECK(LazyConnect(g, decompose, scale, nullptr));
    const Link& wire = g.Find(scale)->In("scale")->link;
    // The named scale output takes precedence over the earlier Vector output.
    CHECK(wire.from == decompose && wire.output == 2);
}

TEST(lazy_rule2_same_type)
{
    Graph g;
    const uint32_t length = AddNode(g, "vmath_len", "length", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", "combine", 220, 0);
    const uint32_t existing = AddNode(g, "macro", "existing", 0, 120);
    CHECK(OutputType(g, *g.Find(length), 0) == Type::Float);
    CHECK(Connect(g, existing, 0, combine, "x", nullptr));

    CHECK(LazyConnect(g, length, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == existing);
    CHECK(g.Find(combine)->In("y")->link.from == length);
    CHECK(!g.Find(combine)->In("z")->link.from);

    const uint32_t vmath = AddNode(g, "vmath_scale", "vmath", 440, 0);
    CHECK(LazyConnect(g, length, vmath, nullptr));
    CHECK(g.Find(vmath)->In("b")->link.from == length);
    CHECK(!g.Find(vmath)->In("a")->link.from && !HasAdapter(*g.Find(vmath)->In("a")));
}

TEST(lazy_rule3_fits)
{
    Graph g;
    const uint32_t integer = AddNode(g, "int_macro", "integer", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", "combine", 220, 0);
    CHECK(LazyConnect(g, integer, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == integer);
    CHECK(!g.Find(combine)->In("y")->link.from && !g.Find(combine)->In("z")->link.from);
}

TEST(lazy_rule4_replaces)
{
    Graph g;
    const uint32_t existing = AddNode(g, "macro", "existing", 0, 0);
    const uint32_t from = AddNode(g, "time", "from", 0, 120);
    const uint32_t combine = AddNode(g, "combine_xyz", "combine", 220, 0);
    for (const char* name : {"x", "y", "z"}) CHECK(Connect(g, existing, 0, combine, name, nullptr));

    CHECK(LazyConnect(g, from, combine, nullptr));
    CHECK(g.Find(combine)->In("x")->link.from == from);
    CHECK(g.Find(combine)->In("y")->link.from == existing && g.Find(combine)->In("z")->link.from == existing);

    const uint32_t vmath = AddNode(g, "vmath_len", "length", 440, 0);
    const uint32_t other = AddNode(g, "position", "position", 220, 120);
    CHECK(Connect(g, other, 0, vmath, "a", nullptr));
    CHECK(!InputVisible(g, *g.Find(vmath), 1));
    CHECK(LazyConnect(g, combine, vmath, nullptr));
    CHECK(g.Find(vmath)->In("a")->link.from == combine);
    CHECK(!g.Find(vmath)->In("b")->link.from);
}

TEST(lazy_rule4_skips_existing_source)
{
    Graph g;
    const uint32_t from = AddNode(g, "time", "from", 0, 0);
    const uint32_t other = AddNode(g, "macro", "other", 0, 120);
    const uint32_t combine = AddNode(g, "combine_xyz", "combine", 220, 0);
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
    const uint32_t geometry = AddNode(g, "grid", "geometry", 0, 0);
    const uint32_t combine = AddNode(g, "combine_xyz", "combine", 220, 0);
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
    const uint32_t field = AddNode(g, "opacity", "field", 0, 0);
    const uint32_t visible = AddNode(g, "visible", "visible", 0, 100);
    const uint32_t grid = AddNode(g, "grid", "grid", 220, 0);
    const auto before = Serialize(g);
    CHECK(CanConnect(g, field, 0, grid, "spacing"));
    CHECK(!CanConnect(g, visible, 0, grid, "spacing"));
    CHECK(Serialize(g) == before);
    CHECK(Connect(g, field, 0, grid, "spacing", nullptr));
    CHECK(g.Find(grid)->In("spacing")->link.from == field);
    CHECK(!HasAdapter(*g.Find(grid)->In("spacing")));
}

TEST(lazy_scalar_links_whole_vector)
{
    Graph g;
    const uint32_t field = AddNode(g, "opacity", "field", 0, 0);
    const uint32_t grid = AddNode(g, "grid", "grid", 220, 0);
    const auto before = Serialize(g);
    CHECK(!CanConnect(g, field, 0, grid, "count.x"));
    CHECK(CanConnect(g, field, 0, grid, "spacing.x"));
    CHECK(Serialize(g) == before);

    CHECK(LazyConnect(g, field, grid, nullptr));
    const InputSlot& spacing = *g.Find(grid)->In("spacing");
    CHECK(spacing.link.from == field && spacing.link.output == 0);
    CHECK(!HasAdapter(spacing));
    const InputSlot& count = *g.Find(grid)->In("count");
    CHECK(!count.link.from && !HasAdapter(count));

    const uint32_t scalar = AddNode(g, "macro", "scalar", 0, 120);
    const uint32_t partial = AddNode(g, "grid", "partial", 220, 120);
    CHECK(Connect(g, scalar, 0, partial, "count.y", nullptr));
    CHECK(LazyConnect(g, scalar, partial, nullptr));
    const InputSlot& partialCount = *g.Find(partial)->In("count");
    CHECK(!partialCount.part[0].from && partialCount.part[1].from == scalar && !partialCount.part[2].from);
    const InputSlot& partialSpacing = *g.Find(partial)->In("spacing");
    CHECK(partialSpacing.link.from == scalar && partialSpacing.link.output == 0);
    CHECK(!HasAdapter(partialSpacing));
}
