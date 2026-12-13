// Plan F4d: rack edits (design 08 "操作", "入れ子のラック", "グループ"): add, remove and move units, a Merge unit's lanes,
// group up to here, Make Local Copy.
#include <algorithm>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

// the code of `src` as the printer writes it
std::string Code(const std::string& src) { return GraphToCode(Read(src)); }

bool Rereads(const Graph& g)
{
    Graph out;
    std::vector<Diag> errors, notes;
    return CodeToGraph(GraphToCode(g), Graph(), &out, &errors, &notes);
}

bool Has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

}  // namespace

TEST(rack_add_units)
{
    Graph g = Read("grid();");
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 2, "rotate", &why) != 0);
    CHECK(GraphToCode(g) == Code("grid() |> rotate();"));
    CHECK(RackAddUnit(g, 0, 0, 1, "circle", &why) != 0);
    CHECK(GraphToCode(g) == Code("circle() |> grid() |> rotate();"));
    CHECK(RackAddUnit(g, 0, 0, 4, "merge", &why) != 0);
    CHECK(GraphToCode(g) == Code("circle() |> grid() |> rotate() |> merge(ident, ident);"));
    Graph m = Read("grid();");
    CHECK(RackAddUnit(m, 0, 0, 2, "map", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate());"));
    CHECK(RackAddUnit(m, 0, 0, 3, "iterate", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate()) |> iterate(count: 2, move());"));
    CHECK(RackAddUnit(m, 0, 0, 4, "set_attr", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate()) |> iterate(count: 2, move()) |> @{ };"));
    // a Pick Layer, a Set Layer, Layers on a lane
    Graph p = Read("merge(layer[0], layer[1]) |> grid() |> merge(ident, circle());");
    CHECK(RackAddUnit(p, 0, 0, 2, "pick_layer", &why) != 0);
    CHECK(RackAddUnit(p, 0, 0, 4, "set_layer", &why) != 0);
    CHECK(GraphToCode(p) == Code("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\"))"
                                 " |> merge(ident, circle()) |> set_layer(index_table(\"0\"));"));
    CHECK(RackAddUnit(p, TypeId(p, "merge", 1), 1, 0, "layers", &why) != 0);
    CHECK(Rereads(p));
    CHECK(GraphToCode(p).find("layer |> circle()") != std::string::npos);
}

TEST(rack_add_kinds)
{
    const Graph g = Read("grid() |> merge(ident, circle()) |> rotate();");
    CHECK(RackAddKinds(g, 0, 0, 0).empty());
    const auto mid = RackAddKinds(g, 0, 0, 2);
    CHECK(Has(mid, "rotate") && Has(mid, "grid") && Has(mid, "merge") && Has(mid, "map") && !Has(mid, "set_layer"));
    CHECK(!Has(mid, "pick_layer") && !Has(mid, "layers"));
    CHECK(Has(RackAddKinds(g, 0, 0, 4), "set_layer"));
    CHECK(Has(RackAddKinds(g, TypeId(g, "merge"), 0, 0), "layers"));
    const Graph p = Read("merge(layer[0], layer[1]) |> grid();");
    CHECK(Has(RackAddKinds(p, 0, 0, 2), "pick_layer"));
    const Graph u = Read("ring = (count: 6) => circle(count: count);\ngrid();");
    CHECK(Has(RackAddKinds(u, 0, 0, 2), "ring"));
}

TEST(rack_add_refuses)
{
    Graph g = Read("grid() |> rotate();");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 0, "rotate", &why) == 0 && !why.empty());
    CHECK(RackAddUnit(g, 0, 0, 2, "nope", &why) == 0);
    CHECK(RackAddUnit(g, 0, 0, 3, "set_layer", &why) == 0);
    CHECK(RackAddUnit(g, 0, 0, 3, "pick_layer", &why) == 0);
    CHECK(RackAddUnit(g, 0, 0, 1, "layers", &why) == 0);
    CHECK(GraphToCode(g) == before);
}

TEST(rack_remove_units)
{
    Graph g = Read("grid() |> rotate();");
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 2, &why));
    CHECK(GraphToCode(g) == Code("grid();"));
    Graph m = Read("grid() |> merge(rotate(), circle() |> move()) |> fade();");
    CHECK(RackRemoveUnit(m, 0, 0, 2, &why));
    CHECK(GraphToCode(m) == Code("grid() |> fade();"));
    CHECK(TypeId(m, "move") == 0 && TypeId(m, "circle") == 0);
    // refused: the body's Layers, a text unit, the last unit of a Map
    Graph r = Read("grid() |> place(template: circle()) |> map(rotate());");
    const std::string before = GraphToCode(r);
    CHECK(!RackRemoveUnit(r, 0, 0, 0, &why));
    CHECK(!RackRemoveUnit(r, 0, 0, 2, &why));
    CHECK(!RackRemoveUnit(r, TypeId(r, "map"), 0, 0, &why));
    CHECK(GraphToCode(r) == before);
    // a lane's Layers goes: the lane takes what comes from above
    Graph l = Read("grid() |> merge(layer[0] |> points(2), ident);");
    CHECK(RackRemoveUnit(l, TypeId(l, "merge"), 0, 0, &why));
    CHECK(GraphToCode(l) == Code("grid() |> merge(points(2), ident);"));
}

TEST(rack_remove_drops_lone_values)
{
    Graph g = Read("grid() |> rotate() |> move();");
    CHECK(LinkMacro(g, TypeId(g, "rotate"), "rotation.z", false, 3));
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 2, &why));
    CHECK(TypeId(g, "macro") == 0);
    Graph s = Read("grid() |> rotate() |> move();");
    CHECK(LinkMacro(s, TypeId(s, "rotate"), "rotation.z", false, 3));
    CHECK(LinkMacro(s, TypeId(s, "move"), "position.x", false, 3));
    CHECK(RackRemoveUnit(s, 0, 0, 2, &why));
    CHECK(TypeId(s, "macro") != 0);
    Graph e = Read("a = 30;\ngrid() |> fade(opacity: a);");
    CHECK(RackRemoveUnit(e, 0, 0, 2, &why));
    CHECK(TypeId(e, "expr") != 0);
}

TEST(rack_edits_keep_lane_results)
{
    Graph g = Read("grid() |> merge(rotate(), ident) |> fade();");
    const uint32_t m = TypeId(g, "merge");
    std::string why;
    CHECK(RackAddUnit(g, m, 0, 1, "move", &why) != 0);
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> merge(rotate() |> move(), ident) |> fade();"));
    CHECK(RackRemoveUnit(g, m, 0, 0, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> merge(move(), ident) |> fade();"));
    Graph p = Read("grid() |> map(rotate());");
    CHECK(RackAddUnit(p, TypeId(p, "map"), 0, 1, "points", &why) != 0);
    CHECK(Rereads(p) && GraphToCode(p) == Code("grid() |> map(rotate() |> points());"));
    CHECK(RackAddUnit(p, TypeId(p, "map"), 0, 0, "fade", &why) != 0);
    CHECK(Rereads(p) && GraphToCode(p) == Code("grid() |> map(fade() |> rotate() |> points());"));
}

// ---- drag (Task 3) ----

TEST(rack_move_in_chain)
{
    Graph g = Read("grid() |> rotate() |> move() |> fade();");
    std::string why;
    CHECK(!RackCanDrop(g, 0, 0, 2, 0, 0, 2) && !RackCanDrop(g, 0, 0, 2, 0, 0, 3));
    CHECK(RackCanDrop(g, 0, 0, 4, 0, 0, 2));
    CHECK(RackMoveUnit(g, 0, 0, 4, 0, 0, 2, &why));
    CHECK(GraphToCode(g) == Code("grid() |> fade() |> rotate() |> move();"));
    CHECK(RackMoveUnit(g, 0, 0, 2, 0, 0, 5, &why));
    CHECK(GraphToCode(g) == Code("grid() |> rotate() |> move() |> fade();"));
}

TEST(rack_move_keeps_arguments)
{
    Graph g = Read("grid(count_x: 3) |> rotate(rotation: vec(0, 0, 10)) |> move(position: vec(5, 0, 0))"
                   " |> fade(opacity: 50) |> scale(scale: vec(50, 50, 50));");
    std::vector<std::pair<uint32_t, std::string>> calls;
    for (const Node& n : g.nodes)
        if (n.type != "output") calls.push_back({n.id, UnitCode(g, n.id)});
    std::string why;
    CHECK(RackMoveUnit(g, 0, 0, 5, 0, 0, 2, &why));
    CHECK(RackMoveUnit(g, 0, 0, 5, 0, 0, 2, &why));
    CHECK(RackMoveUnit(g, 0, 0, 4, 0, 0, 6, &why));
    CHECK(RackMoveUnit(g, 0, 0, 1, 0, 0, 4, &why));
    for (const auto& [id, code] : calls) CHECK(UnitCode(g, id) == code);
}

TEST(rack_move_into_and_out_of_containers)
{
    Graph g = Read("grid() |> rotate() |> map(move()) |> merge(ident, circle());");
    std::string why;
    const uint32_t map = TypeId(g, "map"), merge = TypeId(g, "merge");
    CHECK(RackMoveUnit(g, 0, 0, 2, map, 0, 1, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move() |> rotate()) |> merge(ident, circle());"));
    CHECK(RackMoveUnit(g, map, 0, 1, merge, 1, 0, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move()) |> merge(ident, rotate() |> circle());"));
    CHECK(RackMoveUnit(g, merge, 1, 0, 0, 0, 4, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move()) |> merge(ident, circle()) |> rotate();"));
}

TEST(rack_move_across_containers)
{
    // a value from the body goes into a container; one from inside a container does not come out
    Graph g = Read("grid() |> rotate() |> map(move());");
    CHECK(LinkMacro(g, TypeId(g, "rotate"), "rotation.z", false, 3));
    std::string why;
    CHECK(RackMoveUnit(g, 0, 0, 2, TypeId(g, "map"), 0, 1, &why));
    CHECK(Rereads(g));
    Graph h = Read("grid() |> map(move() |> fade());");
    const uint32_t map = TypeId(h, "map");
    CHECK(LinkMacro(h, TypeId(h, "move"), "position.x", false, 3));
    const std::string before = GraphToCode(h);
    CHECK(!RackCanDrop(h, map, 0, 0, 0, 0, 3));
    CHECK(!RackMoveUnit(h, map, 0, 0, 0, 0, 3, &why) && !why.empty());
    CHECK(GraphToCode(h) == before);
}

TEST(rack_move_refuses)
{
    Graph g = Read("grid() |> place(template: circle()) |> rotate() |> map(move() |> fade());");
    const std::string before = GraphToCode(g);
    std::string why;
    const uint32_t map = TypeId(g, "map");
    CHECK(!RackMoveUnit(g, 0, 0, 0, 0, 0, 3, &why));     // the Layers
    CHECK(!RackMoveUnit(g, 0, 0, 2, 0, 0, 4, &why));     // a text unit
    CHECK(!RackMoveUnit(g, 0, 0, 4, map, 0, 1, &why));   // a Map into itself
    CHECK(!RackMoveUnit(g, 0, 0, 3, 0, 0, 0, &why));     // above the Layers
    CHECK(GraphToCode(g) == before);
}

// ---- a Merge unit's lanes (Task 4) ----

TEST(rack_lanes_add_remove)
{
    Graph g = Read("grid() |> merge(ident, circle(count: 3));");
    const uint32_t m = TypeId(g, "merge");
    std::string why;
    CHECK(RackAddLane(g, m, &why));
    CHECK(GraphToCode(g) == Code("grid() |> merge(ident, circle(count: 3), ident);"));
    CHECK(RackRemoveLane(g, m, 1, &why));
    CHECK(GraphToCode(g) == Code("grid() |> merge(ident, ident);"));
    CHECK(!RackRemoveLane(g, m, 0, &why) && !why.empty());
    Graph l = Read("merge(layer[0], layer[1]) |> grid();");
    const std::string before = GraphToCode(l);
    CHECK(!RackAddLane(l, TypeId(l, "merge"), &why) && !RackDuplicateLane(l, TypeId(l, "merge"), 0, &why));
    CHECK(GraphToCode(l) == before);
}

TEST(rack_duplicate_lane)
{
    Graph g = Read("grid() |> merge(ident, circle(count: 3) |> rotate(rotation: vec(0, 0, 10)));");
    std::string why;
    CHECK(RackDuplicateLane(g, TypeId(g, "merge"), 1, &why));
    CHECK(GraphToCode(g) == Code("grid() |> merge(ident, circle(count: 3) |> rotate(rotation: vec(0, 0, 10)),"
                                 " circle(count: 3) |> rotate(rotation: vec(0, 0, 10)));"));
    Graph n = Read("grid() |> merge(map(rotate()), ident);");
    CHECK(RackDuplicateLane(n, TypeId(n, "merge"), 0, &why));
    CHECK(Rereads(n) && GraphToCode(n) == Code("grid() |> merge(map(rotate()), map(rotate()), ident);"));
}

TEST(rack_duplicate_lane_same_picture)
{
    Graph g = Read("grid(count_x: 2, count_y: 1) |> merge(ident, circle(count: 3) |> @{ @x = @x + random(seed: 3) * 50 });");
    const auto before = Run(GraphToCode(g));
    std::string why;
    CHECK(RackDuplicateLane(g, TypeId(g, "merge"), 1, &why));
    const auto after = Run(GraphToCode(g));
    CHECK(after.size() == before.size() + 6);
    // every copy of the duplicated lane lies on one of the original lane's
    int matched = 0;
    for (const auto& a : after)
        for (const auto& b : before)
            if (a.pos[0] == b.pos[0] && a.pos[1] == b.pos[1] && a.pos[2] == b.pos[2]) {
                matched++;
                break;
            }
    CHECK(matched == (int)after.size());
}
