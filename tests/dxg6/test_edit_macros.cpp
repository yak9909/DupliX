// Plan F1 Task 4: macros in the editor (from tests/dxg5/test_edit.cpp, test_edit5.cpp and test_editor_values.cpp).
#include <algorithm>
#include <cmath>
#include <string>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t FindType(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}

// an Expression `s = m3 / 100` at (250, 290) whose m3 comes from a Macro node at (20, 290), as the old preset had it
Graph ScaleFormula(uint32_t* expr, uint32_t* macro)
{
    Graph g;
    *expr = AddNodeAt(g, "expr", 250, 290);
    *macro = PlaceMacroNode(g, false, 2, 20, 290);
    std::string why;
    CHECK(SetFormula(g, *expr, "s = m3 / 100", &why));
    return g;
}

}  // namespace

TEST(expose_int_for_count)
{
    Graph g;
    const uint32_t c = AddNodeAt(g, "circle", 0, 0);
    const uint32_t o = AddNodeAt(g, "output", 300, 0);
    std::string why;
    CHECK(Connect(g, c, 0, o, "geometry", &why));
    MacroWrite w;
    CHECK(Expose(g, c, "count", &w));
    CHECK(w.kind == MacroKind::Int && w.k == 0 && w.value == 12);
    CHECK(g.Find(g.Find(c)->In("count")->link.from)->type == "int_macro");
    CHECK(g.intMacros[0].name == "Count");
    CHECK(Expose(g, c, "radius", &w));
    CHECK(w.kind == MacroKind::Float && w.k == 0 && w.value == 300);
    CHECK(g.macros[0].name == "Radius" && g.macros[0].sliderMax >= 1000);
    CHECK(Expose(g, c, "sweep", &w) && w.k == 1 && g.macros[1].name == "Sweep");
    const uint32_t fib = AddNodeAt(g, "fibonacci", 0, 100);
    CHECK(!Expose(g, fib, "shape", &w));  // a choice
    CHECK(UsedMacros(g) == 3u && UsedIntMacros(g) == 1u);
}

TEST(expose_vector_takes_f3m)
{
    Graph g;
    g.float3Macros[0].name = "Reserved";
    const uint32_t move = AddNodeAt(g, "move", 0, 0);
    MacroWrite w;
    CHECK(Expose(g, move, "position", &w));
    const Node* macro = g.Find(g.Find(move)->In("position")->link.from);
    CHECK(macro && macro->type == "f3_macro" && macro->setting == 2);
    CHECK(w.kind == MacroKind::Float3 && w.k == 1);
    CHECK(w.value3.x == 0 && w.value3.y == 0 && w.value3.z == 0);
    CHECK(g.float3Macros[0].name == "Reserved");
    const MacroSetting& m = g.float3Macros[1];
    CHECK(m.name == "Position" && m.sliderMin == -1000 && m.sliderMax == 1000);
    CHECK(UsedMacrosK(g, MacroKind::Float3) == 2u);
    CHECK(!LinkMacroK(g, move, "position.x", MacroKind::Float3, 0));
}

TEST(expose_macro3_requires_unwired_components_and_extends_range)
{
    Graph g;
    const uint32_t scale = AddNodeAt(g, "scale", 0, 0);
    CHECK(LinkMacro(g, scale, "scale.x", false, 0));
    const std::string wired = Serialize(g);
    CHECK(!Expose(g, scale, "scale", nullptr));
    CHECK(Serialize(g) == wired);
    CHECK(Disconnect(g, scale, "scale.x"));
    g.Find(scale)->In("scale")->value = Value::V({-25, 60, 450});
    MacroWrite w;
    CHECK(Expose(g, scale, "scale", &w) && w.kind == MacroKind::Float3 && w.k == 0);
    CHECK(w.value3.x == -25 && w.value3.y == 60 && w.value3.z == 450);
    CHECK(g.float3Macros[0].sliderMin == -25 && g.float3Macros[0].sliderMax == 450);
}

TEST(expr_reads_f3m1)
{
    Graph g;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    CHECK(SetFormula(g, expr, "a = f3m1.x * 2", nullptr));
    const InputSlot* input = g.Find(expr)->In("f3m1");
    const Node* macro = input ? g.Find(input->link.from) : nullptr;
    CHECK(macro && macro->type == "f3_macro" && macro->setting == 1);
    CHECK(UsedMacrosK(g, MacroKind::Float3) == 1u);
}

TEST(expr_macro_reuses_orphan_node)
{
    uint32_t expr = 0, macroId = 0;
    Graph g = ScaleFormula(&expr, &macroId);
    const Node macro = *g.Find(macroId);
    std::string why;
    CHECK(g.Find(expr)->In("m3") && g.Find(expr)->In("m3")->link.from == macroId);
    CHECK(SetFormula(g, expr, "s = 5", &why));
    CHECK(!g.Find(expr)->In("m3"));
    CHECK(SetFormula(g, expr, "s = m3 / 100", &why));
    const auto count = std::count_if(g.nodes.begin(), g.nodes.end(), [](const Node& n) { return n.type == "macro" && n.setting == 3; });
    CHECK(count == 1);
    const InputSlot* input = g.Find(expr)->In("m3");
    CHECK(input && input->link.from == macro.id);
    const Node* reused = g.Find(macro.id);
    CHECK(reused && reused->x == macro.x && reused->y == macro.y);
}

TEST(expr_macro_keeps_shared_rule)
{
    uint32_t first = 0, firstMacro = 0;
    Graph g = ScaleFormula(&first, &firstMacro);
    const uint32_t second = AddNodeAt(g, "expr", 450, 290);
    std::string why;
    CHECK(SetFormula(g, second, "t = m3 / 100", &why));
    const InputSlot* secondInput = g.Find(second)->In("m3");
    CHECK(secondInput && secondInput->link.from && secondInput->link.from != firstMacro);
    if (!secondInput) return;
    const uint32_t secondMacro = secondInput->link.from;
    const Node* expression = g.Find(first);
    const Node* nearMacro = g.Find(secondMacro);
    const Node* farMacro = g.Find(firstMacro);
    CHECK(nearMacro && farMacro);
    if (!nearMacro || !farMacro) return;
    CHECK(std::hypot(nearMacro->x - expression->x, nearMacro->y - expression->y) <
          std::hypot(farMacro->x - expression->x, farMacro->y - expression->y));
    const size_t before = g.nodes.size();
    CHECK(SetFormula(g, first, "s = 5", &why));
    CHECK(SetFormula(g, first, "s = m3 / 100", &why));
    CHECK(g.nodes.size() == before);
    const InputSlot* firstInput = g.Find(first)->In("m3");
    CHECK(firstInput && firstInput->link.from == firstMacro);
    secondInput = g.Find(second)->In("m3");
    CHECK(secondInput && secondInput->link.from == secondMacro);
}

TEST(expr_macro_new_when_none_free)
{
    Graph g;
    const uint32_t macro = PlaceMacroNode(g, false, 2, 0, 0);
    const uint32_t grid = AddNodeAt(g, "grid", 250, 0);
    const uint32_t expr = AddNodeAt(g, "expr", 250, 100);
    std::string why;
    CHECK(Connect(g, macro, 0, grid, "spacing_x", &why));
    const size_t before = g.nodes.size();
    CHECK(SetFormula(g, expr, "s = m3 / 100", &why));
    CHECK(g.nodes.size() == before + 1);
    const InputSlot* input = g.Find(expr)->In("m3");
    const Node* created = input ? g.Find(input->link.from) : nullptr;
    CHECK(created && created->id != macro && created->type == "macro" && created->setting == 3);
    CHECK(g.Find(grid)->In("spacing_x")->link.from == macro);
}

TEST(expr_macro_picks_nearest_orphan_in_graph_order)
{
    Graph g;
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    PlaceMacroNode(g, true, 2, 0, 50);
    const uint32_t nearest = PlaceMacroNode(g, true, 2, 0, 10);
    PlaceMacroNode(g, true, 2, 0, -10);
    PlaceMacroNode(g, false, 2, 0, 0);
    PlaceMacroNode(g, true, 1, 0, 0);
    const size_t before = g.nodes.size();
    std::string why;
    CHECK(SetFormula(g, expr, "a = i3 + 1", &why));
    CHECK(g.nodes.size() == before);
    const InputSlot* input = g.Find(expr)->In("i3");
    CHECK(input && input->link.from == nearest);
}

TEST(unused_named_macro)
{
    Graph g = Read("grid(count_x: i1, count_y: i1, spacing_x: m2, spacing_y: m2);");
    g.macros[1].name = "Spacing";
    g.macros[4].name = "Spread";
    CHECK((UnusedNamedMacros(g, false) == std::vector<int>{4}));
    CHECK(UnusedNamedMacros(g, true).empty());
}

TEST(expose_refusal_when_full)
{
    Graph g;
    for (int k = 0; k < kNumIntMacros; k++) g.intMacros[k].name = "x";
    CHECK(!ExposeRefusal(g, true).empty());
    CHECK(ExposeRefusal(g, false).empty());
    const uint32_t c = AddNodeAt(g, "circle", 0, 0);
    CHECK(!Expose(g, c, "count", nullptr));
}

TEST(used_macros_inside_groups)
{
    Graph g = Read("ring = (count: 6) => circle(count: count, radius: m4);\nring(count: i2);");
    CHECK(UsedMacros(g) == 1u << 3);
    CHECK(UsedIntMacros(g) == 1u << 1);
}

TEST(add_macro_node_takes_a_macro)
{
    Graph g = Read("grid(count_x: i1, count_y: i1, spacing_x: m2, spacing_y: m3);");
    const uint32_t m = AddNodeAt(g, "macro", 100, 100);
    CHECK(m != 0);
    const Node* n = g.Find(m);
    CHECK(n && n->setting == 1);  // M2 and M3 are used: M1 is free
    CHECK(g.macros[0].name == "Macro 1");
    CHECK(MacroNodeBitsOf(g, MacroKind::Float) & 1u);
}

TEST(used_macros_from_input_formulas)
{
    Graph g = Read("a = m5 * 2;\ngrid(count_x: 2, count_y: 2, spacing_x: m2 * 2);");
    CHECK(UsedMacros(g) == ((1u << 1) | (1u << 4)));
    CHECK(FreeMacro(g, false) == 0);
}

TEST(used_layers_from_layer_values)
{
    Graph g = Read("merge(layer[0], layer[2]) |> grid(count_x: 2, count_y: 2);");
    CHECK(UsedLayers(g) == ((1u << 0) | (1u << 2)));
}

// plan G3a (fast_match case 4): a Set Layer's layers are checked out too (its value is a layer number or a table of
// them, not a Layer node): all of them, as for a value read from a formula
TEST(used_layers_from_set_layer)
{
    CHECK((UsedLayers(Read("points(1) |> set_layer(0);")) & 1u) != 0);
    CHECK((UsedLayers(Read("grid() |> merge(ident, circle()) |> set_layer(index_table(\"0 2\"));")) & (1u << 2)) != 0);
    CHECK(UsedLayers(Read("points(1);")) == 0);
}

TEST(expose_never_writes_used_macro)
{
    Graph g = Read("grid(count_x: 2, count_y: 2, spacing_x: m1, spacing_y: m1);");
    const uint32_t grid = FindType(g, "grid");
    std::string why;
    CHECK(SetConst(g, grid, "spacing_y", 40));
    MacroWrite w;
    CHECK(Expose(g, grid, "spacing_y", &w));
    CHECK(w.kind == MacroKind::Float && w.k == 1 && w.value == 40);
}

TEST(macro_colour_by_number)
{
    CHECK(MacroColour(MacroColourCode(false, 1)) == MacroColour(MacroColourCode(false, 9)));
    CHECK(MacroColour(MacroColourCode(true, 1)) == MacroColour(MacroColourCode(false, 1)));
    CHECK(MacroColour(MacroColourCode(false, 1)) != MacroColour(MacroColourCode(false, 2)));
}

TEST(vector_links_whole)
{
    Graph g;
    const uint32_t v = AddNodeAt(g, "combine_xyz", 0, 0);
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    CHECK(LinkMacro(g, move, "position.x", true, 0));
    CHECK(HasAdapter(*g.Find(move)->In("position")));
    CHECK(Connect(g, v, 0, move, "position", nullptr));
    const InputSlot& s = *g.Find(move)->In("position");
    CHECK(s.link.from == v && s.link.output == 0 && !HasAdapter(s));
    const uint32_t math = AddNodeAt(g, "vmath", 0, 0);
    CHECK(SetMathOp(g, math, "add", nullptr));
    CHECK(Connect(g, v, 0, math, "a", nullptr));
    CHECK(Connect(g, math, 0, move, "position", nullptr));
    const InputSlot& position = *g.Find(move)->In("position");
    CHECK(position.link.from == math && !HasAdapter(position));
}

// the user (12/17): Expose on a unit inside a Map's chain (its Macro node in the body, wired across into the map)
TEST(expose_inside_map)
{
    Graph g = Read("points(3) |> map(circle(count: 5));");
    uint32_t c = 0;
    for (const Node& n : g.nodes)
        if (n.type == "circle") c = n.id;
    CHECK(c != 0 && g.Find(c)->owner != 0);
    MacroWrite w;
    CHECK(Expose(g, c, "count", &w));
    const Node* from = g.Find(c) ? g.Find(g.Find(c)->In("count")->link.from) : nullptr;
    CHECK(from && from->type == "int_macro");
    CHECK(w.kind == MacroKind::Int && w.value == 5);
}
