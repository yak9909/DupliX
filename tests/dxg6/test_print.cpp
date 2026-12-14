// Plan E Task 10: writing the graph as code (design 05 "書き出し") and the round trips.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/graph.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

// code in the fixed form: reading and writing it gives the same text
const char* kFixed[] = {
    // 05 "書き方"
    "ring = (count: 6) => circle(count: count, radius: 20);\n"
    "tilt = @index * 15;\n"
    "\n"
    "// each copy of the grid\n"
    "ring(count: i1)\n"
    "  |> grid(count_x: i1, count_y: i1, spacing_x: m2, spacing_y: m2)\n"
    "  // turn each\n"
    "  |> map(rotate(rotation: vec(0, 0, tilt)))\n"
    "  |> @{ @y = @y + sin(time * 2 + @index * 0.4) * 10 };\n",
    // 05 "グループ"
    "h = () => points(count: 5);\n"
    "ring = (count: 6, radius: 20) => circle(count: count, radius: radius)\n"
    "  |> rotate(rotation: vec(0, 0, 15));\n"
    "\n"
    "merge(\n"
    "    h() |> grid(count_x: 3),\n"
    "    h() |> line(count: 4),\n"
    "    ring(count: i1)\n"
    ");\n",
    // Review Focus 1
    "h = () => points();\n"
    "\n"
    "merge(\n"
    "    layer[0],\n"
    "    layer[1]\n"
    ")\n"
    "  |> h()\n"
    "  |> merge(\n"
    "         ident(),\n"
    "         circle(count: 3)\n"
    "     )\n"
    "  |> circle(count: 4)\n"
    "  |> pick(value: @index % 2);\n",
    "h = () => points();\n"
    "\n"
    "merge(\n"
    "    layer[0],\n"
    "    layer[1]\n"
    ")\n"
    "  |> merge(\n"
    "         h() |> ident(),\n"
    "         h() |> circle(count: 3)\n"
    "     )\n"
    "  |> circle(count: 4)\n"
    "  |> pick(value: @index % 2);\n",
    // Review Focus 2
    "tilt = @index * 15;\n"
    "\n"
    "grid(count_x: 3, count_y: 1)\n"
    "  |> map(rotate(rotation: vec(0, 0, tilt)));\n",
    // the candidate merge whose lanes share a group call
    "h = () => points(count: 2);\n"
    "\n"
    "merge(\n"
    "    h() |> grid(),\n"
    "    h() |> line()\n"
    ")\n"
    "  |> pick(value: 1);\n",
    // arguments and values
    "p = (a: 1, b: @index + 2);\n"
    "\n"
    "layer_range(k: 1, count: 3)\n"
    "  |> points(count: 4)\n"
    "  |> set_attr(selection: @index > 0, @{ @x = p.b * 2.5; @k = random(seed: 3) })\n"
    "  |> flatten(levels: 1..2)\n"
    "  |> map(level: leaves, order: -@index, points(count: @index) |> fade(opacity: 50))\n"
    "  |> iterate(count: 3, ident())\n"
    "  |> grid(spacing_x: math_add(m1, 2.0))\n"
    "  |> set_layer(value: 3);\n",
};

// the test programs of Tasks 7 and 8 (written in any form)
const char* kPrograms[] = {
    "layer[0] |> points(5);",
    "grid(count_x: 3, count_y: 1, spacing_x: 100);",
    "circle(count: 4, radius: 100 + @index * 10);",
    "repeat(count: 3, step: affine(position: vec(10, 0, 0)));",
    "circle(count: 3, radius: 10) |> grid(count_x: 2, count_y: 1, spacing_x: 100);",
    "points(5) |> delete(selection: @index % 2 == 1);",
    "layer[0] |> merge(ident, circle(count: 3));",
    "points(2) |> merge(ident, layer[2] |> points(3));",
    "merge(layer[0], layer[1]) |> grid(count_x: 6, count_y: 1) |> pick(@index % 2);",
    "merge(layer[0], layer[1]) |> merge(ident, circle(count: 3)) |> circle(count: 4) |> pick(@index % 2);",
    "points(1) |> @{ @x = 10; @y = 20 } |> @{ @x = @y; @y = @x };",
    "points(3) |> set_attr(selection: @index == 1, @{ @x = 5 });",
    "h = () => points(2) |> @{ @x = random() * 100 };\nmerge(h(), h());",
    "circle(count: 3) |> grid(count_x: 2, count_y: 2) |> @{ @z = 5 } |> flatten();",
    "merge(layer[0] |> points(2), points(2)) |> set_layer(3);",
    "layer_range(0, count: 4) |> points(1);",
    "ring = (n: 6) => circle(count: n, radius: 20);\nring(n: 3) |> grid(count_x: 2, count_y: 1);",
    "layer[0] |> points(3) |> map(points(@index));",
    "points(3) |> map(points(2) |> move(position: vec(@index * 20, 0, 0)));",
    "grid(count_x: 3, count_y: 2) |> map(@{ @y = @y + @index });",
    "circle(count: 3) |> grid(count_x: 2, count_y: 1) |> map(level: 2, @{ @x = @x + @index.0 * 1000 });",
    "points(3) |> map(order: -@index, @{ @x = @index });",
    "points(4) |> map(selection: @index < 2, points(3));",
    "points(3) |> @{ @x = @index * 10 } |> map(@{ @y = at(this, @index - 1).x });",
    "points(1) |> iterate(count: 4, map(level: leaves, points(2) |> move(position: vec(@iteration * 10, 0, 0))));",
    "j = (seed: 0) => points(3) |> @{ @x = random() };\nh = (seed: 0) => j();\nh(seed: 5);",
    "a = 1;\nb = a + 1;\nc = b * 2;\npoints(c);",
};

std::string Write(const std::string& code) { return GraphToCode(Read(code)); }

std::vector<int> Layers(const std::string& code)
{
    std::vector<int> out;
    for (const auto& e : Run(code)) out.push_back(e.source);
    return out;
}

}  // namespace

TEST(print_round_trip_code)
{
    for (const char* c : kFixed) {
        const std::string w = Write(c);
        if (w != c) std::printf("--- want\n%s--- got\n%s", c, w.c_str());
        CHECK(w == c);
    }
    for (const char* c : kPrograms) {
        const std::string once = Write(c);
        const std::string twice = Write(once);
        if (once != twice) std::printf("--- once\n%s--- twice\n%s", once.c_str(), twice.c_str());
        CHECK(!once.empty() && once == twice);
    }
}

TEST(print_round_trip_graph)
{
    for (const char* c : kPrograms) {
        const Graph a = Read(c);
        const Graph b = Read(GraphToCode(a));
        std::string why;
        CHECK(SameGraph(a, b, &why));
        if (!why.empty()) std::printf("  %s: %s\n", c, why.c_str());
        // the same drawing
        const auto ea = Evaluate(a, TestCtx()).elements, eb = Evaluate(b, TestCtx()).elements;
        CHECK(ea.size() == eb.size());
        for (size_t k = 0; k < ea.size() && k < eb.size(); k++) {
            CHECK(ea[k].id == eb[k].id && ea[k].source == eb[k].source);
            for (int i = 0; i < 3; i++) CHECK(ea[k].pos[i] == eb[k].pos[i]);
        }
    }
    std::string why;
    CHECK(!SameGraph(Read("points(2);"), Read("points(3);"), &why) && !why.empty());
}

TEST(print_pick_target_survives)
{
    for (const char* c : {kFixed[2], kFixed[3]}) {
        const std::vector<int> before = Layers(c);
        const std::vector<int> after = Layers(Write(Write(c)));
        CHECK(before.size() == 16 && before == after);
        for (size_t k = 0; k < before.size(); k++) CHECK(before[k] == (int)(k % 2));
    }
}

TEST(print_shared_and_unused)
{
    // the node view's form: one points wired into two units, and a grid wired to nothing
    Graph g;
    const uint32_t out = AddNode(g, "output", 300, 0);
    const uint32_t p = AddNode(g, "points", 0, 0);
    const uint32_t t = AddNode(g, "grid", 100, 50);
    const uint32_t pl = AddNode(g, "place", 200, 0);
    const uint32_t lone = AddNode(g, "grid", 0, 200);
    g.Find(t)->In("geometry")->link = {p, 0, 0};
    g.Find(pl)->In("geometry")->link = {p, 0, 0};
    g.Find(pl)->In("template")->link = {t, 0, 0};
    g.Find(out)->In("geometry")->link = {pl, 0, 0};
    (void)lone;
    const std::string code = GraphToCode(g);
    CHECK(code.find("shared_1 = () => points();") != std::string::npos);
    CHECK(code.find("unused_1 = () => grid();") != std::string::npos);
    const Graph r = Read(code);
    CHECK(GraphToCode(r) == code);
    // the unused grid is a node wired to nothing again, not a group
    CHECK(!FindUserGroup(r, "unused_1"));
    int grids = 0;
    for (const Node& n : r.nodes)
        if (n.type == "grid") grids++;
    CHECK(grids == 2);
    std::string why;
    CHECK(SameGraph(r, Read(GraphToCode(r)), &why));
    // the same drawing as the node view's graph
    const auto a = Evaluate(g, TestCtx()).elements, b = Evaluate(r, TestCtx()).elements;
    CHECK(a.size() == b.size() && !a.empty());
    for (size_t k = 0; k < a.size() && k < b.size(); k++) CHECK(a[k].id == b[k].id);
}

TEST(print_is_deterministic)
{
    for (const char* c : kPrograms) {
        Graph g = Read(c);
        const std::string a = GraphToCode(g);
        CHECK(GraphToCode(g) == a);
        std::reverse(g.nodes.begin(), g.nodes.end());
        CHECK(GraphToCode(g) == a);
    }
}

// final review I4: Index Table and Weighted Random carry their tables through code, and the formula reads them
namespace {
std::string Sources(const Graph& g)
{
    std::string s;
    for (const auto& x : Evaluate(g, TestCtx()).elements) s += std::to_string(x.source);
    return s;
}
// a grid of 4 over 2 layers whose pick takes a node of `type` with `text`
Graph PickFromNode(const char* type, const char* text, int seed = 0)
{
    Graph g = Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick();");
    uint32_t pick = 0;
    for (const Node& n : g.nodes)
        if (n.type == "pick") pick = n.id;
    const uint32_t t = AddNode(g, type, 0, 0);
    g.Find(t)->text = text;
    if (seed) g.Find(t)->In("seed")->value = Value::I(seed);
    g.Find(pick)->In("value")->link = {t, 0, 0};
    return g;
}
}  // namespace

TEST(print_tables_round_trip)
{
    CHECK(Sources(Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 1\"));")) == "0101");
    CHECK(Sources(Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"1 1 0\", offset: 1));")) ==
          "1011");
    for (const Graph& g : {PickFromNode("index_table", "0 1"), PickFromNode("index_table", "1 1 0"),
                           PickFromNode("weighted_random", "3 1\nrows:0 1", 7)}) {
        const std::string code = GraphToCode(g);
        const Graph back = Read(code);
        CHECK(Sources(back) == Sources(g));
        std::string why;
        CHECK(SameGraph(g, back, &why));
        if (Sources(back) != Sources(g)) std::printf("  %s\n", code.c_str());
    }
    std::string why;
    CHECK(!SameGraph(PickFromNode("index_table", "0 1"), PickFromNode("index_table", "1 1 0"), &why));
    CHECK(GraphToCode(PickFromNode("index_table", "0 1")).find("index_table(\"0 1\")") != std::string::npos);
    // a formula with a table goes through the stored form
    const Graph coded = Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"1 0\"));");
    Graph stored;
    CHECK(Parse(Serialize(coded), &stored));
    CHECK(Sources(stored) == "1010");
    // the weighted random written in code gives the node's numbers
    CHECK(Sources(Read("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(weighted_random(\"3 1\", seed: 7));")) ==
          Sources(PickFromNode("weighted_random", "3 1", 7)));
}

// final review minor 3: the node view's at / bounds / reduce with a geometry go through code
namespace {
// `code`, with a value node of `type` (reading a grid of 3 x 1, or 4 x 1 for reduce) wired into node `into`'s `input`
Graph WithReader(const char* code, const char* into, const char* input, const char* type, int output = 0)
{
    Graph g = Read(code);
    uint32_t to = 0;
    for (const Node& n : g.nodes)
        if (n.type == into) to = n.id;
    const uint32_t grid = AddNode(g, "grid", 0, 0);
    g.Find(grid)->In("count_x")->value = Value::I(std::string(type) == "reduce" ? 4 : 3);
    g.Find(grid)->In("count_y")->value = Value::I(1);
    const uint32_t r = AddNode(g, type, 0, 0);
    g.Find(r)->In("geometry")->link = {grid, 0, 0};
    if (std::string(type) == "at") g.Find(r)->In("index")->value = Value::I(2), g.Find(r)->In("value")->expr = "@x";
    if (std::string(type) == "bounds") g.Find(r)->In("value")->expr = "@position";
    if (std::string(type) == "reduce") g.Find(r)->In("value")->expr = "@index";
    g.Find(to)->In(input)->link = {r, output, 0};
    return g;
}
std::vector<double> Xs(const Graph& g)
{
    std::vector<double> x;
    for (const auto& e : Evaluate(g, TestCtx()).elements) x.push_back(e.pos[0]);
    return x;
}
}  // namespace

TEST(print_geometry_readers_round_trip)
{
    const Graph cases[] = {
        WithReader("grid(count_x: 2, count_y: 1);", "grid", "spacing_x", "at"),
        WithReader("grid(count_x: 2, count_y: 1);", "grid", "spacing_x", "reduce"),
        WithReader("points(1) |> move();", "move", "position", "bounds", 1),
    };
    // the last copy's x: spacing 100 (the x of the grid's 3rd copy) -> 50; spacing 0+1+2+3 -> 3; the grid's max x -> 100
    const double want[] = {50, 3, 100};
    for (size_t k = 0; k < 3; k++) {
        const std::vector<double> before = Xs(cases[k]);
        CHECK(!before.empty() && before.back() == want[k]);
        const std::string code = GraphToCode(cases[k]);
        const Graph back = Read(code);
        CHECK(Xs(back) == before);
        std::string why;
        CHECK(SameGraph(cases[k], back, &why));
        if (Xs(back) != before) std::printf("  %s\n", code.c_str());
    }
}

// final review minor 4: finding the units wired to nothing is not quadratic in the nodes
TEST(print_many_unused_units_fast)
{
    Graph g = Read("points(1);");
    for (int k = 0; k < 20000; k++) {
        const uint32_t id = AddNode(g, "points", k, 0);
        g.Find(id)->In("count")->value = Value::I(2);
    }
    const auto t0 = std::chrono::steady_clock::now();
    const std::string code = GraphToCode(g);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  GraphToCode, 20000 unused units: %.3f s\n", sec);
    CHECK(code.find("unused_20000 = ") != std::string::npos);
    CHECK(sec < 1.0);
}

// G2a M5 (plan G3b2 Task 6): a lane's former result left without a wire stays through Code / Apply, as an unused
// unit of the drawn body does
TEST(print_keeps_unwired_node_in_lane)
{
    Graph g = Read("grid() |> map(rotate() |> scale());");
    uint32_t map = 0, rotate = 0, scale = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "map") map = n.id;
        if (n.type == "rotate") rotate = n.id;
        if (n.type == "scale") scale = n.id;
    }
    std::string why;
    CHECK(map && rotate && scale && SetLaneResult(g, map, 0, rotate, &why));
    Graph back;
    std::vector<Diag> errors;
    CHECK(CodeToGraph(GraphToCode(g), g, &back, &errors, nullptr));
    // the code cannot name a lane for an unused unit: it comes back in the drawn body, not lost; nothing else doubles
    // and the picture is the same
    int scales = 0, rotates = 0;
    for (const Node& n : back.nodes) scales += n.type == "scale", rotates += n.type == "rotate";
    CHECK(scales == 1 && rotates == 1);
    CHECK(FormatElements(Evaluate(g, TestCtx())) == FormatElements(Evaluate(back, TestCtx())));
}

// G3b2 final review P1: a math node wired into two inputs is a value statement with its name (the loop that wrote them
// erased and re-inserted the map entry it stood on)
TEST(print_math_used_twice_reads_back)
{
    Graph g = Read("grid() |> move(position: vec(0, 0, 0));");
    uint32_t grid = 0;
    for (const Node& n : g.nodes)
        if (n.type == "grid") grid = n.id;
    const uint32_t add = AddNodeAt(g, "math_add", -600, 0);
    CHECK(SetConst(g, add, "a", 2) && SetConst(g, add, "b", 3));
    std::string why;
    CHECK(Connect(g, add, 0, grid, "count_x", &why) && Connect(g, add, 0, grid, "count_y", &why));
    const std::string code = GraphToCode(g);
    Graph back;
    std::vector<Diag> errors;
    CHECK(CodeToGraph(code, g, &back, &errors, nullptr));
    if (!errors.empty()) std::printf("%s\n  %s\n", code.c_str(), errors[0].msg.c_str());
    CHECK(FormatElements(Evaluate(g, TestCtx())) == FormatElements(Evaluate(back, TestCtx())));
}

// G3b2 final review C1: a container whose output is wired to nothing does not double on each Code / Apply
TEST(print_unwired_container_stays_one)
{
    Graph g = Read("grid() |> map(rotate() |> scale());");
    const Node* out = g.OutputNode();
    CHECK(out != nullptr);
    if (out) g.Find(out->id)->In("geometry")->link = {};
    for (int pass = 0; pass < 2; pass++) {
        Graph back;
        std::vector<Diag> errors;
        CHECK(CodeToGraph(GraphToCode(g), g, &back, &errors, nullptr));
        g = back;
    }
    int rotates = 0, scales = 0, maps = 0;
    for (const Node& n : g.nodes) rotates += n.type == "rotate", scales += n.type == "scale", maps += n.type == "map";
    CHECK(rotates == 1 && scales == 1 && maps == 1);
}

// G3b2 final review I1: values an unwired lane unit reads come out written too
TEST(print_unwired_lane_unit_with_value)
{
    Graph g = Read("grid() |> map(rotate() |> scale());");
    uint32_t map = 0, rotate = 0, scale = 0, grid = 0;
    for (const Node& n : g.nodes) {
        if (n.type == "map") map = n.id;
        if (n.type == "rotate") rotate = n.id;
        if (n.type == "scale") scale = n.id;
        if (n.type == "grid") grid = n.id;
    }
    std::string why;
    CHECK(SetLaneResult(g, map, 0, rotate, &why));
    const uint32_t add = AddNodeAt(g, "math_add", -600, 0);
    CHECK(SetConst(g, add, "a", 2) && SetConst(g, add, "b", 3));
    CHECK(Connect(g, add, 0, grid, "count_x", &why) && Connect(g, add, 0, scale, "scale", &why));
    const std::string code = GraphToCode(g);
    Graph back;
    std::vector<Diag> errors;
    CHECK(CodeToGraph(code, g, &back, &errors, nullptr));
    if (!errors.empty()) std::printf("%s\n  %s\n", code.c_str(), errors[0].msg.c_str());
}
