// Plan F2 Task 1: frames and reroutes kept, tidied and carried; the frame operations, per view (design 09 "Frame と
// Reroute"). From tests/dxg5/test_viewparts.cpp, on the new core's graphs (ids, containers).
#include <algorithm>
#include <utility>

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

// grid |> scale, drawn: the ids of the three nodes
Graph Chain(uint32_t* grid, uint32_t* scale, uint32_t* out)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> scale(scale: vec(50, 50, 50));");
    *grid = TypeId(g, "grid"), *scale = TypeId(g, "scale"), *out = TypeId(g, "output");
    return g;
}

uint32_t AddVia(Graph& g, Link& link, double x = 120, double y = 80)
{
    const uint32_t id = NewViewId(g);
    g.reroutes.push_back({id, x, y, link.from, link.output, 0});
    link.via = id;
    return id;
}

uint32_t AddFrame(Graph& g, std::vector<uint32_t> nodes)
{
    Frame frame;
    frame.id = NewViewId(g);
    frame.nodes = std::move(nodes);
    g.frames.push_back(frame);
    return frame.id;
}

const FrameLayout kBoxes{[](const Node& n) { return Box{n.x, n.y, n.x + 50, n.y + 20}; }};

// grid |> map(rotate |> scale): the map and its two inner nodes (the scale's geometry comes from the rotate)
Graph InMap(uint32_t* map, uint32_t* rotate, uint32_t* scale)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)) |> scale(scale: vec(50, 50, 50)));");
    *map = TypeId(g, "map"), *rotate = TypeId(g, "rotate"), *scale = TypeId(g, "scale");
    return g;
}

}  // namespace

// ---- keeping and tidying ----

TEST(tidy_drops_unused_reroute)
{
    Graph g;
    const uint32_t node = AddNode(g, "points", 0, 0);
    const uint32_t root = NewViewId(g), leaf = NewViewId(g);
    g.reroutes = {{root, 0, 0, node, 0, 0}, {leaf, 0, 0, 0, 0, root}};
    CHECK(TidyViewParts(g));
    CHECK(g.reroutes.empty());
    CHECK(!TidyViewParts(g));
}

TEST(tidy_clears_via_of_other_source)
{
    Graph g;
    const uint32_t first = AddNode(g, "points", 0, 0);
    const uint32_t second = AddNode(g, "points", 0, 0);
    const uint32_t out = AddNode(g, "output", 0, 0);
    const uint32_t r = NewViewId(g);
    g.reroutes.push_back({r, 0, 0, first, 0, 0});
    Link& wire = g.Find(out)->In("geometry")->link;
    wire = {first, 0, r};
    CHECK(!TidyViewParts(g));
    wire.from = second;
    CHECK(TidyViewParts(g));
    CHECK(wire.from == second && wire.output == 0 && wire.via == 0);
    CHECK(g.reroutes.empty());
}

TEST(tidy_drops_empty_frame_and_reparents)
{
    Graph g;
    const uint32_t node = AddNode(g, "points", 0, 0);
    Frame parent, child;
    parent.id = NewViewId(g);
    child.id = NewViewId(g);
    child.parent = parent.id;
    child.nodes = {node};
    g.frames = {parent, child};
    CHECK(!TidyViewParts(g));
    g.nodes.clear();
    CHECK(TidyViewParts(g));
    CHECK(g.frames.empty());
}

TEST(tidy_drops_missing_members)
{
    Graph g;
    const uint32_t node = AddNode(g, "points", 0, 0);
    Frame f;
    f.id = NewViewId(g);
    f.nodes = {900, node};
    f.parent = 901;
    f.reroutes = {902};
    g.frames.push_back(f);
    CHECK(TidyViewParts(g));
    const Frame* ff = g.FindFrame(f.id);
    CHECK(ff && ff->nodes == std::vector<uint32_t>{node} && !ff->parent && ff->reroutes.empty());
    CHECK(FrameOfNode(g, 900) == 0 && FrameOfReroute(g, 902) == 0);
    CHECK(!TidyViewParts(g));
}

TEST(tidy_frame_cycles)
{
    // an empty frame its own parent, two empty frames each other's: gone
    Graph g;
    Frame self;
    self.id = NewViewId(g);
    self.parent = self.id;
    Frame x, y;
    x.id = NewViewId(g), y.id = NewViewId(g);
    x.parent = y.id, y.parent = x.id;
    g.frames = {self, x, y};
    CHECK(TidyViewParts(g));
    CHECK(g.frames.empty());
    // a cycle with members: broken, the members kept
    Graph h;
    const uint32_t a = AddNode(h, "points", 0, 0), b = AddNode(h, "points", 0, 0), c = AddNode(h, "points", 0, 0);
    const uint32_t tail = AddFrame(h, {a}), fx = AddFrame(h, {b}), fy = AddFrame(h, {c});
    h.FindFrame(tail)->parent = fx, h.FindFrame(fx)->parent = fy, h.FindFrame(fy)->parent = fx;
    CHECK(TidyViewParts(h));
    CHECK(h.frames.size() == 3);
    CHECK(FrameOfNode(h, a) == tail && FrameOfNode(h, b) == fx && FrameOfNode(h, c) == fy);
    CHECK(h.FindFrame(tail)->parent == fx && h.FindFrame(fx)->parent == fy && h.FindFrame(fy)->parent == 0);
    CHECK(!TidyViewParts(h));
}

TEST(tidy_drops_broken_and_cyclic_reroutes)
{
    Graph g;
    const uint32_t grid = AddNode(g, "points", 0, 0);
    const uint32_t out = AddNode(g, "output", 0, 0);
    g.reroutes = {{3000, 0, 0, 0, 0, 3001}, {3001, 0, 0, 0, 0, 3000}, {3002, 0, 0, 99, 0, 0}, {3003, 0, 0, 0, 0, 99}};
    g.Find(out)->In("geometry")->link = {grid, 0, 3000};
    CHECK(TidyViewParts(g));
    CHECK(g.Find(out)->In("geometry")->link.from == grid && g.Find(out)->In("geometry")->link.via == 0);
    CHECK(g.reroutes.empty());
    uint32_t node = 99;
    int output = 99;
    RerouteRoot(g, 3000, &node, &output);
    CHECK(node == 0 && output == 0);
}

TEST(parse_tidies_view_parts)
{
    Graph g;
    const uint32_t node = AddNode(g, "points", 0, 0);
    Frame empty;
    empty.id = NewViewId(g);
    g.frames.push_back(empty);
    AddFrame(g, {node});
    g.reroutes.push_back({NewViewId(g), 0, 0, node, 0, 0});  // no wire passes it
    Graph back;
    CHECK(Parse(Serialize(g), &back));
    CHECK(back.frames.size() == 1 && back.reroutes.empty());
}

// ---- frames ----

TEST(join_makes_frame)
{
    Graph g;
    const uint32_t a = AddNode(g, "points", 0, 0);
    const uint32_t b = AddNode(g, "points", 100, 0);
    CHECK(JoinInFrame(g, {}, {}) == 0 && g.frames.empty());
    const uint32_t id = JoinInFrame(g, {a, b}, {});
    const Frame* frame = g.FindFrame(id);
    CHECK(id != 0 && g.frames.size() == 1);
    CHECK(frame && frame->parent == 0 && frame->name == "Frame");
    CHECK((frame && frame->nodes == std::vector<uint32_t>{a, b}));
    CHECK(RenameFrame(g, id, "Geometry"));
    CHECK(g.FindFrame(id)->name == "Geometry");
    CHECK(RenameFrame(g, id, ""));
    CHECK(g.FindFrame(id)->name == "Frame");
}

TEST(join_moves_out_of_old_frame)
{
    uint32_t a, b, c;
    Graph g = Chain(&a, &b, &c);
    Link& wire = g.Find(b)->In("geometry")->link;
    const uint32_t via = AddVia(g, wire);
    const uint32_t old = AddFrame(g, {a, b});
    g.FindFrame(old)->reroutes = {via};

    const uint32_t id = JoinInFrame(g, {a, c}, {via});
    const Frame* frame = g.FindFrame(id);
    const Frame* previous = g.FindFrame(old);
    CHECK(frame && frame->parent == 0);
    CHECK((frame && frame->nodes == std::vector<uint32_t>{a, c}));
    CHECK(frame && frame->reroutes == std::vector<uint32_t>{via});
    CHECK(previous && previous->nodes == std::vector<uint32_t>{b} && previous->reroutes.empty());
    CHECK(g.Find(b)->In("geometry")->link.via == via && g.FindReroute(via));
}

TEST(join_parent_is_innermost_common)
{
    for (bool childFirst : {false, true}) {
        Graph g;
        const uint32_t a = AddNode(g, "points", 0, 0);
        const uint32_t b = AddNode(g, "points", 100, 0);
        const uint32_t outer = AddFrame(g, {});
        const uint32_t parent = AddFrame(g, {b});
        const uint32_t child = AddFrame(g, {a});
        g.FindFrame(parent)->parent = outer;
        g.FindFrame(child)->parent = parent;
        if (childFirst) std::swap(g.frames.front(), g.frames.back());

        const Frame* frame = g.FindFrame(JoinInFrame(g, {a, b}, {}));
        CHECK(frame && frame->parent == parent);
        CHECK(!g.FindFrame(child));
        CHECK(g.FindFrame(parent) && g.FindFrame(outer));
    }
}

TEST(remove_frame_keeps_contents)
{
    uint32_t a, b, out;
    Graph g = Chain(&a, &b, &out);
    const uint32_t via = AddVia(g, g.Find(b)->In("geometry")->link);
    const uint32_t parent = AddFrame(g, {});
    const uint32_t removed = AddFrame(g, {a});
    const uint32_t child = AddFrame(g, {b});
    g.FindFrame(removed)->parent = parent;
    g.FindFrame(removed)->reroutes = {via};
    g.FindFrame(child)->parent = removed;

    CHECK(RemoveFrame(g, removed));
    CHECK(!g.FindFrame(removed));
    CHECK(FrameOfNode(g, a) == parent && FrameOfReroute(g, via) == parent);
    CHECK(g.FindFrame(child) && g.FindFrame(child)->parent == parent);
    CHECK(FrameOfNode(g, b) == child && g.Find(b)->In("geometry")->link.via == via);
    CHECK(!RemoveFrame(g, removed));
}

TEST(remove_from_frame_to_parent)
{
    for (bool childFirst : {false, true}) {
        uint32_t a, b, out;
        Graph g = Chain(&a, &b, &out);
        const uint32_t via = AddVia(g, g.Find(b)->In("geometry")->link);
        const uint32_t parent = AddFrame(g, {b});
        const uint32_t child = AddFrame(g, {a});
        g.FindFrame(child)->parent = parent;
        g.FindFrame(child)->reroutes = {via};
        if (childFirst) std::swap(g.frames.front(), g.frames.back());

        CHECK(RemoveFromFrame(g, {a, b}, {via}));
        CHECK(g.frames.size() == 1 && !g.FindFrame(child));
        CHECK(FrameOfNode(g, a) == parent && FrameOfReroute(g, via) == parent);
        CHECK(FrameOfNode(g, b) == 0 && g.Find(b)->In("geometry")->link.via == via);
        CHECK(!RemoveFromFrame(g, {b}, {}));
    }
}

TEST(frame_box_from_contents)
{
    Graph g;
    const uint32_t a = AddNode(g, "points", -20, 40);
    const uint32_t b = AddNode(g, "points", 100, -30);
    const uint32_t frame = AddFrame(g, {a, b});
    const Box nodes = FrameBox(g, frame, kBoxes);
    CHECK(nodes.l == -32 && nodes.t == -64 && nodes.r == 162 && nodes.b == 72);

    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 180, 80});
    g.FindFrame(frame)->reroutes = {via};
    const Box withReroute = FrameBox(g, frame, kBoxes);
    CHECK(withReroute.l == -32 && withReroute.t == -64 && withReroute.r == 198 && withReroute.b == 98);
}

TEST(move_frame_moves_nested)
{
    Graph g;
    const uint32_t a = AddNode(g, "points", 20, 30);
    const uint32_t outside = AddNode(g, "points", 50, 60);
    const uint32_t via = NewViewId(g);
    g.reroutes.push_back({via, 40, 50});
    const uint32_t parent = AddFrame(g, {});
    const uint32_t child = AddFrame(g, {a});
    g.FindFrame(child)->parent = parent;
    g.FindFrame(child)->reroutes = {via};

    CHECK(MoveFrame(g, parent, 10, 5));
    CHECK(g.Find(a)->x == 30 && g.Find(a)->y == 35);
    CHECK(g.FindReroute(via)->x == 50 && g.FindReroute(via)->y == 55);
    CHECK(g.Find(outside)->x == 50 && g.Find(outside)->y == 60);
}

TEST(frame_at_innermost)
{
    Graph g;
    const uint32_t a = AddNode(g, "points", 20, 30);
    const uint32_t parent = AddFrame(g, {});
    const uint32_t child = AddFrame(g, {a});
    g.FindFrame(child)->parent = parent;
    for (bool childFirst : {false, true}) {
        if (childFirst) std::swap(g.frames.front(), g.frames.back());
        const Box box = FrameBox(g, parent, kBoxes);
        CHECK(box.l == -4 && box.t == -38 && box.r == 94 && box.b == 74);
        CHECK(FrameAt(g, {30, 40}, kBoxes) == child);
        CHECK(FrameAt(g, {30, -20}, kBoxes) == parent);
        CHECK(FrameAt(g, {200, 200}, kBoxes) == 0);
    }
}

TEST(attach_to_frame_membership)
{
    Graph g;
    const uint32_t loose = AddNode(g, "points", 0, 0);
    const uint32_t nested = AddNode(g, "points", 40, 40);
    const uint32_t anchor = AddNode(g, "points", 100, 80);
    const uint32_t otherNode = AddNode(g, "points", 200, 80);
    const uint32_t parent = AddFrame(g, {nested});
    const uint32_t child = AddFrame(g, {anchor});
    const uint32_t other = AddFrame(g, {otherNode});
    g.FindFrame(child)->parent = parent;

    CHECK(CanAttachToFrame(g, loose, parent));
    CHECK(AttachToFrame(g, {loose, loose}, parent));
    CHECK(FrameOfNode(g, loose) == parent);
    CHECK(g.FindFrame(parent)->nodes.size() == 2);
    CHECK(!CanAttachToFrame(g, loose, parent));
    CHECK(!AttachToFrame(g, {loose}, parent));
    CHECK(CanAttachToFrame(g, nested, child));
    CHECK(AttachToFrame(g, {nested}, child));
    CHECK(FrameOfNode(g, nested) == child);
    CHECK(!AttachToFrame(g, {nested}, other));
    CHECK(!AttachToFrame(g, {nested}, parent));
    CHECK(FrameOfNode(g, nested) == child);
    CHECK(!CanAttachToFrame(g, parent, child));
    CHECK(!AttachToFrame(g, {parent, child}, child));
    CHECK(AttachToFrame(g, {other}, child));
    CHECK(g.FindFrame(other)->parent == child);
    CHECK(g.Find(nested)->x == 40 && g.Find(nested)->y == 40);
}

TEST(attach_reroute_to_frame)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t parent = AddFrame(g, {grid});
    const uint32_t child = AddFrame(g, {scale});
    g.FindFrame(child)->parent = parent;

    CHECK(FrameOfReroute(g, via) == 0);
    CHECK(AttachToFrame(g, {via}, parent));
    CHECK(FrameOfReroute(g, via) == parent);
    CHECK(AttachToFrame(g, {via}, child));
    CHECK(g.FindFrame(parent)->reroutes.empty());
    CHECK(g.FindFrame(child)->reroutes == std::vector<uint32_t>{via});
    CHECK(!AttachToFrame(g, {via}, child));
    CHECK(!AttachToFrame(g, {via}, parent));
    CHECK(FrameOfReroute(g, via) == child);
    CHECK(g.Find(scale)->In("geometry")->link.via == via);
}

TEST(detach_from_frames_to_root)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t parent = AddFrame(g, {grid});
    const uint32_t inner = AddFrame(g, {scale});
    const uint32_t child = AddFrame(g, {out});
    g.FindFrame(inner)->parent = parent;
    g.FindFrame(inner)->reroutes = {via};
    g.FindFrame(child)->parent = inner;

    CHECK(DetachFromFrames(g, {scale, via, child}));
    CHECK(FrameOfNode(g, scale) == 0);
    CHECK(FrameOfReroute(g, via) == 0);
    CHECK(g.FindFrame(child) && g.FindFrame(child)->parent == 0);
    CHECK(FrameOfNode(g, out) == child);
    CHECK(FrameOfNode(g, grid) == parent);
    CHECK(!g.FindFrame(inner));
    CHECK(g.Find(scale)->In("geometry")->link.via == via && g.FindReroute(via));
    CHECK(!DetachFromFrames(g, {scale, via, child}));
}

TEST(frame_to_attach_uses_draw_order_and_skips_selection)
{
    Graph g;
    const uint32_t a = AddNode(g, "points", 20, 30);
    const uint32_t b = AddNode(g, "points", 20, 30);
    const uint32_t child = AddFrame(g, {a});
    const uint32_t parent = AddFrame(g, {});
    const uint32_t overlay = AddFrame(g, {b});
    g.FindFrame(child)->parent = parent;

    CHECK(FrameToAttach(g, {30, 40}, kBoxes, {}) == child);
    CHECK(FrameToAttach(g, {30, 40}, kBoxes, {child}) == overlay);
    CHECK(FrameToAttach(g, {30, 40}, kBoxes, {child, overlay}) == parent);
    CHECK(FrameToAttach(g, {30, 40}, kBoxes, {child, overlay, parent}) == 0);
    CHECK(FrameToAttach(g, {200, 200}, kBoxes, {}) == 0);
}

// ---- edits keep the view parts tidy ----

TEST(connect_replaces_via)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t other = AddNodeAt(g, "points", 0, 0);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    CHECK(Connect(g, other, 0, scale, "geometry", nullptr));
    CHECK(g.Find(scale)->In("geometry")->link.from == other && g.Find(scale)->In("geometry")->link.via == 0);
    CHECK(!g.FindReroute(via));

    CHECK(LinkMacro(g, scale, "scale.x", false, 1));
    CHECK(LinkMacro(g, scale, "scale.y", false, 1));
    const uint32_t x = AddVia(g, g.Find(scale)->In("scale")->part[0]);
    const uint32_t y = AddVia(g, g.Find(scale)->In("scale")->part[1]);
    const uint32_t vector = AddNodeAt(g, "combine_xyz", 0, 0);
    CHECK(Connect(g, vector, 0, scale, "scale", nullptr));
    const InputSlot* s = g.Find(scale)->In("scale");
    CHECK(s->link.from == vector && s->link.via == 0 && !HasAdapter(*s));
    CHECK(!g.FindReroute(x) && !g.FindReroute(y));
}

TEST(disconnect_drops_reroute)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    CHECK(Disconnect(g, scale, "geometry"));
    CHECK(!g.Find(scale)->In("geometry")->link.via && !g.FindReroute(via));
}

TEST(remove_node_drops_its_reroutes)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {grid, scale});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(RemoveNode(g, grid));
    CHECK(!g.FindReroute(via));
    const Frame* kept = g.FindFrame(frame);
    CHECK(kept && kept->nodes == std::vector<uint32_t>{scale} && kept->reroutes.empty());
}

TEST(formula_output_reorder_clears_via)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    CHECK(SetFormula(g, expr, "p = (x: 1, y: 2)", nullptr));
    Link& wire = g.Find(scale)->In("scale")->part[0];
    wire = {expr, 0};
    const uint32_t via = AddVia(g, wire);
    CHECK(SetFormula(g, expr, "p = (y: 2, x: 1)", nullptr));
    const Link& now = g.Find(scale)->In("scale")->part[0];
    CHECK(now.from == expr && now.output == 1 && now.via == 0);
    CHECK(!g.FindReroute(via));
}

// ---- reading the code again (design 09 "コードを読み直したとき") ----

TEST(code_reapply_keeps_parts)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {grid, scale});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(ApplyCode(g, GraphToCode(g), nullptr, nullptr));
    const Frame* kept = g.FindFrame(frame);
    CHECK((kept && kept->nodes == std::vector<uint32_t>{grid, scale} && kept->reroutes == std::vector<uint32_t>{via}));
    const Reroute* reroute = g.FindReroute(via);
    CHECK(reroute && reroute->fromNode == grid && reroute->x == 120 && reroute->y == 80);
    CHECK(g.Find(scale)->In("geometry")->link.via == via);
}

TEST(code_reapply_drops_gone)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t gone = AddFrame(g, {grid});
    const uint32_t kept = AddFrame(g, {scale});
    // grid and scale do not match (another upstream: 05 "ノードの位置"), so their frames and the reroute go
    CHECK(ApplyCode(g, "circle(count: 3) |> fade(opacity: 50);", nullptr, nullptr));
    CHECK(!g.Find(grid) && !g.Find(scale) && !g.FindFrame(gone) && !g.FindFrame(kept) && !g.FindReroute(via));
    CHECK(g.frames.empty() && g.reroutes.empty());
    // new ids do not take the old view parts' ids
    for (const Node& n : g.nodes) CHECK(n.id != via && n.id != gone && n.id != kept);
}

TEST(code_text_unchanged_by_parts)
{
    uint32_t grid, scale, out;
    Graph g = Chain(&grid, &scale, &out);
    const std::string code = GraphToCode(g);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {grid, scale});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(GraphToCode(g) == code);
}

// ---- views (containers) ----

TEST(view_of_parts)
{
    uint32_t map, rotate, scale;
    Graph g = InMap(&map, &rotate, &scale);
    const uint32_t grid = TypeId(g, "grid");
    CHECK(map && rotate && scale && g.Find(scale)->In("geometry")->link.from == rotate);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t inside = AddFrame(g, {rotate});
    const uint32_t body = AddFrame(g, {grid});
    CHECK(ViewOf(g, rotate) == map && ViewOf(g, via) == map && ViewOf(g, inside) == map);
    CHECK(ViewOf(g, grid) == 0 && ViewOf(g, body) == 0 && ViewOf(g, map) == 0);
    // a frame holding only a child frame takes the child's view
    Frame outer;
    outer.id = NewViewId(g);
    g.frames.push_back(outer);
    g.FindFrame(inside)->parent = outer.id;
    CHECK(ViewOf(g, outer.id) == map);
}

TEST(remove_container_tidies_its_view_parts)
{
    uint32_t map, rotate, scale;
    Graph g = InMap(&map, &rotate, &scale);
    const uint32_t via = AddVia(g, g.Find(scale)->In("geometry")->link);
    const uint32_t frame = AddFrame(g, {rotate});
    g.FindFrame(frame)->reroutes = {via};
    CHECK(RemoveNode(g, map));
    CHECK(g.frames.empty() && g.reroutes.empty());
}

TEST(join_keeps_one_view)
{
    uint32_t map, rotate, scale;
    Graph g = InMap(&map, &rotate, &scale);
    const uint32_t grid = TypeId(g, "grid");
    const uint32_t frame = JoinInFrame(g, {grid, rotate}, {});
    CHECK(frame && g.FindFrame(frame)->nodes == std::vector<uint32_t>{grid});
    CHECK(!CanAttachToFrame(g, rotate, frame));
    CHECK(!AttachToFrame(g, {rotate}, frame));
    const uint32_t inner = JoinInFrame(g, {rotate, grid, scale}, {});
    CHECK((inner && g.FindFrame(inner)->nodes == std::vector<uint32_t>{rotate, scale}));
}

TEST(frames_in_draw_order_by_view)
{
    uint32_t map, rotate, scale;
    Graph g = InMap(&map, &rotate, &scale);
    const uint32_t grid = TypeId(g, "grid");
    g.Find(grid)->x = 20, g.Find(grid)->y = 30;
    g.Find(rotate)->x = 20, g.Find(rotate)->y = 30;
    const uint32_t body = AddFrame(g, {grid});
    const uint32_t inside = AddFrame(g, {rotate});
    const auto bodyOrder = FramesInDrawOrder(g);
    const auto insideOrder = FramesInDrawOrder(g, map);
    CHECK(bodyOrder.size() == 1 && bodyOrder[0]->id == body);
    CHECK(insideOrder.size() == 1 && insideOrder[0]->id == inside);
    FrameLayout in = kBoxes;
    in.view = map;
    CHECK(FrameAt(g, {30, 40}, kBoxes) == body && FrameAt(g, {30, 40}, in) == inside);
    CHECK(FrameToAttach(g, {30, 40}, kBoxes, {}) == body && FrameToAttach(g, {30, 40}, in, {}) == inside);
}
