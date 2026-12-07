// The Pick Layer unit (design 08 "Pick Layer"; D28): pick(..., from: layers), its rows copied from the Layers'; the
// Set Layer unit of the Merge rack (08 "Set Layer").
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "dxg5/rack2.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx8(uint32_t set = 0xff)
{
    EvalContext c;
    c.layersSet = set;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    return c;
}

bool Code(Graph* g, const std::string& code)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

uint32_t Id(const Graph& g, const std::string& key)
{
    const Node* n = g.FindKey(key);
    return n ? n->id : 0;
}

std::string Sources(const Graph& g, const EvalContext& c = Ctx8())
{
    std::string s;
    for (const auto& e : Evaluate(g, c).elements) s += (s.empty() ? "" : " ") + std::to_string(e.source + 1);
    return s;
}

std::string SpecText(const PickLayerSpec& s)
{
    std::string t = s.random ? "random " + std::to_string(s.seed) : "seq " + std::to_string(s.start);
    for (double n : s.n) t += " " + Num(n);
    if (!s.keys.empty()) {
        t += " keys";
        for (int k : s.keys) t += " " + std::to_string(k);
    }
    return t;
}

PickLayerSpec Seq(std::vector<double> n, int start = 1)
{
    PickLayerSpec s;
    s.n = n, s.start = start;
    return s;
}
PickLayerSpec Rnd(std::vector<double> n, int seed)
{
    PickLayerSpec s;
    s.random = true, s.n = n, s.seed = seed;
    return s;
}

const char* kHead = "layers = merge(layer(1), layer(2))\n";

}  // namespace

TEST(pick_layer_between_grid_and_circle)
{
    // the grid picked once, then put on the circle: every ring alike
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(0, from: layers)\n"
                                        "c = p |> circle(count: 3, radius: 1000)\noutput(c)\n"));
    CHECK(WritePickLayer(g, Id(g, "p"), Rnd({50, 50}, 3)));
    const std::string s = Sources(g);
    std::printf("  %s\n", s.c_str());
    CHECK(s.size() == 23 && s.substr(0, 7) == s.substr(8, 7) && s.substr(0, 7) == s.substr(16, 7));
}

TEST(pick_layer_at_the_end)
{
    // put on the circle first, then picked: the rings differ (the shared grid opened to its level)
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 8, count_y: 1)\nc = g |> circle(count: 3, radius: 1000)\n"
                                        "p = c |> pick(0, from: layers)\noutput(p)\n"));
    CHECK(WritePickLayer(g, Id(g, "p"), Rnd({50, 50}, 3)));
    const std::string s = Sources(g);
    std::printf("  %s\n", s.c_str());
    CHECK(s.size() == 47 && (s.substr(0, 15) != s.substr(16, 15) || s.substr(16, 15) != s.substr(32, 15)));
}

TEST(pick_layer_keeps_ids)
{
    Graph a, b;
    CHECK(Code(&a, "g = grid(count_x: 3, count_y: 2)\noutput(g)\n"));
    CHECK(Code(&b, std::string(kHead) + "g = layers |> grid(count_x: 3, count_y: 2)\np = g |> pick(0, from: layers)\noutput(p)\n"));
    CHECK(WritePickLayer(b, Id(b, "p"), Seq({1, 2})));
    const auto ea = Evaluate(a, Ctx8()).elements, eb = Evaluate(b, Ctx8()).elements;
    CHECK(ea.size() == 6 && eb.size() == 6);
    for (size_t k = 0; k < ea.size() && k < eb.size(); k++) CHECK(ea[k].id == eb[k].id);
    CHECK(Sources(b) == "1 2 2 1 2 2");
}

TEST(pick_layer_selection)
{
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(0, from: layers)\n"
                                        "q = p |> pick(0, from: layers)\noutput(q)\n"));
    CHECK(WritePickLayer(g, Id(g, "q"), Seq({0, 1})));
    SelectionSpec s;
    s.rows = {SelRow{}};
    s.rows[0].indices = "1";
    CHECK(WriteSelection(g, Id(g, "q"), s));
    CHECK(Sources(g) == "2 1 1 1");
}

TEST(pick_layer_downstream_wins)
{
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(0, from: layers)\n"
                                        "q = p |> pick(0, from: layers)\noutput(q)\n"));
    CHECK(WritePickLayer(g, Id(g, "p"), Seq({1, 0})));
    CHECK(WritePickLayer(g, Id(g, "q"), Seq({1, 1})));
    CHECK(Sources(g) == "1 2 1 2");
}

TEST(pick_layer_round_trip)
{
    Graph g;
    CHECK(Code(&g, "a = points(1)\nlayers = merge(layer(1), layer(2, count: 3), a |> points(1))\n"
                   "g = layers |> grid(count_x: 6, count_y: 1)\np = g |> pick(0, from: layers)\noutput(p)\n"));
    for (const PickLayerSpec& s : {Seq({2, 1, 0}, 3), Rnd({70, 30, 0}, 9), Rnd({10, 20, 30}, 4)}) {
        CHECK(WritePickLayer(g, Id(g, "p"), s));
        PickLayerSpec back;
        CHECK(ReadPickLayer(g, Id(g, "p"), &back));
        CHECK(SpecText(back) == SpecText(s));
        const std::string code = GraphToCode(g);
        Graph h;
        CHECK(Code(&h, code));
        CHECK(GraphToCode(h) == code);
        CHECK(ReadPickLayer(h, Id(h, "p"), &back) && SpecText(back) == SpecText(s));
        if (SpecText(back) != SpecText(s)) std::printf("  %s\n  %s\n%s", SpecText(back).c_str(), SpecText(s).c_str(), code.c_str());
    }
    std::printf("%s", GraphToCode(g).c_str());
    // the count 3 row's x 2 spreads over its 3 layers
    CHECK(WritePickLayer(g, Id(g, "p"), Seq({0, 2, 0})));
    CHECK(Sources(g) == "2 2 3 3 4 4");
    // a value that is not the shape
    Graph h;
    CHECK(Code(&h, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(index % 2, from: layers)\noutput(p)\n"));
    PickLayerSpec back;
    CHECK(!ReadPickLayer(h, Id(h, "p"), &back));
    // a row count that is not the Layers'
    CHECK(!WritePickLayer(h, Id(h, "p"), Seq({1, 1, 1})));
}

TEST(pick_layer_keys_follow_rows)
{
    // D24: the Layers' rows reordered with the keys: every copy keeps its layer
    Graph a, b;
    CHECK(Code(&a, "layers = merge(layer(1), layer(2), layer(3))\ng = layers |> grid(count_x: 60, count_y: 1)\np = g |> pick(0, from: layers)\noutput(p)\n"));
    CHECK(Code(&b, "layers = merge(layer(3), layer(1), layer(2))\ng = layers |> grid(count_x: 60, count_y: 1)\np = g |> pick(0, from: layers)\noutput(p)\n"));
    CHECK(WritePickLayer(a, Id(a, "p"), Rnd({30, 40, 30}, 3)));
    PickLayerSpec s = Rnd({30, 30, 40}, 3);
    s.keys = {32, 0, 16};
    CHECK(WritePickLayer(b, Id(b, "p"), s));
    CHECK(Sources(a) == Sources(b));
    PickLayerSpec back;
    CHECK(ReadPickLayer(b, Id(b, "p"), &back) && SpecText(back) == SpecText(s));
}

TEST(add_pick_layer)
{
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\nf = g |> fade(opacity: 50)\noutput(f)\n"));
    const uint32_t p = AddPickLayer(g, Id(g, "g"), "layers");
    CHECK(p != 0);
    PickLayerSpec s;
    CHECK(ReadPickLayer(g, p, &s) && SpecText(s) == "seq 1 1 1");
    const std::string code = GraphToCode(g);
    std::printf("%s", code.c_str());
    CHECK(code.find("layers = merge(") != std::string::npos && code.find("pick(value: index_table(\"0 1\"), from: layers)") != std::string::npos);
    CHECK(Sources(g) == "1 2 1 2");
    // the Fade now reads the pick
    CHECK(g.Find(Id(g, "f"))->In("geometry")->link.from == p);
}

TEST(pick_layer_override_note)
{
    Graph g;
    CHECK(Code(&g, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(0, from: layers)\n"
                                        "q = p |> pick(0, from: layers)\noutput(q)\n"));
    CHECK(WritePickLayer(g, Id(g, "p"), Seq({1, 1})));
    CHECK(WritePickLayer(g, Id(g, "q"), Seq({0, 1})));
    CHECK(PickLayerOverride(g, Id(g, "p")) == "Pick Layer below re-picks every copy");
    CHECK(PickLayerOverride(g, Id(g, "q")).empty());
    SelectionSpec s;
    s.rows = {SelRow{}};
    CHECK(WriteSelection(g, Id(g, "q"), s));
    CHECK(PickLayerOverride(g, Id(g, "p")).empty());
    // a Set Layer with no Selection in the Merge it flows into
    Graph h;
    CHECK(Code(&h, std::string(kHead) + "g = layers |> grid(count_x: 4, count_y: 1)\np = g |> pick(0, from: layers)\n"
                                        "b = points(2)\nm = merge(p, b)\ns = m |> set_source(0)\noutput(s)\n"));
    SetLayerSpec sl;
    sl.rows = {{1, 1}, {2, 1}};
    CHECK(WriteSetLayer(h, Id(h, "s"), sl));
    CHECK(PickLayerOverride(h, Id(h, "p")) == "Set Layer in Merge sets every copy");
}

TEST(set_layer_in_sequence)
{
    Graph g;
    CHECK(Code(&g, "a = points(2)\nb = points(2)\nm = merge(a, b)\ns = m |> set_source(0)\noutput(s)\n"));
    SetLayerSpec s;
    s.rows = {{1, 1}, {2, 1}};
    CHECK(WriteSetLayer(g, Id(g, "s"), s));
    CHECK(Sources(g) == "1 2 1 2");
    SetLayerSpec back;
    CHECK(ReadSetLayer(g, Id(g, "s"), &back) && !back.random && back.rows.size() == 2 && back.rows[1].layer == 2 && back.start == 1);
    CHECK(GraphToCode(g).find("level: leaves") == std::string::npos);
    s.start = 2, s.rows = {{1, 2}, {3, 1}};
    CHECK(WriteSetLayer(g, Id(g, "s"), s));
    CHECK(Sources(g) == "1 3 1 1");
    CHECK(ReadSetLayer(g, Id(g, "s"), &back) && back.start == 2 && back.rows.size() == 2 && back.rows[0].n == 2);
}

TEST(set_layer_random)
{
    Graph g;
    CHECK(Code(&g, "a = points(4000)\ns = a |> set_source(0)\noutput(s)\n"));
    SetLayerSpec s;
    s.random = true, s.seed = 7, s.rows = {{1, 3}, {2, 1}};
    CHECK(WriteSetLayer(g, Id(g, "s"), s));
    const std::string src = Sources(g);
    size_t ones = 0, all = 0;
    for (char c : src)
        if (c != ' ') all++, ones += c == '1';
    std::printf("  layer 1: %.3f\n", (double)ones / (double)all);
    CHECK((double)ones / (double)all > 0.72 && (double)ones / (double)all < 0.78);
    CHECK(Sources(g, Ctx8(0x1)).find('2') == std::string::npos);  // Layer 2's field empty: never taken
    SetLayerSpec back;
    CHECK(ReadSetLayer(g, Id(g, "s"), &back) && back.random && back.seed == 7 && back.rows.size() == 2 && back.rows[0].n == 3);
}

TEST(set_layer_selection)
{
    Graph g;
    CHECK(Code(&g, "a = points(4)\ns = a |> set_source(0)\noutput(s)\n"));
    SetLayerSpec s;
    s.rows = {{2, 1}};
    CHECK(WriteSetLayer(g, Id(g, "s"), s));
    SelectionSpec sel;
    sel.rows = {SelRow{}};
    CHECK(WriteSelection(g, Id(g, "s"), sel));
    CHECK(Sources(g) == "2 0 0 0");
}

TEST(set_layer_not_the_shape)
{
    // set_source values the Set Layer would not write itself read as not a Set Layer (a formula), so a rack edit
    // never rewrites them silently
    SetLayerSpec back;
    for (const char* v : {"index_table(\"0 0.5\")", "index_table(\"0 9\")", "index_table(\"0 1\", index: index * 2)",
                          "index_table(\"0 1\", index: weighted_random(\"3 1\", keys: \"16 0\", rows: \"1 2\", seed: 7))",
                          "index_table(\"0 1\", index: weighted_random(\"3 1\", rows: \"1 3\", seed: 7))",
                          "index_table(\"0 1\", index: weighted_random(\"3 1\", seed: 7))"}) {
        Graph g;
        CHECK(Code(&g, std::string("a = points(4)\ns = a |> set_source(") + v + ")\noutput(s)\n"));
        CHECK(!ReadSetLayer(g, Id(g, "s"), &back));
        if (ReadSetLayer(g, Id(g, "s"), &back)) std::printf("  read: %s\n", v);
    }
    // what it writes reads
    Graph g;
    CHECK(Code(&g, "a = points(4)\ns = a |> set_source(0)\noutput(s)\n"));
    SetLayerSpec s;
    s.random = true, s.seed = 3, s.rows = {{1, 2}, {-1, 1}, {4, 0}};
    CHECK(WriteSetLayer(g, Id(g, "s"), s));
    CHECK(ReadSetLayer(g, Id(g, "s"), &back) && back.rows.size() == 3 && back.rows[1].layer == -1 && back.rows[2].n == 0);
    Graph h;
    CHECK(Code(&h, GraphToCode(g)));
    CHECK(ReadSetLayer(h, Id(h, "s"), &back) && back.seed == 3);
}
