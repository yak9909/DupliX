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
