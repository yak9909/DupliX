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
    CHECK(ReadLayers(Read("grid();"), 0, 0, &s) && SameRows(s, Rows({Row(-1)})));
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
