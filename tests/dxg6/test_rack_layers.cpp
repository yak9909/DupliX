// Plan F4b: the rack's Layers and Pick Layer (design 08 "Layers", "Pick Layer"; 04 "何を描くか").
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

LayersRow Row(int layer, int count = 1, const std::string& group = "")
{
    LayersRow r;
    r.layer = layer, r.count = count, r.group = group;
    return r;
}

LayersSpec Rows(std::vector<LayersRow> rows)
{
    LayersSpec s;
    s.rows = std::move(rows);
    return s;
}

bool SameRows(const LayersSpec& a, const LayersSpec& b)
{
    if (a.rows.size() != b.rows.size()) return false;
    for (size_t i = 0; i < a.rows.size(); i++)
        if (a.rows[i].layer != b.rows[i].layer || a.rows[i].count != b.rows[i].count || a.rows[i].group != b.rows[i].group)
            return false;
    return true;
}

// the code of `src` as the printer writes it
std::string Code(const std::string& src) { return GraphToCode(Read(src)); }

}  // namespace

TEST(layers_read_rows)
{
    LayersSpec s;
    CHECK(ReadLayers(Read("merge(layer[0], layer_range(2, count: 3), layer) |> grid();"), 0, 0, &s));
    CHECK(SameRows(s, Rows({Row(1), Row(3, 3), Row(-1)})));
    CHECK(!ReadLayers(Read("grid();"), 0, 0, &s));  // nothing at the head: no Layers (D51)
    CHECK(ReadLayers(Read("layer |> grid();"), 0, 0, &s) && SameRows(s, Rows({Row(-1)})));
    CHECK(ReadLayers(Read("layer[4] |> grid();"), 0, 0, &s) && SameRows(s, Rows({Row(5)})));
    // a group as a row (the reader puts the call before the merge)
    CHECK(ReadLayers(Read("ring = () => circle(count: 3);\nmerge(layer[0], ring()) |> grid();"), 0, 0, &s));
    CHECK(SameRows(s, Rows({Row(1), Row(-1, 1, "ring")})));
}

TEST(layers_write_round_trip)
{
    Graph g = Read("grid();");
    CHECK(WriteLayers(g, 0, 0, Rows({Row(1), Row(2)})));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> grid();"));
    LayersSpec s;
    CHECK(ReadLayers(g, 0, 0, &s) && SameRows(s, Rows({Row(1), Row(2)})));
    CHECK(WriteLayers(g, 0, 0, Rows({Row(-1)})));
    CHECK(GraphToCode(g) == Code("layer |> grid();"));  // a This Layer row stays (D51)
    CHECK(WriteLayers(g, 0, 0, LayersSpec{}));
    CHECK(GraphToCode(g) == Code("grid();"));
    CHECK(WriteLayers(g, 0, 0, Rows({Row(3)})));
    CHECK(GraphToCode(g) == Code("layer[2] |> grid();"));
    CHECK(WriteLayers(g, 0, 0, Rows({Row(2, 3), Row(-1)})));
    CHECK(GraphToCode(g) == Code("merge(layer_range(1, count: 3), layer) |> grid();"));
    // a group row reads back the same
    Graph h = Read("ring = () => circle(count: 3);\ngrid();");
    CHECK(WriteLayers(h, 0, 0, Rows({Row(1), Row(-1, 1, "ring")})));
    CHECK(ReadLayers(h, 0, 0, &s) && SameRows(s, Rows({Row(1), Row(-1, 1, "ring")})));
    Graph again;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(GraphToCode(h), Graph(), &again, &errors, &notes));
    CHECK(ReadLayers(again, 0, 0, &s) && SameRows(s, Rows({Row(1), Row(-1, 1, "ring")})));
}

TEST(layers_write_keeps_merge_id)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid();");
    const uint32_t m = TypeId(g, "merge");
    CHECK(WriteLayers(g, 0, 0, Rows({Row(1), Row(2), Row(3)})));
    CHECK(TypeId(g, "merge") == m);
    CHECK(g.Find(m) && g.Find(m)->results.size() == 3);
}

TEST(layers_in_lane)
{
    Graph g = Read("grid() |> merge(layer[0] |> points(2), ident);");
    const uint32_t m = TypeId(g, "merge");
    CHECK(WriteLayers(g, m, 0, Rows({Row(-1)})));
    CHECK(GraphToCode(g) == Code("grid() |> merge(layer |> points(2), ident);"));
    LayersSpec s;
    CHECK(ReadLayers(g, m, 0, &s) && SameRows(s, Rows({Row(-1)})));
    CHECK(!ReadLayers(g, m, 1, &s));
    CHECK(WriteLayers(g, m, 1, Rows({Row(1)})));
    CHECK(GraphToCode(g) == Code("grid() |> merge(layer |> points(2), layer[0] |> ident());"));
    CHECK(WriteLayers(g, m, 0, Rows({})));
    CHECK(!ReadLayers(g, m, 0, &s));
    CHECK(GraphToCode(g) == Code("grid() |> merge(points(2), layer[0] |> ident());"));
}

TEST(layers_write_refuses)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid();");
    const std::string before = GraphToCode(g);
    CHECK(!WriteLayers(g, 0, 0, Rows({Row(9)})));
    CHECK(!WriteLayers(g, 0, 0, Rows({Row(1, 0)})));
    CHECK(!WriteLayers(g, 0, 0, Rows({Row(-1, 1, "nope")})));
    CHECK(GraphToCode(g) == before);
}

// ---- Pick Layer (Task 2) ----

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
        CHECK(u[2].kind == RackUnit::Call && u[2].name == "Pick Layer");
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
    LayersSpec s;
    CHECK(ReadPickLayerCandidates(g, TypeId(g, "pick"), &s) && s.rows.size() == 2);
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

TEST(add_pick_layer_below)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> rotate();");
    CHECK(AddPickLayer(g, TypeId(g, "grid")) != 0);
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> rotate();"));
    Graph h = Read("grid() |> rotate();");
    CHECK(AddPickLayer(h, TypeId(h, "grid")) == 0);
    CHECK(GraphToCode(h) == Code("grid() |> rotate();"));
}

TEST(pick_layer_override_note)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> circle(count: 3) |> pick(index_table(\"0 1 1\"));");
    const uint32_t top = TypeId(g, "pick"), below = TypeId(g, "pick", 1);
    uint32_t target = 0;
    CHECK(PickLayerOverride(g, top, &target) == "Pick Layer below re-picks every copy" && target == below);
    CHECK(PickLayerOverride(g, below, &target) == "");
    Graph h = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> pick(index_table(\"1 0\"), selection: @index > 0);");
    CHECK(PickLayerOverride(h, TypeId(h, "pick"), &target) == "");
    Graph s = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> merge(ident, circle(count: 2)) |> set_layer(1);");
    CHECK(PickLayerOverride(s, TypeId(s, "pick"), &target) == "Set Layer below sets every copy" && target == TypeId(s, "set_layer"));
}

TEST(rack_layer_sequence)
{
    const Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 0 1\"));");
    CHECK(RackLayerSequence(g, TypeId(g, "pick")) == "1 1 2 \xE2\x94\x82 1 1 \xE2\x80\xA6   (row by row \xE2\x86\x92)");
    const Graph c = Read("merge(layer[0], layer) |> circle() |> pick(index_table(\"0 1\"));");
    CHECK(RackLayerSequence(c, TypeId(c, "pick")) == "1 This Layer \xE2\x94\x82 1 \xE2\x80\xA6   (copy by copy \xE2\x86\x92)");
}

// ---- Layers edits carry the Pick Layers (Task 3) ----

TEST(set_layers_follows_picks)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> circle(count: 2) |> pick(index_table(\"1\"));");
    const uint32_t top = TypeId(g, "pick"), below = TypeId(g, "pick", 1);
    std::string why;
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(1), Row(2), Row(3)}), {0, 1, -1}, &why));
    PickLayerSpec a, b;
    CHECK(ReadPickLayer(g, top, &a) && a.n == std::vector<double>({1, 1, 1}));
    CHECK(ReadPickLayer(g, below, &b) && b.n == std::vector<double>({0, 1, 0}));
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(2), Row(1), Row(3)}), {1, 0, 2}, &why));
    CHECK(ReadPickLayer(g, below, &b) && b.n == std::vector<double>({1, 0, 0}));
}

TEST(set_layers_second_row_adds_pick)
{
    Graph g = Read("grid() |> rotate();");
    std::string why;
    CHECK(!RackSetLayers(g, 0, 0, Rows({Row(1), Row(2)}), {-1, -1}, &why));  // no Layers yet (D51)
    g = Read("layer |> grid() |> rotate();");
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(1), Row(2)}), {-1, -1}, &why));
    CHECK(GraphToCode(g) == Code("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\")) |> rotate();"));
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(1), Row(2), Row(3)}), {0, 1, -1}, &why));
    CHECK(TypeId(g, "pick", 1) == 0);
}

TEST(set_layers_back_to_this_layer_drops_picks)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\"))"
                   " |> merge(merge(layer[2], layer[3]) |> points(1) |> pick(index_table(\"0 1\")), ident) |> rotate();");
    std::string why;
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(-1)}), {-1}, &why));
    CHECK(GraphToCode(g) == Code("layer |> grid() |> merge(merge(layer[2], layer[3]) |> points(1) |> pick(index_table(\"0 1\")), ident) |> rotate();"));
}

TEST(set_layers_random_adds_mean_and_keeps_keys)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(weighted_random(\"70 30\", seed: 1, rows: \"0 1\"));");
    const uint32_t p = TypeId(g, "pick");
    std::string why;
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(1), Row(2), Row(3)}), {0, 1, -1}, &why));
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({70, 30, 50}) && s.keys.empty());
    CHECK(RackSetLayers(g, 0, 0, Rows({Row(2), Row(3)}), {1, 2}, &why));
    CHECK(ReadPickLayer(g, p, &s) && s.n == std::vector<double>({30, 50}) && s.keys == std::vector<int>({16, 32}));
}

TEST(set_layers_refused_leaves_graph)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid() |> pick(index_table(\"0 1\"));");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(!RackSetLayers(g, 0, 0, Rows({Row(1), Row(2)}), {0}, &why) && !why.empty());
    CHECK(GraphToCode(g) == before);
    Graph h = Read("grid() |> merge(points(2), ident);");
    CHECK(!RackSetLayers(h, TypeId(h, "merge"), 0, Rows({Row(1)}), {-1}, &why));
}

// ---- final review of plan F4b ----

TEST(set_layers_drop_pick_alone_in_a_lane)
{
    // C1: a lane whose only unit was the dropped Pick Layer keeps a unit that changes nothing, and the code reads back
    for (const char* src : {"merge(layer[0], layer[1]) |> grid() |> map(pick(index_table(\"0 1\")));",
                            "merge(layer[0], layer[1]) |> grid() |> merge(pick(index_table(\"0 1\")), ident) |> rotate();"}) {
        Graph g = Read(src);
        std::string why;
        CHECK(RackSetLayers(g, 0, 0, Rows({Row(-1)}), {-1}, &why));
        Graph again;
        std::vector<Diag> errors, notes;
        CHECK(CodeToGraph(GraphToCode(g), Graph(), &again, &errors, &notes));
        CHECK(TypeId(g, "pick") == 0);
    }
}

TEST(layers_one_group_row)
{
    // I2: a lone group row reads back as a group row
    Graph g = Read("ring = () => circle(count: 3);\ngrid();");
    CHECK(WriteLayers(g, 0, 0, Rows({Row(-1, 1, "ring")})));
    LayersSpec s;
    CHECK(ReadLayers(g, 0, 0, &s) && SameRows(s, Rows({Row(-1, 1, "ring")})));
    Graph again;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(GraphToCode(g), Graph(), &again, &errors, &notes));
    CHECK(ReadLayers(again, 0, 0, &s) && SameRows(s, Rows({Row(-1, 1, "ring")})));
}

// ---- Set Layer (plan F4d Task 1) ----

namespace {

SetLayerSpec SetRows(std::vector<SetLayerRow> rows, bool random = false, int start = 1, int seed = 0)
{
    SetLayerSpec s;
    s.rows = std::move(rows), s.random = random, s.start = start, s.seed = seed;
    return s;
}
bool SameSet(const SetLayerSpec& a, const SetLayerSpec& b)
{
    if (a.random != b.random || a.rows.size() != b.rows.size() || (!a.random && a.start != b.start) || (a.random && a.seed != b.seed))
        return false;
    for (size_t i = 0; i < a.rows.size(); i++)
        if (a.rows[i].layer != b.rows[i].layer || a.rows[i].n != b.rows[i].n) return false;
    return true;
}

}  // namespace

TEST(set_layer_in_sequence)
{
    const Graph g = Read("grid() |> merge(ident, circle(count: 2)) |> set_layer(index_table(\"0 0 2\", offset: 1));");
    SetLayerSpec s;
    CHECK(ReadSetLayer(g, TypeId(g, "set_layer"), &s));
    CHECK(SameSet(s, SetRows({{1, 2}, {3, 1}}, false, 2)));
    const auto u = RackModel(g);
    CHECK(!u.empty() && u.back().kind == RackUnit::Call && u.back().name == "Set Layer");
    if (!u.empty()) CHECK(u.back().fields.size() == 1 && u.back().fields[0].selection);
}

TEST(set_layer_random)
{
    const Graph g = Read("grid() |> merge(ident, circle(count: 2))"
                         " |> set_layer(index_table(\"0 -1\", index: weighted_random(\"70 30\", seed: 4, rows: \"0 -1\")));");
    SetLayerSpec s;
    CHECK(ReadSetLayer(g, TypeId(g, "set_layer"), &s));
    CHECK(SameSet(s, SetRows({{1, 70}, {-1, 30}}, true, 1, 4)));
}

TEST(set_layer_write_round_trip)
{
    for (const char* src : {"grid() |> merge(ident, circle(count: 2)) |> set_layer(index_table(\"0 0 2\", offset: 1));",
                            "grid() |> merge(ident, circle(count: 2))"
                            " |> set_layer(index_table(\"0 -1\", index: weighted_random(\"70 30\", seed: 4, rows: \"0 -1\")));"}) {
        Graph g = Read(src);
        const std::string before = GraphToCode(g);
        SetLayerSpec s;
        CHECK(ReadSetLayer(g, TypeId(g, "set_layer"), &s));
        CHECK(WriteSetLayer(g, TypeId(g, "set_layer"), s));
        CHECK(GraphToCode(g) == before);
    }
    const Graph f = Read("grid() |> merge(ident, circle(count: 2)) |> set_layer(@index);");
    SetLayerSpec s;
    CHECK(!ReadSetLayer(f, TypeId(f, "set_layer"), &s));
    CHECK(!RackModel(f).empty() && RackModel(f).back().kind == RackUnit::Text);
}

TEST(set_layer_write_refuses)
{
    Graph g = Read("grid() |> merge(ident, circle(count: 2)) |> set_layer(index_table(\"0\"));");
    const uint32_t s = TypeId(g, "set_layer");
    const std::string before = GraphToCode(g);
    CHECK(!WriteSetLayer(g, s, SetRows({})));
    CHECK(!WriteSetLayer(g, s, SetRows({{9, 1}})));
    CHECK(!WriteSetLayer(g, s, SetRows({{1, 1.5}})));
    CHECK(!WriteSetLayer(g, s, SetRows({{1, -1}}, true)));
    CHECK(!WriteSetLayer(g, TypeId(g, "grid"), SetRows({{1, 1}})));
    CHECK(GraphToCode(g) == before);
}

TEST(set_layer_sequence)
{
    Graph g = Read("grid() |> merge(ident, circle(count: 2)) |> set_layer(index_table(\"0\"));");
    const uint32_t s = TypeId(g, "set_layer");
    CHECK(WriteSetLayer(g, s, SetRows({{1, 2}, {3, 1}})));
    CHECK(RackLayerSequence(g, s) == "1 1 3 \xE2\x94\x82 1 1 \xE2\x80\xA6   (copy by copy \xE2\x86\x92)");
}

TEST(set_layer_refuses_equal_neighbours)
{
    // I3: two In sequence rows of one layer side by side would read back as one row
    Graph g = Read("grid() |> merge(ident, circle(count: 2)) |> set_layer(index_table(\"0\"));");
    const std::string before = GraphToCode(g);
    CHECK(!WriteSetLayer(g, TypeId(g, "set_layer"), SetRows({{1, 1}, {1, 1}})));
    CHECK(GraphToCode(g) == before);
    CHECK(WriteSetLayer(g, TypeId(g, "set_layer"), SetRows({{1, 1}, {1, 1}}, true)));  // Random keeps both rows
}
