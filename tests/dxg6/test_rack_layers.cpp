// D52: the rack's Layer and Pick (design 08 "Layer", "Pick"; 04 "何を描くか").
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

// "name/layer/count" per lane
std::vector<std::string> RowsOf(const Graph& g, uint32_t pick)
{
    std::vector<PickRow> rows;
    std::vector<std::string> out;
    if (!ReadPickRows(g, pick, &rows)) return out;
    for (const PickRow& r : rows) out.push_back(r.name + "/" + std::to_string(r.layer) + "/" + std::to_string(r.count));
    return out;
}
using Texts = std::vector<std::string>;

bool Rereads(const Graph& g)
{
    Graph out;
    std::vector<Diag> errors, notes;
    return CodeToGraph(GraphToCode(g), Graph(), &out, &errors, &notes);
}

// the source and place of every drawn copy
Texts Picture(const Graph& g)
{
    Texts out;
    for (const auto& e : Evaluate(g, TestCtx()).elements)
        out.push_back(std::to_string(e.source) + "@" + std::to_string(e.pos[0]) + "," + std::to_string(e.pos[1]));
    return out;
}

// the code of `src` as the printer writes it
std::string Code(const std::string& src) { return GraphToCode(Read(src)); }

}  // namespace

TEST(rack_layer_choice)
{
    Graph g = Read("layer |> grid();");
    const uint32_t l = TypeId(g, "layer");
    std::string why;
    CHECK(RackLayerOf(g, l) == -1 && RackLayerOf(g, TypeId(g, "grid")) == 0);
    CHECK(RackSetLayer(g, l, 3, &why));
    CHECK(RackLayerOf(g, l) == 3 && GraphToCode(g) == Code("layer[2] |> grid();"));
    CHECK(!RackSetLayer(g, l, 9, &why) && !RackSetLayer(g, l, 0, &why) && !RackSetLayer(g, TypeId(g, "grid"), 1, &why));
    CHECK(GraphToCode(g) == Code("layer[2] |> grid();"));
    CHECK(RackSetLayer(g, l, -1, &why) && GraphToCode(g) == Code("layer |> grid();"));
    CHECK(RackLayerName(-1) == "This Layer" && RackLayerName(2) == "Layer 2");
}

TEST(pick_rows_are_the_lanes)
{
    const Graph g = Read("ring = () => circle(count: 3);\n"
                         "merge(layer, layer[1], layer_range(2, count: 3), layer[0] |> grid() |> points(1), circle() |> points(1)) |> grid()"
                         " |> pick(index_table(\"0\"));");
    CHECK((RowsOf(g, TypeId(g, "pick")) == Texts{"This Layer/-1/1", "Layer 2/2/1", "Layer 3\xE2\x80\x93" "5/3/3", "Layer 1/0/1", "Circle/0/1"}));
    const Graph n = Read("grid() |> pick(index_table(\"0\"));");
    CHECK(RowsOf(n, TypeId(n, "pick")).empty());
}

TEST(pick_from_chains)
{
    // chains of different depth, each one candidate by its Points 1
    const Graph g = Read("merge(layer |> grid(count_x: 2, count_y: 1) |> points(1), layer[0] |> circle(count: 3) |> points(1))"
                         " |> points(1) |> pick(index_table(\"1\"));");
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, TypeId(g, "pick"), &s) && s.n == std::vector<double>({0, 1}));
    const auto e = Evaluate(g, TestCtx()).elements;
    CHECK(e.size() == 3);
    for (const auto& x : e) CHECK(x.source == 0);
}

// ---- Pick ----

namespace {

PickLayerSpec Seq(std::vector<double> n, int start = 1)
{
    PickLayerSpec s;
    s.n = std::move(n), s.start = start;
    return s;
}
PickLayerSpec Rnd(std::vector<double> n, int seed)
{
    PickLayerSpec s;
    s.random = true, s.n = std::move(n), s.seed = seed;
    return s;
}

}  // namespace

TEST(pick_layer_in_sequence)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 0 1\", offset: 1));");
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, TypeId(g, "pick"), &s));
    CHECK(!s.random && s.n == std::vector<double>({2, 1}) && s.start == 2);
    const auto u = RackModel(g);
    CHECK(u.size() == 3);
    if (u.size() == 3) {
        CHECK(u[2].kind == RackUnit::Call && u[2].name == "Pick");
        CHECK(u[2].fields.size() == 1 && u[2].fields[0].selection);
    }
}

TEST(pick_layer_random)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(weighted_random(\"70 30\", seed: 3, rows: \"0 1\"));");
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, TypeId(g, "pick"), &s));
    CHECK(s.random && s.n == std::vector<double>({70, 30}) && s.seed == 3 && s.keys.empty());
}

TEST(pick_layer_write_round_trip)
{
    for (const char* src : {"merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 0 1\", offset: 1));",
                            "merge(layer[0], layer[1]) |> grid() |> pick(weighted_random(\"70 30\", seed: 3, rows: \"0 1\"));"}) {
        Graph g = Read(src);
        const std::string before = GraphToCode(g);
        PickLayerSpec s;
        CHECK(ReadPickLayer(g, TypeId(g, "pick"), &s));
        CHECK(WritePickLayer(g, TypeId(g, "pick"), s));
        CHECK(GraphToCode(g) == before);
    }
    // a row of three layers is three candidates; This Layer counts as -1 in rows
    Graph g = Read("merge(layer[0], layer_range(2, count: 3), layer) |> grid() |> pick();");
    const uint32_t p = TypeId(g, "pick");
    CHECK(WritePickLayer(g, p, Seq({1, 2, 1})));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer_range(2, count: 3), layer) |> grid() |> pick(index_table(\"0 1 1 2 2 3 3 4\"));"));
    CHECK(WritePickLayer(g, p, Rnd({10, 20, 5}, 0)));
    CHECK(GraphToCode(g) ==
          Code("merge(layer[0], layer_range(2, count: 3), layer) |> grid() |> pick(weighted_random(\"10 20 20 20 5\", seed: 0, rows: \"0 2-4 -1\"));"));
    PickLayerSpec back;
    CHECK(ReadPickLayer(g, p, &back) && back.random && back.n == std::vector<double>({10, 20, 5}));
    // refused: one count per row, whole numbers
    const std::string before = GraphToCode(g);
    CHECK(!WritePickLayer(g, p, Seq({1, 1})));
    CHECK(!WritePickLayer(g, p, Seq({1, 1.5, 1})));
    CHECK(GraphToCode(g) == before);
}

TEST(pick_layer_not_the_shape_is_text)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(@index % 2);");
    PickLayerSpec s;
    CHECK(!ReadPickLayer(g, TypeId(g, "pick"), &s));
    const auto u = RackModel(g);
    CHECK(!u.empty() && u.back().kind == RackUnit::Text);
}

TEST(pick_layer_in_map_reads_outer_layers)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid() |> map(pick(index_table(\"1 0\")));");
    CHECK((RowsOf(g, TypeId(g, "pick")) == Texts{"Layer 1/1/1", "Layer 2/2/1"}));
}

TEST(pick_layer_same_layer_twice)
{
    Graph g = Read("merge(layer[0], layer[0]) |> grid() |> pick(index_table(\"0 0 1\"));");
    const uint32_t p = TypeId(g, "pick");
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({2, 1}));
    CHECK(WritePickLayer(g, p, Seq({1, 3})));
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({1, 3}));
}

TEST(pick_layer_from_nodes)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick();");
    const uint32_t p = TypeId(g, "pick");
    const uint32_t t = AddNodeAt(g, "index_table", -300, 200);
    g.Find(t)->text = "0 1";
    g.Find(t)->In("offset")->value = Value::I(1);
    std::string why;
    CHECK(Connect(g, t, 0, p, "value", &why));
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({1, 1}) && s.start == 2);
    CHECK(WritePickLayer(g, p, s));
    CHECK(g.Find(p)->In("value")->link.from == 0 && !g.Find(p)->In("value")->expr.empty());
}

TEST(pick_layer_override_note)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> circle(count: 3) |> pick(index_table(\"0 1 1\"));");
    const uint32_t top = TypeId(g, "pick"), below = TypeId(g, "pick", 1);
    uint32_t target = 0;
    CHECK(PickLayerOverride(g, top, &target) == "Pick below re-picks every copy" && target == below);
    CHECK(PickLayerOverride(g, below, &target) == "");
    Graph h = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> pick(index_table(\"1 0\"), selection: @index > 0);");
    CHECK(PickLayerOverride(h, TypeId(h, "pick"), &target) == "");
}

TEST(rack_layer_sequence)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 0 1\"));");
    CHECK(RackLayerSequence(g, TypeId(g, "pick")) == "1 1 2 \xE2\x94\x82 1 1 \xE2\x80\xA6   (row by row \xE2\x86\x92)");
    const Graph c = Read("merge(layer[0], layer) |> circle() |> pick(index_table(\"0 1\"));");
    CHECK(RackLayerSequence(c, TypeId(c, "pick")) == "1 2 \xE2\x94\x82 1 \xE2\x80\xA6   (copy by copy \xE2\x86\x92)");
}

// ---- the edits carry the Picks ----

TEST(rack_lanes_carry_picks)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 0 1\")) |> circle(count: 2) |> pick(index_table(\"1\"));");
    const uint32_t m = TypeId(g, "merge"), top = TypeId(g, "pick"), below = TypeId(g, "pick", 1);
    std::string why;
    PickLayerSpec a, b;
    CHECK(RackAddLane(g, m, &why));
    CHECK(ReadPickLayer(g, top, &a) && a.n == std::vector<double>({2, 1, 1}));  // the topmost takes the new lane once
    CHECK(ReadPickLayer(g, below, &b) && b.n == std::vector<double>({0, 1, 0}));
    CHECK(RackDuplicateLane(g, m, 0, &why));
    CHECK(ReadPickLayer(g, top, &a) && a.n == std::vector<double>({2, 1, 1, 1}));
    CHECK(ReadPickLayer(g, below, &b) && b.n == std::vector<double>({0, 0, 1, 0}));
    CHECK(RackRemoveLane(g, m, 0, &why));
    CHECK(ReadPickLayer(g, top, &a) && a.n == std::vector<double>({1, 1, 1}));
    CHECK(ReadPickLayer(g, below, &b) && b.n == std::vector<double>({0, 1, 0}));
    CHECK(Rereads(g));
}

TEST(rack_lanes_random_mean_and_keys)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(weighted_random(\"70 30\", seed: 1, rows: \"0 1\"));");
    const uint32_t m = TypeId(g, "merge"), p = TypeId(g, "pick");
    std::string why;
    PickLayerSpec s;
    CHECK(RackAddLane(g, m, &why));
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({70, 30, 50}) && s.keys.empty());
    CHECK(RackRemoveLane(g, m, 0, &why));
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({30, 50}) && s.keys == std::vector<int>({16, 32}));
}

TEST(rack_set_layer_choice_keeps_random_pick)
{
    // Random writes the layers in `rows`: another layer in a lane is written there too
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(weighted_random(\"70 30\", seed: 1, rows: \"0 1\"));");
    const uint32_t p = TypeId(g, "pick");
    std::string why;
    CHECK(RackSetLayer(g, TypeId(g, "layer", 1), 4, &why));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[3]) |> grid() |> pick(weighted_random(\"70 30\", seed: 1, rows: \"0 3\"));"));
    CHECK(RackSetLayer(g, TypeId(g, "layer"), -1, &why));
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({70, 30}));
    CHECK(RackModel(g).back().kind == RackUnit::Call);
    // a unit after the layer makes the lane a chain
    CHECK(RackAddUnit(g, TypeId(g, "merge"), 1, 1, "points", &why) != 0);
    CHECK(ReadPickLayer(g, p, &s) && s.random && s.n == std::vector<double>({70, 30}));
}

TEST(rack_remove_merge_drops_its_picks)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\"))"
                   " |> merge(merge(layer[2], layer[3]) |> points(1) |> pick(index_table(\"0 1\")), ident) |> rotate();");
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 0, &why));
    CHECK(GraphToCode(g) == Code("grid() |> merge(merge(layer[2], layer[3]) |> points(1) |> pick(index_table(\"0 1\")), ident) |> rotate();"));
    // a lane whose only unit was the Pick keeps a unit that changes nothing, and the code reads back
    for (const char* src : {"merge(layer[0], layer[1]) |> grid() |> map(pick(index_table(\"0 1\")));",
                            "merge(layer[0], layer[1]) |> grid() |> merge(pick(index_table(\"0 1\")), ident) |> rotate();"}) {
        Graph h = Read(src);
        CHECK(RackRemoveUnit(h, 0, 0, 0, &why));
        CHECK(Rereads(h) && TypeId(h, "pick") == 0);
    }
}

TEST(rack_merge_stays_above_its_pick)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> rotate();");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(!RackMoveUnit(g, 0, 0, 0, 0, 0, 3, &why) && !why.empty());
    CHECK(!RackMoveUnit(g, 0, 0, 2, 0, 0, 0, &why));  // the Pick above the Merge
    CHECK(GraphToCode(g) == before);
    CHECK(RackMoveUnit(g, 0, 0, 2, 0, 0, 1, &why));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> pick(index_table(\"0 1\")) |> grid() |> rotate();"));
}

TEST(rack_merge_fan_follows_place)
{
    // the only unit above a Merge goes: the Merge is at the head, and a Pick finds its lanes
    Graph g = Read("grid() |> merge(layer[0], layer[1]) |> circle();");
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 0, &why));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> circle();"));
    CHECK(RackAddUnit(g, 0, 0, 2, "pick", &why) != 0);
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> circle() |> pick(index_table(\"0 1\"));"));
    // a Merge of chains with a unit put above it takes that unit
    Graph h = Read("merge(ident, circle()) |> rotate();");
    CHECK(RackAddUnit(h, 0, 0, 0, "grid", &why) != 0);
    CHECK(GraphToCode(h) == Code("grid() |> merge(ident, circle()) |> rotate();"));
    CHECK(RackMoveUnit(h, 0, 0, 1, 0, 0, 0, &why));
    CHECK(GraphToCode(h) == Code("merge(ident, circle()) |> grid() |> rotate();"));
}

// ---- a lane that starts with a user's group whose call the reader puts before the merge ----

TEST(rack_lane_shows_shared_group_call)
{
    const Graph g = Read("ring = () => circle(count: 3);\nmerge(layer[0], ring()) |> grid();");
    const auto u = RackModel(g);
    CHECK(u.size() == 2 && u[0].kind == RackUnit::Merge && u[0].lanes.size() == 2);
    if (u.empty() || u[0].lanes.size() != 2) return;
    CHECK(u[0].lanes[0].size() == 1 && u[0].lanes[0][0].kind == RackUnit::Layer);
    CHECK(u[0].lanes[1].size() == 1 && u[0].lanes[1][0].name == "ring");
    // a built-in call too: the Circle is in its lane, not above the Merge
    const auto c = RackModel(Read("merge(layer[0], circle(count: 3) |> points(1)) |> points(1);"));
    CHECK(c.size() == 2 && c[0].kind == RackUnit::Merge && c[0].lanes.size() == 2);
    if (c.empty() || c[0].lanes.size() != 2) return;
    CHECK(c[0].lanes[1].size() == 2 && c[0].lanes[1][0].name == "Circle" && c[0].lanes[1][1].name == "Points");
}

TEST(rack_split_shared_call_keeps_random)
{
    // the call put before the merge has a random inside: editing one lane and taking it back draws the same
    const char* src = "h = () => layer[0] |> points(3) |> @{ @x = random() * 100 };\n"
                      "merge(h() |> rotate(), h() |> move(position: vec(0, 50, 0))) |> points(1);";
    Graph g = Read(src);
    const Texts before = Picture(g);
    const uint32_t m = TypeId(g, "merge");
    std::string why;
    CHECK(RackAddUnit(g, m, 1, 2, "ident", &why) != 0 || RackAddUnit(g, m, 1, 2, "fade", &why) != 0);
    CHECK(RackRemoveUnit(g, m, 1, 2, &why));
    CHECK(Picture(g) == before);
    CHECK(Picture(Read(GraphToCode(g))) == Picture(Read(src)));
}

TEST(rack_edit_in_shared_group_lane)
{
    const char* src = "h = () => layer[0] |> points(2);\nmerge(h() |> grid(), h() |> circle(count: 3)) |> points(1);";
    Graph g = Read(src);
    const Texts before = Picture(g);
    CHECK(!before.empty());
    const uint32_t m = TypeId(g, "merge");
    std::string why;
    const uint32_t id = RackAddUnit(g, m, 1, 2, "rotate", &why);
    CHECK(id != 0);
    CHECK(Rereads(g) && GraphToCode(g) == Code("h = () => layer[0] |> points(2);\nmerge(h() |> grid(), h() |> circle(count: 3) |> rotate()) |> points(1);"));
    CHECK(RackRemoveUnit(g, m, 1, 2, &why));
    CHECK(GraphToCode(g) == Code(src) && Picture(g) == before);
    // the shared call removed from one lane stays in the other
    CHECK(RackRemoveUnit(g, m, 0, 0, &why));
    CHECK(Rereads(g) && GraphToCode(g) == Code("h = () => layer[0] |> points(2);\nmerge(grid(), h() |> circle(count: 3)) |> points(1);"));
}

// ---- how many copies a lane gives (31) ----

TEST(rack_wrap_lane_makes_one_candidate)
{
    Graph g = Read("merge(layer[0], layer[1] |> grid(count_x: 2, count_y: 2)) |> points(1) |> pick(index_table(\"1\"));");
    const uint32_t m = TypeId(g, "merge");
    std::string why;
    CHECK((RackLaneCounts(g, m, TestCtx()) == std::vector<int>{1, 4}));
    CHECK(Evaluate(g, TestCtx()).elements.size() == 1);  // one of the four copies
    CHECK(RackWrapLane(g, m, 1, &why));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1] |> grid(count_x: 2, count_y: 2) |> points(1)) |> points(1) |> pick(index_table(\"1\"));"));
    CHECK((RackLaneCounts(g, m, TestCtx()) == std::vector<int>{1, 1}));
    const auto e = Evaluate(g, TestCtx()).elements;
    CHECK(e.size() == 4);
    for (const auto& x : e) CHECK(x.source == 1);
    CHECK(!RackWrapLane(g, m, 2, &why) && !RackWrapLane(g, TypeId(g, "grid"), 0, &why));
    CHECK(RackLaneCounts(g, TypeId(g, "grid"), TestCtx()).empty());
}

// ---- final review of D52 ----

namespace {

std::string Tree(const std::vector<RackUnit>& units)
{
    std::string s;
    for (const RackUnit& u : units) {
        s += (s.empty() ? "" : " ") + u.name;
        if (u.lanes.empty()) continue;
        s += "(";
        for (size_t k = 0; k < u.lanes.size(); k++) s += (k ? " | " : "") + Tree(u.lanes[k]);
        s += ")";
    }
    return s;
}

}  // namespace

TEST(rack_edit_merge_in_map_keeps_the_picture)
{
    // C1: at a map's head a Move writes each copy, in a lane the content: a lane's Move is not put before the merge
    for (const char* src : {"circle(count: 3) |> map(merge(layer, move(position: vec(50, 0, 0))));",
                            "h = () => @{ @x = random() * 100 };\ncircle(count: 3) |> map(merge(h(), h() |> move(position: vec(0, 7, 0))));",
                            "circle(count: 3) |> map(rotate(rotation: vec(0, 0, 90))) |> map(merge(move(position: vec(9, 0, 0)), move(position: vec(9, 0, 0)) |> move(position: vec(0, 5, 0))));"}) {
        Graph g = Read(src);
        const Texts before = Picture(g);
        uint32_t map = 0;
        for (const Node& n : g.nodes)
            if (n.type == "merge") map = n.id;
        std::string why;
        const int end = (int)RackChainUnits(g, map, 1).size();
        CHECK(RackAddUnit(g, map, 1, end, "rotate", &why) != 0);
        CHECK(Picture(g) == before && Picture(Read(GraphToCode(g))) == before);
        CHECK(RackRemoveUnit(g, map, 1, end, &why));
        CHECK(Picture(g) == before);
    }
}

TEST(rack_own_node_of_a_lane)
{
    // C2: two lanes that start with the same call read as one node; the rack edits one lane's
    Graph g = Read("merge(circle(count: 3), circle(count: 3));");
    const uint32_t m = TypeId(g, "merge");
    const Texts before = Picture(g);
    const std::string code = GraphToCode(g);
    const uint32_t shown = RackChainUnits(g, m, 1)[0].node;
    const uint32_t b = RackOwnNode(g, m, 1, shown), a = RackChainUnits(g, m, 0)[0].node;
    CHECK(b != 0 && a != b && RackChainUnits(g, m, 1)[0].node == b);
    CHECK(GraphToCode(g) == code && Picture(g) == before);
    CHECK(RackOwnNode(g, m, 1, b) == b && RackOwnNode(g, 0, 0, m) == m);
    g.Find(b)->In("count")->value = Value::I(5);
    CHECK(GraphToCode(g) == Code("merge(circle(count: 3), circle(count: 5));"));
}

TEST(rack_layer_above_a_merge_is_shown)
{
    // I1
    Graph g = Read("merge(ident, circle(count: 3)) |> rotate();");
    std::string why;
    CHECK(RackAddUnit(g, 0, 0, 0, "layer", &why) != 0);
    CHECK(Tree(RackModel(g)) == "Layer Merge(Ident | Circle) Rotate");
    CHECK(GraphToCode(g) == Code("layer |> merge(ident, circle(count: 3)) |> rotate();"));
    CHECK(RackRemoveUnit(g, 0, 0, 0, &why) && Tree(RackModel(g)) == "Merge(Ident | Circle) Rotate");
}

TEST(rack_merge_under_a_dropped_pick_is_a_candidate)
{
    // I2
    Graph g = Read("merge(layer[0], layer[1]) |> pick(index_table(\"0 1\")) |> merge(ident, circle(count: 3)) |> grid(count_x: 2, count_y: 1);");
    std::string why;
    CHECK(RackRemoveUnit(g, 0, 0, 0, &why));
    CHECK(Tree(RackModel(g)) == "Merge(Ident | Circle) Grid");
    CHECK(RackAddUnit(g, 0, 0, 2, "pick", &why) != 0);
}

TEST(rack_edit_leaves_the_other_lanes_code)
{
    // I3: a lane `h() |> merge(...)` stays so when another lane is edited
    const std::string head = "h = () => layer[0] |> points(2);\nmerge(h() |> merge(ident, circle(count: 3)), h() |> grid(count_x: 2, count_y: 1)";
    Graph g = Read(head + ") |> points(1);");
    const uint32_t m = RackModel(g)[0].node;
    CHECK(Tree(RackModel(g)) == "Merge(h Merge(Ident | Circle) | h Grid) Points");
    const Texts before = Picture(g);
    std::string why;
    CHECK(RackAddUnit(g, m, 1, 2, "rotate", &why) != 0);
    CHECK(GraphToCode(g) == Code(head + " |> rotate()) |> points(1);"));
    CHECK(Tree(RackModel(g)) == "Merge(h Merge(Ident | Circle) | h Grid Rotate) Points" && Picture(g) == before);
    // an edit elsewhere (no split) leaves it too
    Graph e = Read(head + ") |> points(1);");
    CHECK(RackAddUnit(e, 0, 0, 2, "rotate", &why) != 0);
    CHECK(Tree(RackModel(e)) == "Merge(h Merge(Ident | Circle) | h Grid) Points Rotate");
    CHECK(GraphToCode(e) == Code(head + ") |> points(1) |> rotate();"));
}

TEST(rack_group_up_to_keeps_the_picks_merge_outside)
{
    // I4: a Pick going into a group without the Merge it picks from
    Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 2, count_y: 1) |> map(rotate() |> pick(index_table(\"1\")));");
    const std::string before = GraphToCode(g);
    uint32_t node = 0;
    std::string why;
    CHECK(!RackGroupUpTo(g, TypeId(g, "map"), 0, 1, "", &node, &why) && !why.empty());
    CHECK(GraphToCode(g) == before);
    CHECK(RackGroupUpTo(g, TypeId(g, "map"), 0, 0, "", &node, &why));
}
