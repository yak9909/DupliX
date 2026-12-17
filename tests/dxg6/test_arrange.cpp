// Design 09 "自動の並べ方" (D53; plan docs/superpowers/plans/2026-12-17-arrange.md Task 1): ArrangeAdded.
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "dxg6/edit.h"
#include "dxg6/rack2.h"
#include "dxg6/viewparts.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

// every node 200 x 60; the geometry input's socket at 30, the others' at 50; the outputs' at 30
ArrangeLayout Layout()
{
    ArrangeLayout at;
    at.nodeBox = [](const Node& n) { return Box{n.x, n.y, n.x + 200, n.y + 60}; };
    at.inputY = [](const Node&, const std::string& input) { return input == "geometry" ? 30.0 : 50.0; };
    at.outputY = [](const Node&, int) { return 30.0; };
    at.margin = 40;
    return at;
}

uint32_t Id(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

void Put(Graph& g, uint32_t id, double x, double y) { MoveNode(g, id, x, y); }

bool At(const Graph& g, uint32_t id, double x, double y)
{
    const Node* n = g.Find(id);
    if (!n) return false;
    if (std::abs(n->x - x) > 0.5 || std::abs(n->y - y) > 0.5) {
        std::printf("   node %u (%s) at (%g, %g), wanted (%g, %g)\n", id, n->type.c_str(), n->x, n->y, x, y);
        return false;
    }
    return true;
}

// no two nodes of a view (all views: UINT32_MAX) closer than the margin
bool NoOverlap(const Graph& g, uint32_t view = UINT32_MAX)
{
    for (const Node& a : g.nodes)
        for (const Node& b : g.nodes)
            if (a.id < b.id && a.owner == b.owner && (view == UINT32_MAX || a.owner == view) &&a.x < b.x + 200 + 40 && b.x < a.x + 200 + 40 && a.y < b.y + 60 + 40 &&
                b.y < a.y + 60 + 40) {
                std::printf("   %s #%u (%g, %g) and %s #%u (%g, %g) overlap\n", a.type.c_str(), a.id, a.x, a.y, b.type.c_str(),
                            b.id, b.x, b.y);
                return false;
            }
    return true;
}

// grid (0,0) -> move (240,0) -> output (480,0)
Graph Chain()
{
    Graph g = Read("grid() |> move();");
    Put(g, Id(g, "grid"), 0, 0);
    Put(g, Id(g, "move"), 240, 0);
    Put(g, Id(g, "output"), 480, 0);
    return g;
}

// a rotate between grid and move (the rack's "+" before Move), placed
uint32_t InsertRotate(Graph& g)
{
    const Graph before = g;
    std::string why;
    const uint32_t r = RackAddUnit(g, 0, 0, 1, "rotate", &why);
    CHECK(r != 0);
    ArrangeAdded(g, NewNodes(before, g), Layout());
    return r;
}

// an Index (attr) at (x, y) wired into move's position.x
uint32_t IndexInto(Graph& g, double x, double y)
{
    const uint32_t a = AddNodeAt(g, "attr", x, y);
    g.Find(a)->text = "index";
    std::string why;
    CHECK(Connect(g, a, 0, Id(g, "move"), "position.x", &why));
    return a;
}

}  // namespace

TEST(arrange_insert_shifts_downstream)
{
    Graph g = Chain();
    const uint32_t r = InsertRotate(g);
    CHECK(At(g, r, 240, 0));
    CHECK(At(g, Id(g, "grid"), 0, 0));
    CHECK(At(g, Id(g, "move"), 480, 0));
    CHECK(At(g, Id(g, "output"), 720, 0));
}

TEST(arrange_keeps_room)
{
    Graph g = Chain();
    Put(g, Id(g, "move"), 700, 0);
    Put(g, Id(g, "output"), 940, 0);
    InsertRotate(g);
    CHECK(At(g, Id(g, "move"), 700, 0));
    CHECK(At(g, Id(g, "output"), 940, 0));
}

TEST(arrange_index_below_stays)
{
    Graph g = Chain();
    const uint32_t a = IndexInto(g, 0, 100);
    InsertRotate(g);
    CHECK(At(g, a, 0, 100));
}

TEST(arrange_overlap_moves_shortest)
{
    Graph g = Chain();
    const uint32_t a = IndexInto(g, 240, 50);
    InsertRotate(g);
    CHECK(At(g, a, 240, 100));
    CHECK(NoOverlap(g));
}

TEST(arrange_overlap_cascades)
{
    Graph g = Chain();
    const uint32_t a = IndexInto(g, 240, 50);
    const uint32_t b = AddNodeAt(g, "attr", 240, 150);
    g.Find(b)->text = "index";
    std::string why;
    CHECK(Connect(g, b, 0, Id(g, "move"), "position.y", &why));
    InsertRotate(g);
    CHECK(At(g, a, 240, 100));
    CHECK(At(g, b, 240, 200));
    CHECK(NoOverlap(g));
}

TEST(arrange_value_left_free)
{
    Graph g = Chain();
    Put(g, Id(g, "grid"), -400, 0);
    const Graph before = g;
    const uint32_t a = AddNodeAt(g, "attr", 0, 0);
    g.Find(a)->text = "index";
    std::string why;
    CHECK(Connect(g, a, 0, Id(g, "move"), "position", &why));
    ArrangeAdded(g, NewNodes(before, g), Layout());
    // left of move (240 - 40 - 200), its socket at move's position socket (0 + 50 - 30)
    CHECK(At(g, a, 0, 20));
}

TEST(arrange_value_blocked)
{
    Graph g = Chain();  // grid (0,0) is where the new node wants to go
    const Graph before = g;
    const uint32_t a = AddNodeAt(g, "attr", 0, 0);
    g.Find(a)->text = "index";
    std::string why;
    CHECK(Connect(g, a, 0, Id(g, "move"), "position", &why));
    ArrangeAdded(g, NewNodes(before, g), Layout());
    // x as grid's; y: wanted 20, up would be -100 (120 away), down 100 (80 away)
    CHECK(At(g, a, 0, 100));
    CHECK(At(g, Id(g, "grid"), 0, 0));
}

TEST(arrange_tie_prefers_down)
{
    Graph g = Chain();
    // grid where the socket's height wants the new node exactly in its middle: up and down the same distance
    Put(g, Id(g, "grid"), 0, 20);
    const Graph before = g;
    const uint32_t a = AddNodeAt(g, "attr", 0, 0);
    g.Find(a)->text = "index";
    std::string why;
    CHECK(Connect(g, a, 0, Id(g, "move"), "position", &why));
    ArrangeAdded(g, NewNodes(before, g), Layout());
    CHECK(At(g, a, 0, 120));
}

TEST(arrange_top_of_chain)
{
    Graph g = Chain();
    Put(g, Id(g, "grid"), 300, 0);
    Put(g, Id(g, "move"), 540, 0);
    Put(g, Id(g, "output"), 780, 0);
    const Graph before = g;
    std::string why;
    const uint32_t c = RackAddUnit(g, 0, 0, 0, "circle", &why);
    CHECK(c != 0);
    ArrangeAdded(g, NewNodes(before, g), Layout());
    CHECK(At(g, c, 60, 0));
    CHECK(At(g, Id(g, "grid"), 300, 0));
    CHECK(At(g, Id(g, "move"), 540, 0));
}

TEST(arrange_two_in_a_row)
{
    Graph g = Chain();
    const uint32_t move = Id(g, "move"), output = Id(g, "output");
    const Graph before = g;
    std::vector<Diag> errs, notes;
    CHECK(ApplyCode(g, "grid() |> rotate() |> scale() |> move();", &errs, &notes));
    // the code read again keeps move's and output's ids (their place in the chain)
    CHECK(g.Find(move) && g.Find(move)->type == "move" && g.Find(output) && g.Find(output)->type == "output");
    ArrangeAdded(g, NewNodes(before, g), Layout());
    CHECK(At(g, Id(g, "rotate"), 240, 0));
    CHECK(At(g, Id(g, "scale"), 480, 0));
    CHECK(At(g, move, 720, 0));
    CHECK(At(g, output, 960, 0));
}

TEST(arrange_new_lane)
{
    Graph g = Read("merge(grid(), circle());");
    const uint32_t m = Id(g, "merge");
    const Graph before = g;
    std::string why;
    CHECK(RackAddLane(g, m, &why));
    ArrangeAdded(g, NewNodes(before, g), Layout());
    double lowest = -1e9;
    for (const Node& n : before.nodes)
        if (n.owner == m) lowest = std::max(lowest, g.Find(n.id)->y + 60);
    for (uint32_t id : NewNodes(before, g))
        if (g.Find(id)->owner == m) CHECK(g.Find(id)->y >= lowest + 40);
    // (the lanes' nodes Read put on top of each other stay: only what overlaps a placed node moves)
}

TEST(arrange_views_separate)
{
    Graph g = Read("points(3) |> map(points(2) |> move());");
    const uint32_t m = Id(g, "map");
    // a body node right where the map's new unit goes: it is of another view and stays
    const Node* inner = g.Find(Id(g, "points", 1));
    CHECK(inner != nullptr);
    if (!inner) return;
    const uint32_t body = Id(g, "points", 0);
    Put(g, body, inner->x + 220, inner->y);
    const Graph before = g;
    std::string why;
    CHECK(RackAddUnit(g, m, 0, 1, "rotate", &why) != 0);
    ArrangeAdded(g, NewNodes(before, g), Layout());
    for (const Node& n : before.nodes)
        if (n.owner == 0) CHECK(At(g, n.id, n.x, n.y));
}

TEST(arrange_frame_joins)
{
    Graph g = Chain();
    const uint32_t f = JoinInFrame(g, {Id(g, "grid"), Id(g, "move")}, {});
    CHECK(f != 0);
    const uint32_t r = InsertRotate(g);
    CHECK(FrameOfNode(g, r) == f);
    Graph h = Chain();
    JoinInFrame(h, {Id(h, "grid")}, {});
    const uint32_t s = InsertRotate(h);
    CHECK(FrameOfNode(h, s) == 0);
}

TEST(arrange_moved_unit_placed)
{
    Graph g = Read("grid() |> rotate() |> move();");
    Put(g, Id(g, "grid"), 0, 0);
    Put(g, Id(g, "rotate"), 240, 0);
    Put(g, Id(g, "move"), 480, 0);
    Put(g, Id(g, "output"), 720, 0);
    const uint32_t move = Id(g, "move");
    std::string why;
    // move goes between grid and rotate
    CHECK(RackMoveUnit(g, 0, 0, 2, 0, 0, 1, &why));
    std::set<uint32_t> place = {move};
    ArrangeAdded(g, place, Layout());
    CHECK(At(g, move, 240, 0));
    CHECK(At(g, Id(g, "rotate"), 480, 0));
    CHECK(NoOverlap(g));
}
