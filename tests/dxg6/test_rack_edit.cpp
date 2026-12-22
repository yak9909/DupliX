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
    CHECK(RackAddUnit(g, 0, 0, 1, "rotate", &why) != 0);
    CHECK(GraphToCode(g) == Code("grid() |> rotate();"));
    CHECK(RackAddUnit(g, 0, 0, 0, "circle", &why) != 0);  // the top of a body with no Layer (D51)
    CHECK(GraphToCode(g) == Code("circle() |> grid() |> rotate();"));
    CHECK(RackAddUnit(g, 0, 0, 3, "merge", &why) != 0);
    CHECK(GraphToCode(g) == Code("circle() |> grid() |> rotate() |> merge(ident, ident);"));
    Graph m = Read("grid();");
    CHECK(RackAddUnit(m, 0, 0, 1, "map", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate());"));
    CHECK(RackAddUnit(m, 0, 0, 2, "iterate", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate()) |> iterate(count: 2, move());"));
    CHECK(RackAddUnit(m, 0, 0, 3, "set_attr", &why) != 0);
    CHECK(GraphToCode(m) == Code("grid() |> map(rotate()) |> iterate(count: 2, move()) |> @{ };"));
    // a Pick, a Layer on a lane
    Graph p = Read("merge(layer[0], layer[1]) |> grid() |> merge(ident, circle());");
    CHECK(RackAddUnit(p, 0, 0, 2, "pick", &why) != 0);
    CHECK(GraphToCode(p) == Code("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> merge(ident, circle());"));
    CHECK(RackAddUnit(p, TypeId(p, "merge", 1), 1, 0, "layer", &why) != 0);
    CHECK(Rereads(p));
    CHECK(GraphToCode(p).find("layer |> circle()") != std::string::npos);
}

TEST(rack_add_kinds)
{
    const Graph g = Read("grid() |> merge(ident, circle()) |> rotate();");
    // the top of a body with no Layer: a Layer and the other units (D51); above a Layer: nothing
    const auto top = RackAddKinds(g, 0, 0, 0);
    CHECK(Has(top, "layer") && Has(top, "grid") && Has(top, "rotate"));
    const auto mid = RackAddKinds(g, 0, 0, 1);
    CHECK(Has(mid, "rotate") && Has(mid, "grid") && Has(mid, "merge") && Has(mid, "map"));
    CHECK(!Has(mid, "pick") && !Has(mid, "layer"));
    CHECK(!Has(RackAddKinds(g, 0, 0, 3), "pick"));  // that Merge takes the Grid: its lanes are no candidates
    CHECK(Has(RackAddKinds(g, TypeId(g, "merge"), 0, 0), "layer"));
    const Graph p = Read("merge(layer[0], layer[1]) |> grid();");
    CHECK(RackAddKinds(p, 0, 0, 0).empty());
    CHECK(RackAddKinds(p, TypeId(p, "merge"), 0, 0).empty());
    CHECK(Has(RackAddKinds(p, TypeId(p, "merge"), 0, 1), "grid"));
    CHECK(Has(RackAddKinds(p, 0, 0, 2), "pick") && Has(RackAddKinds(p, 0, 0, 1), "pick"));
    const Graph u = Read("ring = (count: 6) => circle(count: count);\ngrid();");
    CHECK(Has(RackAddKinds(u, 0, 0, 1), "ring"));
}

TEST(rack_two_layers_from_the_rack)
{
    // two layers side by side, from nothing: a Merge, a Layer in each lane (in the Ident's place), a Pick (30-b: by hand)
    Graph g = Read("grid();");
    std::string why;
    const uint32_t m = RackAddUnit(g, 0, 0, 0, "merge", &why);
    CHECK(m != 0);
    const uint32_t a = RackAddUnit(g, m, 0, 0, "layer", &why), b = RackAddUnit(g, m, 1, 0, "layer", &why);
    CHECK(a != 0 && b != 0);
    CHECK(GraphToCode(g) == Code("merge(layer, layer) |> grid();"));
    CHECK(RackSetLayer(g, b, 2, &why));
    CHECK(GraphToCode(g) == Code("merge(layer, layer[1]) |> grid();"));
    CHECK(RackAddUnit(g, 0, 0, 2, "pick", &why) != 0);
    CHECK(Rereads(g) && GraphToCode(g) == Code("merge(layer, layer[1]) |> grid() |> pick(index_table(\"0 1\"));"));
}

TEST(rack_add_refuses)
{
    Graph g = Read("grid() |> rotate();");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 1, "nope", &why) == 0);
    CHECK(RackAddUnit(g, 0, 0, 2, "pick", &why) == 0);
    CHECK(RackAddUnit(g, 0, 0, 1, "layer", &why) == 0);
    CHECK(GraphToCode(g) == before);
    // nothing above a Layer the body has
    Graph l = Read("layer[1] |> grid();");
    const std::string lb = GraphToCode(l);
    CHECK(RackAddUnit(l, 0, 0, 0, "rotate", &why) == 0 && !why.empty());
    CHECK(RackAddUnit(l, 0, 0, 0, "layer", &why) == 0);
    CHECK(GraphToCode(l) == lb);
}

TEST(rack_remove_units)
{
    Graph g = Read("grid() |> rotate();");
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 1, &why));
    CHECK(GraphToCode(g) == Code("grid();"));
    Graph m = Read("grid() |> merge(rotate(), circle() |> move()) |> fade();");
    CHECK(RackRemoveUnit(m, 0, 0, 1, &why));
    CHECK(GraphToCode(m) == Code("grid() |> fade();"));
    CHECK(TypeId(m, "move") == 0 && TypeId(m, "circle") == 0);
    // refused: a text unit, the last unit of a Map
    Graph r = Read("grid() |> place(template: circle()) |> map(rotate());");
    const std::string before = GraphToCode(r);
    CHECK(!RackRemoveUnit(r, 0, 0, 1, &why));
    CHECK(!RackRemoveUnit(r, TypeId(r, "map"), 0, 0, &why));
    CHECK(GraphToCode(r) == before);
    // a lane's Layer goes: the lane takes what comes from above
    Graph l = Read("grid() |> merge(layer[0] |> points(2), ident);");
    CHECK(RackRemoveUnit(l, TypeId(l, "merge"), 0, 0, &why));
    CHECK(GraphToCode(l) == Code("grid() |> merge(points(2), ident);"));
    // a lane's only unit stays, a Layer too
    Graph o = Read("merge(layer[0], layer[1]) |> grid();");
    CHECK(!RackRemoveUnit(o, TypeId(o, "merge"), 0, 0, &why) && !why.empty());
    // the body's Layer goes too: the current layer again (D51)
    Graph b = Read("layer[1] |> grid() |> rotate();");
    CHECK(RackRemoveUnit(b, 0, 0, 0, &why));
    CHECK(GraphToCode(b) == Code("grid() |> rotate();"));
}

TEST(rack_body_layer_added)
{
    // D51: a Layer goes at the top of the body from "+", and is This Layer
    Graph g = Read("grid() |> rotate();");
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 0, "layer", &why) != 0);
    CHECK(Rereads(g) && GraphToCode(g) == Code("layer |> grid() |> rotate();"));
    const auto u = RackModel(g);
    CHECK(!u.empty() && u[0].kind == RackUnit::Layer && u[0].node == TypeId(g, "layer") && u[0].name == "Layer");
}

TEST(rack_body_layer_keeps_the_picture)
{
    // D51: putting This Layer at the body's top (and taking it away) draws the same: the same copies, ids and random
    // values (the stored graph as AE renders it, and its code read again)
    Graph g = Read("grid(count_x: 3, count_y: 2) |> @{ @x = @x + random(seed: 3) * 50; @opacity = random() };");
    const auto before = Evaluate(g, TestCtx()).elements;
    auto same = [&](const std::vector<dxg::Element>& a) {
        if (a.size() != before.size() || before.empty()) return false;
        for (size_t i = 0; i < a.size(); i++) {
            if (a[i].id != before[i].id || a[i].source != before[i].source || a[i].opacity != before[i].opacity) return false;
            for (int k = 0; k < 3; k++)
                if (a[i].pos[k] != before[i].pos[k] || a[i].scale[k] != before[i].scale[k]) return false;
        }
        return true;
    };
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 0, "layer", &why) != 0);
    CHECK(same(Evaluate(g, TestCtx()).elements));
    CHECK(same(Run(GraphToCode(g))));
    CHECK(RackRemoveUnit(g, 0, 0, 0, &why));
    CHECK(same(Evaluate(g, TestCtx()).elements));
    CHECK(same(Run(GraphToCode(g))));
}

TEST(rack_remove_drops_lone_values)
{
    Graph g = Read("grid() |> rotate() |> move();");
    CHECK(LinkMacro(g, TypeId(g, "rotate"), "rotation.z", false, 3));
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 1, &why));
    CHECK(TypeId(g, "macro") == 0);
    Graph s = Read("grid() |> rotate() |> move();");
    CHECK(LinkMacro(s, TypeId(s, "rotate"), "rotation.z", false, 3));
    CHECK(LinkMacro(s, TypeId(s, "move"), "position.x", false, 3));
    CHECK(RackRemoveUnit(s, 0, 0, 1, &why));
    CHECK(TypeId(s, "macro") != 0);
    Graph e = Read("a = 30;\ngrid() |> fade(opacity: a);");
    CHECK(RackRemoveUnit(e, 0, 0, 1, &why));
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
    CHECK(!RackCanDrop(g, 0, 0, 1, 0, 0, 1) && !RackCanDrop(g, 0, 0, 1, 0, 0, 2));
    CHECK(RackCanDrop(g, 0, 0, 3, 0, 0, 1));
    CHECK(RackMoveUnit(g, 0, 0, 3, 0, 0, 1, &why));
    CHECK(GraphToCode(g) == Code("grid() |> fade() |> rotate() |> move();"));
    CHECK(RackMoveUnit(g, 0, 0, 1, 0, 0, 4, &why));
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
    CHECK(RackMoveUnit(g, 0, 0, 4, 0, 0, 1, &why));
    CHECK(RackMoveUnit(g, 0, 0, 4, 0, 0, 1, &why));
    CHECK(RackMoveUnit(g, 0, 0, 3, 0, 0, 5, &why));
    CHECK(RackMoveUnit(g, 0, 0, 0, 0, 0, 3, &why));
    for (const auto& [id, code] : calls) CHECK(UnitCode(g, id) == code);
}

TEST(rack_move_into_and_out_of_containers)
{
    Graph g = Read("grid() |> rotate() |> map(move()) |> merge(ident, circle());");
    std::string why;
    const uint32_t map = TypeId(g, "map"), merge = TypeId(g, "merge");
    CHECK(RackMoveUnit(g, 0, 0, 1, map, 0, 1, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move() |> rotate()) |> merge(ident, circle());"));
    CHECK(RackMoveUnit(g, map, 0, 1, merge, 1, 0, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move()) |> merge(ident, rotate() |> circle());"));
    CHECK(RackMoveUnit(g, merge, 1, 0, 0, 0, 3, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("grid() |> map(move()) |> merge(ident, circle()) |> rotate();"));
}

TEST(rack_move_across_containers)
{
    // a value from the body goes into a container; one from inside a container does not come out
    Graph g = Read("grid() |> rotate() |> map(move());");
    CHECK(LinkMacro(g, TypeId(g, "rotate"), "rotation.z", false, 3));
    std::string why;
    CHECK(RackMoveUnit(g, 0, 0, 1, TypeId(g, "map"), 0, 1, &why));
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
    Graph g = Read("layer |> grid() |> place(template: circle()) |> rotate() |> map(move() |> fade());");
    const std::string before = GraphToCode(g);
    std::string why;
    const uint32_t map = TypeId(g, "map");
    CHECK(!RackMoveUnit(g, 0, 0, 0, 0, 0, 3, &why));     // the Layer
    CHECK(!RackMoveUnit(g, 0, 0, 2, 0, 0, 4, &why));     // a text unit
    CHECK(!RackMoveUnit(g, 0, 0, 4, map, 0, 1, &why));   // a Map into itself
    CHECK(!RackMoveUnit(g, 0, 0, 3, 0, 0, 0, &why));     // above the Layer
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
    // the candidates' lanes too (D52)
    Graph l = Read("merge(layer[0], layer[1]) |> grid();");
    CHECK(RackAddLane(l, TypeId(l, "merge"), &why));
    CHECK(GraphToCode(l) == Code("merge(layer[0], layer[1], ident) |> grid();"));
    CHECK(RackDuplicateLane(l, TypeId(l, "merge"), 0, &why));
    CHECK(GraphToCode(l) == Code("merge(layer[0], layer[0], layer[1], ident) |> grid();"));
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

// ---- groups (Task 5) ----

namespace {

bool SamePicture(const std::vector<dxg::Element>& a, const std::vector<dxg::Element>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        for (int k = 0; k < 3; k++)
            if (std::fabs(a[i].pos[k] - b[i].pos[k]) > 1e-9 || std::fabs(a[i].scale[k] - b[i].scale[k]) > 1e-9 ||
                a[i].source != b[i].source)
                return false;
    return true;
}

}  // namespace

TEST(rack_group_up_to)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> rotate();");
    uint32_t node = 0;
    std::string why;
    CHECK(RackGroupUpTo(g, 0, 0, 2, "", &node, &why));
    const auto u = RackModel(g);
    CHECK(u.size() == 2);  // the Merge went into the group: the body has none (D51)
    if (u.size() == 2) {
        CHECK(u[0].node == node && u[0].canOpen && u[0].kind == RackUnit::Placement);
        CHECK(u[1].name == "Rotate");
    }
    std::vector<std::string> names;
    for (const RackUnit& x : RackGroupBody(g, node)) names.push_back(x.name);
    CHECK((names == std::vector<std::string>{"Merge", "Grid", "Pick"}));
}

TEST(rack_group_up_to_same_picture)
{
    for (const char* src : {"merge(layer[0], layer[1]) |> grid(count_x: 3, count_y: 2) |> pick(index_table(\"0 1\")) |> rotate(rotation: vec(0, 0, 20));",
                            "grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> rotate(rotation: vec(0, 0, 20));"}) {
        Graph g = Read(src);
        const auto before = Run(GraphToCode(g));
        uint32_t node = 0;
        std::string why;
        const int scaleOrPick = RackModel(g)[0].kind == RackUnit::Merge ? 2 : 1;  // the unit before Rotate
        CHECK(RackGroupUpTo(g, 0, 0, scaleOrPick, "", &node, &why));
        CHECK(SamePicture(Run(GraphToCode(g)), before));
    }
}

TEST(make_local_copy)
{
    Graph g = Read("ring = (count: 6) => circle(count: count);\nring(count: 3) |> grid() |> ring(count: 4);");
    const uint32_t first = TypeId(g, "ring"), second = TypeId(g, "ring", 1);
    std::string name;
    CHECK(MakeLocalCopy(g, second, &name) && name == "ring_copy");
    CHECK(g.Find(second)->type == "ring_copy" && g.Find(first)->type == "ring");
    CHECK(RackGroupUses(g, "ring") == 1 && RackGroupUses(g, "ring_copy") == 1);
    CHECK(Rereads(g));
    CHECK(!MakeLocalCopy(g, TypeId(g, "grid"), &name));
}

TEST(rack_group_uses)
{
    const Graph g = Read("ring = (count: 6) => circle(count: count);\nduo = () => ring();\nring() |> grid() |> ring(count: 2) |> duo();");
    CHECK(RackGroupUses(g, "ring") == 3);
    CHECK(RackGroupUses(g, "duo") == 1);
}

// ---- final review of plan F4d ----

TEST(rack_group_up_to_keeps_picks_their_merge)
{
    // C1: a Pick below the cut whose Merge would go inside the group: refused (the picture would change)
    Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 3, count_y: 2) |> pick(index_table(\"0 1\")) |> rotate();");
    const std::string before = GraphToCode(g);
    uint32_t node = 0;
    std::string why;
    CHECK(!RackGroupUpTo(g, 0, 0, 1, "", &node, &why) && !why.empty());
    CHECK(GraphToCode(g) == before);
}

// plan G3b1 Task 3: the last unit of a Map's or an Iterate's chain is refused with the container's name (they have no
// lane to remove); a Merge lane's says the lane
TEST(rack_remove_last_unit_in_map_says_map)
{
    std::string why;
    Graph m = Read("grid() |> map(rotate());");
    CHECK(!RackRemoveUnit(m, TypeId(m, "map"), 0, 0, &why));
    CHECK(why == "the last unit stays (remove the Map instead)");
    Graph i = Read("grid() |> iterate(3, rotate());");
    CHECK(!RackRemoveUnit(i, TypeId(i, "iterate"), 0, 0, &why));
    CHECK(why == "the last unit stays (remove the Iterate instead)");
    Graph l = Read("grid() |> merge(rotate(), ident);");
    CHECK(!RackRemoveUnit(l, TypeId(l, "merge"), 0, 0, &why));
    CHECK(why == "the last unit stays (remove the lane instead)");
}

// G3b1 final review I2: "group up to here" takes in the Macro nodes that feed only the grouped units (08: a group
// without parameters), as with vec(m2 * 1, 0, 0)
TEST(rack_group_up_to_takes_macro_nodes)
{
    Graph g = Read("grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 50, 50)) |> move(position: vec(m2, 0, 0));");
    const int last = (int)RackModel(g).size() - 1;
    uint32_t node = 0;
    std::string why;
    CHECK(RackGroupUpTo(g, 0, 0, last, "", &node, &why));
    const UserGroup* u = node ? FindUserGroup(g, g.Find(node)->type) : nullptr;
    CHECK(u != nullptr);
    if (u)
        for (const InputDef& p : u->params) CHECK(p.type == Type::Geometry);  // only what it receives
    CHECK(GraphToCode(g).find("group1 = () =>") != std::string::npos);
}
