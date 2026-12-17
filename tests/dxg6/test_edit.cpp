// Plan F1: the editor's operations on the new core (src/dxg6/edit.h).
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t FindType(const Graph& g, const std::string& type, int setting = -1)
{
    for (const Node& n : g.nodes)
        if (n.type == type && (setting < 0 || n.setting == setting)) return n.id;
    return 0;
}

int CountType(const Graph& g, const std::string& type)
{
    int k = 0;
    for (const Node& n : g.nodes) k += n.type == type;
    return k;
}

std::vector<std::string> InputNames(const Node& n)
{
    std::vector<std::string> r;
    for (const InputSlot& s : n.inputs) r.push_back(s.name);
    return r;
}

// a value statement `a` read by the body's @x: its Expression node and the graph
Graph WithValue(uint32_t* expr)
{
    Graph g = Read("a = 1;\npoints(1) |> @{ @x = a };");
    *expr = FindType(g, "expr");
    return g;
}

double FirstX(const Graph& g, const EvalContext& ctx = TestCtx())
{
    const dxg::EvalResult r = Evaluate(g, ctx);
    return r.elements.empty() ? -1e300 : r.elements[0].pos[0];
}

}  // namespace

// ---- Task 1: an Expression node's inputs ----

// plan G1: the editor's test scripts name nodes as RunScript does
TEST(script_node_ref)
{
    const Graph g = Read("grid() |> circle();");
    const uint32_t circle = FindType(g, "circle");
    CHECK(circle && ScriptNodeRef(g, "circle") == circle);
    CHECK(ScriptNodeRef(g, std::to_string(circle)) == circle);
    std::string why;
    CHECK(ScriptNodeRef(g, "nope", &why) == 0 && !why.empty());
    CHECK(ScriptNodeRef(g, "99999", &why) == 0);
}

TEST(script_node_ref_ambiguous)
{
    const Graph g = Read("grid() |> circle() |> circle();");
    std::string why;
    CHECK(ScriptNodeRef(g, "circle", &why) == 0 && why.find("ambiguous") != std::string::npos);
}

// review G1 (Review Focus 4): a statement renamed to another statement's name is refused, the graph unchanged
TEST(set_formula_refuses_another_statements_name)
{
    Graph g = Read("grid();");
    const uint32_t a = AddNode(g, "expr", 0, 0), b = AddNode(g, "expr", 0, 100);
    std::string why;
    CHECK(SetFormula(g, a, "a = 3", &why) && SetFormula(g, b, "b = 4", &why));
    const std::string before = GraphToCode(g);
    CHECK(!SetFormula(g, b, "a = 7", &why) && why.find("another statement") != std::string::npos);
    CHECK(GraphToCode(g) == before);
}

// the editor's box can hand over blank lines around the statement (G1 review, Focus 4): its name is still the name
TEST(set_formula_trims_blank_lines)
{
    Graph g = Read("grid();");
    const uint32_t a = AddNode(g, "expr", 0, 0), b = AddNode(g, "expr", 0, 100);
    std::string why;
    CHECK(SetFormula(g, a, "\na = 3", &why) && SetFormula(g, b, "\nb = 4\n", &why));
    CHECK(g.Find(a)->text == "a = 3" && g.Find(b)->text == "b = 4");
    CHECK(!SetFormula(g, b, "\n a = 7 \n", &why) && why.find("another statement") != std::string::npos);
    CHECK(g.Find(b)->text == "b = 4");
}

TEST(expr_unknown_names_become_inputs)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = x * 2 + y", &why));
    CHECK((InputNames(*g.Find(e)) == std::vector<std::string>{"x", "y"}));
    g.Find(e)->In("y")->value = Value::F(3);
    CHECK(FirstX(g) == 3);  // x 0, y 3
    CHECK(SetFormula(g, e, "a = y + 1", &why));
    CHECK((InputNames(*g.Find(e)) == std::vector<std::string>{"y"}));
    CHECK(FirstX(g) == 4);  // y kept its value
}

TEST(expr_macro_input_gets_macro_node)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    const InputSlot* in = g.Find(e)->In("m3");
    CHECK(in && in->link.from);
    const Node* m = in ? g.Find(in->link.from) : nullptr;
    CHECK(m && m->type == "macro" && m->setting == 3);
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    CHECK(CountType(g, "macro") == 1);
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 2 ? 7.0 : 0.0; };
    CHECK(FirstX(g, ctx) == 14);
}

TEST(expr_input_shadows_builtin)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    InputSlot* in = g.Find(e)->In("m3");
    in->link = {};
    in->value = Value::F(5);
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 2 ? 7.0 : 0.0; };
    CHECK(FirstX(g, ctx) == 10);
}

TEST(expr_inputs_survive_save)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * k", &why));
    g.Find(e)->In("k")->value = Value::F(4);
    Graph back;
    CHECK(Parse(Serialize(g), &back, &why));
    const Node* n = back.Find(e);
    CHECK(n && n->unknownInputs.empty());
    CHECK(n && (InputNames(*n) == std::vector<std::string>{"m3", "k"}));
    const InputSlot* m3 = n ? n->In("m3") : nullptr;
    const InputSlot* k = n ? n->In("k") : nullptr;
    CHECK(m3 && m3->link.from == g.Find(e)->In("m3")->link.from);
    CHECK(k && k->value.f == 4);
}

TEST(expr_inputs_fold_in_code)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * p.x + k", &why));
    const uint32_t attr = AddNode(g, "attr", -300, 0);
    g.Find(attr)->text = "position";
    g.Find(e)->In("p")->link = {attr, 0};
    g.Find(e)->In("k")->value = Value::F(4);
    const std::string code = GraphToCode(g);
    CHECK(code.find("a = m3 * @position.x + 4;") != std::string::npos);
    if (code.find("a = m3 * @position.x + 4;") == std::string::npos) std::printf("  code:\n%s\n", code.c_str());
    Graph back;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, Graph(), &back, &errors, &notes));
    CHECK(SameGraph(g, back, &why));
    if (!why.empty()) std::printf("  why: %s\n", why.c_str());
}

TEST(expr_formula_refused_keeps_graph)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetFormula(g, e, "a = (", &why));
    CHECK(why.rfind("line 1 col", 0) == 0);
    CHECK(Serialize(g) == before);
}

// ---- Task 2: nodes and wires (from tests/dxg5/test_edit.cpp and test_vecin.cpp; reasons name node types, not keys) ----

namespace {

uint32_t AddAttr(Graph& g, const std::string& name)
{
    const uint32_t id = AddNodeAt(g, "attr", 0, 0);
    g.Find(id)->text = name;
    return id;
}

// a 5 x 5 grid drawn, and its node
Graph GridGraph(uint32_t* grid)
{
    Graph g = Read("grid(count_x: 5, count_y: 5);");
    *grid = FindType(g, "grid");
    return g;
}

}  // namespace

TEST(connect_rejects)
{
    Graph g;
    const uint32_t p = AddNodeAt(g, "points", 0, 0);
    const uint32_t idx = AddAttr(g, "index");
    const uint32_t m1 = AddNodeAt(g, "move", 0, 0);
    const uint32_t m2 = AddNodeAt(g, "move", 0, 0);
    std::string why;
    CHECK(!Connect(g, idx, 0, p, "count", &why) && why.find("cannot vary per element") != std::string::npos);
    CHECK(!Connect(g, idx, 0, m1, "geometry", &why));
    CHECK(!Connect(g, p, 0, m1, "position", &why));
    CHECK(Connect(g, p, 0, m1, "geometry", &why));
    CHECK(Connect(g, m1, 0, m2, "geometry", &why));
    CHECK(!Connect(g, m2, 0, m1, "geometry", &why) && why.find("loop") != std::string::npos);
    CHECK(Disconnect(g, m2, "geometry"));
    CHECK(RemoveNode(g, m1));
    CHECK(!g.Find(m1));
}

TEST(field_through_math_refused_late)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(Connect(g, math, 0, grid, "count_x", &why));
    const std::string before = Serialize(g);
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why == "grid.count_x cannot vary per element (through math)");
    CHECK(Serialize(g) == before);
}

TEST(field_through_math_chain_refused)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t first = AddNodeAt(g, "math", 0, 0);
    const uint32_t second = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(Connect(g, second, 0, grid, "count_x", &why));
    CHECK(Connect(g, first, 0, second, "a", &why));
    CHECK(!Connect(g, index, 0, first, "a", &why));
    CHECK(why == "grid.count_x cannot vary per element (through math)");
}

TEST(field_through_combine_refused)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t combine = AddNodeAt(g, "combine_xyz", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    const uint32_t axis = AddNodeAt(g, "separate_xyz", 0, 0);
    std::string why;
    CHECK(Connect(g, combine, 0, axis, "vector", &why));
    CHECK(Connect(g, axis, 0, grid, "count_x", &why));
    CHECK(!Connect(g, index, 0, combine, "x", &why));
    CHECK(why.find("grid.count_x cannot vary per element") == 0);
}

TEST(field_into_math_feeding_field_input_ok)
{
    Graph g;
    const uint32_t move = AddNodeAt(g, "move", 0, 0);
    const uint32_t math = AddNodeAt(g, "vmath", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(Connect(g, math, 0, move, "position", &why));
    CHECK(Connect(g, index, 0, math, "a", &why));
    CHECK(IsField(g, math, 0));
}

TEST(expr_formula_adds_field_refused)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, expr, "c = 2", &why));
    CHECK(Connect(g, expr, 0, grid, "count_x", &why));
    const std::string before = Serialize(g);
    CHECK(!SetFormula(g, expr, "c = @index + 1", &why));
    CHECK(why.find("grid.count_x cannot vary per element") != std::string::npos);
    CHECK(g.Find(expr)->text == "c = 2");
    CHECK(Serialize(g) == before);
}

TEST(expr_formula_adds_field_after_removing_wired_output_ok)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, expr, "c = (old: 2)", &why));
    CHECK(Connect(g, expr, 0, grid, "count_x", &why));
    CHECK(SetFormula(g, expr, "c = (value: @index + 1)", &why));
    CHECK(IsField(g, expr, 0));
    CHECK(g.Find(grid)->In("count_x")->link.from == 0);
}

TEST(float_refused_by_rotation)
{
    Graph g;
    const uint32_t from = AddNodeAt(g, "time", 0, 0);
    const uint32_t to = AddNodeAt(g, "affine", 220, 0);
    CHECK(!TypeFits(Type::Float, Type::Rotation));
    CHECK(!Connect(g, from, 0, to, "rotation", nullptr));
}

TEST(field_through_whole_vector_refused)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t math = AddNodeAt(g, "vmath", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    const uint32_t axis = AddNodeAt(g, "separate_xyz", 0, 0);
    std::string why;
    CHECK(Connect(g, math, 0, axis, "vector", &why));
    CHECK(Connect(g, axis, 0, grid, "count_x", &why));
    const std::string before = Serialize(g);
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why.find("grid.count_x cannot vary per element") == 0);
    CHECK(Serialize(g) == before);
}

TEST(field_through_inactive_math_link_ok)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t first = AddNodeAt(g, "math", 0, 0);
    const uint32_t second = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(Connect(g, second, 0, grid, "count_x", &why));
    CHECK(Connect(g, first, 0, second, "b", &why));
    CHECK(SetMathOp(g, second, "sin", &why));
    CHECK(!LinkActive(g, *g.Find(second), 1));
    CHECK(Connect(g, index, 0, first, "a", &why));
    CHECK(IsField(g, first, 0));
    CHECK(!IsField(g, second, 0));
    const std::string before = Serialize(g);
    CHECK(!SetMathOp(g, second, "add", &why));
    CHECK(why == "grid.count_x cannot vary per element (through math)");
    CHECK(Serialize(g) == before);
}

TEST(field_connected_to_hidden_math_input_refused_on_activation)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(SetMathOp(g, math, "sin", &why));
    CHECK(Connect(g, math, 0, grid, "count_x", &why));
    CHECK(Connect(g, index, 0, math, "b", &why));
    CHECK(g.Find(math)->In("b")->link.from == index);
    CHECK(!LinkActive(g, *g.Find(math), 1));
    CHECK(!IsField(g, math, 0));
    const std::string before = Serialize(g);
    CHECK(!SetMathOp(g, math, "add", &why));
    CHECK(why == "grid.count_x cannot vary per element (through math)");
    CHECK(Serialize(g) == before);
}

TEST(field_through_expression_refused)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t math = AddNodeAt(g, "math", 0, 0);
    const uint32_t expr = AddNodeAt(g, "expr", 0, 0);
    const uint32_t index = AddAttr(g, "index");
    std::string why;
    CHECK(SetFormula(g, expr, "c = factor + 2", &why));
    CHECK(Connect(g, expr, 0, grid, "count_x", &why));
    CHECK(Connect(g, math, 0, expr, "factor", &why));
    CHECK(!Connect(g, index, 0, math, "a", &why));
    CHECK(why == "grid.count_x cannot vary per element (through math)");
}

TEST(vecin_whole_wire_takes_off_components)
{
    Graph g = Read("grid(count_x: 3, count_y: 3) |> move(position: vec(1, 2, 1));");
    const uint32_t move = FindType(g, "move");
    const uint32_t t = AddNodeAt(g, "time", 0, 0);
    std::string why;
    CHECK(Connect(g, t, 0, move, "position.y", &why));
    CHECK(HasAdapter(*g.Find(move)->In("position")));
    const uint32_t vm = AddNodeAt(g, "vmath", 0, 0);
    CHECK(SetMathOp(g, vm, "add", &why));
    CHECK(Connect(g, vm, 0, move, "position", &why));
    const InputSlot* c = g.Find(move)->In("position");
    CHECK(c && c->link.from == vm && !HasAdapter(*c));
}

TEST(scalar_links_whole_vector)
{
    Graph g;
    const uint32_t m = AddNodeAt(g, "math", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    const uint32_t ix = AddAttr(g, "index");
    std::string why;
    CHECK(Connect(g, m, 0, move, "position", &why));
    const InputSlot& s = *g.Find(move)->In("position");
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
    const uint32_t counts = AddNodeAt(g, "grid", 400, 0);
    CHECK(!Connect(g, ix, 0, counts, "count_x", &why));
    CHECK(!why.empty());
    CHECK(!Connect(g, m, 1, move, "position", &why));
    CHECK(!why.empty());
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
}

TEST(scalar_replaces_whole_vector)
{
    Graph g;
    const uint32_t v = AddNodeAt(g, "combine_xyz", 0, 0);
    const uint32_t m = AddNodeAt(g, "math", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    CHECK(Connect(g, v, 0, move, "position", nullptr));
    const InputSlot& s = *g.Find(move)->In("position");
    CHECK(s.link.from == v && !HasAdapter(s));
    CHECK(Connect(g, m, 0, move, "position", nullptr));
    CHECK(s.link.from == m && s.link.output == 0 && !HasAdapter(s));
}

TEST(connect_refuses_across_containers)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)));");
    const uint32_t grid = FindType(g, "grid"), rotate = FindType(g, "rotate");
    CHECK(g.Find(rotate) && g.Find(rotate)->owner != 0);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!Connect(g, grid, 0, rotate, "geometry", &why));
    CHECK(!why.empty());
    CHECK(Serialize(g) == before);
}

TEST(add_node_in_container)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)));");
    const uint32_t map = FindType(g, "map");
    const uint32_t move = AddNodeAt(g, "move", 0, 0, map, 0);
    CHECK(g.Find(move) && g.Find(move)->owner == map && g.Find(move)->lane == 0);
}

TEST(remove_node_drops_wires_and_frames)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> move(position: vec(1, 2, 3));");
    const uint32_t grid = FindType(g, "grid"), move = FindType(g, "move");
    Frame f;
    f.id = g.nextId++;
    f.nodes = {grid};
    g.frames.push_back(f);
    Reroute r;
    r.id = g.nextId++;
    r.fromNode = grid;
    g.reroutes.push_back(r);
    g.Find(move)->In("geometry")->link.via = r.id;
    CHECK(RemoveNode(g, grid));
    CHECK(!g.Find(move)->In("geometry")->link.from && !g.Find(move)->In("geometry")->link.via);
    CHECK(g.frames.empty());
    CHECK(g.reroutes.empty());
}

// ---- Task 3: values and formulas typed into inputs ----

TEST(clean_float)
{
    CHECK(CleanFloat(0.1 + 0.2) == 0.3);
    CHECK(CleanFloat(0.09999999999999995) == 0.1);
    CHECK(CleanFloat(1.0 - 9 * 0.1) == 0.1);
    CHECK(CleanFloat(0.3 - 3 * 0.1) == 0);
    CHECK(CleanFloat(-1e-17) == 0 && !std::signbit(CleanFloat(-1e-17)));
    CHECK(CleanFloat(-0.0) == 0 && !std::signbit(CleanFloat(-0.0)));
    CHECK(CleanFloat(123.456) == 123.456);
    CHECK(CleanFloat(0.00001) == 0.00001);
}

TEST(num_no_exponent)
{
    CHECK(Num(0.1) == "0.1");
    CHECK(Num(0.00001) == "0.00001");
    CHECK(Num(-0.0) == "0");
    CHECK(Num(100) == "100");
    CHECK(Num(1234567.5) == "1234567.5");
    double back = 0;
    CHECK(std::sscanf(Num(1e20).c_str(), "%lf", &back) == 1 && back == 1e20);
}

TEST(set_const_is_clean)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    CHECK(SetConst(g, id, "spacing_x", 1.0 + -9 * 0.1));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0.1);
    CHECK(SetConst(g, id, "spacing_x", 0.3 + -3 * 0.1));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0);
    std::string why;
    CHECK(SetConstText(g, id, "spacing_x", "0.1 + 0.2", &why));
    CHECK(g.Find(id)->In("spacing_x")->value.f == 0.3);
    const std::string code = GraphToCode(g);
    CHECK(code.find("spacing_x: 0.3") != std::string::npos);
    CHECK(code.find("0000000") == std::string::npos && code.find("e-") == std::string::npos);
    CHECK(SetConstText(g, id, "spacing_x", "0.00001", &why));
    CHECK(GraphToCode(g).find("spacing_x: 0.00001") != std::string::npos);
}

TEST(set_text_number)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    std::string why;
    CHECK(SetConstText(g, id, "spacing_x", "360 / 12", &why));
    const InputSlot* s = g.Find(id)->In("spacing_x");
    CHECK(s->value.f == 30 && s->expr.empty() && !s->link.from);
}

TEST(set_text_formula_stays_in_input)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    const size_t nodes = g.nodes.size();
    std::string why;
    CHECK(SetConstText(g, id, "spacing_x", "m2  *2", &why));
    CHECK(g.Find(id)->In("spacing_x")->expr == "m2 * 2");
    CHECK(g.nodes.size() == nodes);
    CHECK(GraphToCode(g).find("spacing_x: m2 * 2") != std::string::npos);
    CHECK(SetConst(g, id, "spacing_x", 50));
    CHECK(g.Find(id)->In("spacing_x")->expr.empty());
}

TEST(set_text_refuses_unknown_name)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetConstText(g, id, "spacing_x", "spread * 2", &why));
    CHECK(why.find("spread") != std::string::npos);
    CHECK(Serialize(g) == before);
}

TEST(set_text_refuses_field_into_single_value)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetConstText(g, id, "count_x", "@index", &why));
    CHECK(why.find("cannot vary per element") != std::string::npos);
    CHECK(Serialize(g) == before);
    // a field into a field input is fine
    Graph h = Read("grid(count_x: 2, count_y: 2) |> move(position: vec(1, 2, 3));");
    const uint32_t move = FindType(h, "move");
    CHECK(SetConstText(h, move, "position", "vec(@index, 0, 0)", &why));
}

TEST(set_const_rounds_structural)
{
    uint32_t id = 0;
    Graph g = GridGraph(&id);
    CHECK(SetConst(g, id, "count_x", 2.5));
    CHECK(g.Find(id)->In("count_x")->value.i == 3);
    CHECK(SetConst(g, id, "count_x", -2.5));
    CHECK(g.Find(id)->In("count_x")->value.i == -3);
}

TEST(vecin_component_edits)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> move(position: vec(1, 2, 3));");
    const uint32_t move = FindType(g, "move");
    CHECK(SetConst(g, move, "position.y", 7));
    CHECK(g.Find(move)->In("position")->value.v.y == 7);
    const uint32_t t = AddNodeAt(g, "time", 0, 0);
    std::string why;
    CHECK(Connect(g, t, 0, move, "position.x", &why));
    CHECK(g.Find(move)->In("position")->part[0].from == t);
    CHECK(Disconnect(g, move, "position.x"));
    CHECK(!g.Find(move)->In("position")->part[0].from);
}

TEST(unlink_last_part_drops_adapter)
{
    Graph g;
    const uint32_t m = AddNodeAt(g, "math", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    CHECK(SetConst(g, move, "position.x", 12));
    CHECK(SetConst(g, move, "position.y", 34));
    CHECK(SetConst(g, move, "position.z", 56));
    for (const char* part : {"position.x", "position.y", "position.z"})
        CHECK(Connect(g, m, 0, move, part, nullptr));
    const InputSlot& s = *g.Find(move)->In("position");
    CHECK(Disconnect(g, move, "position.x"));
    CHECK(HasAdapter(s));
    CHECK(Disconnect(g, move, "position.y"));
    CHECK(HasAdapter(s));
    CHECK(Disconnect(g, move, "position.z"));
    CHECK(!HasAdapter(s) && !s.link.from);
    CHECK(s.value.type == Type::Vector && s.value.v.x == 12 && s.value.v.y == 34 && s.value.v.z == 56);
}

TEST(vmath_vector_inputs_show_rows)
{
    Graph g;
    const uint32_t v = AddNodeAt(g, "vmath", 200, 0);
    const uint32_t m = AddNodeAt(g, "math", 0, 0);
    CHECK(SetMathOp(g, m, "add", nullptr));
    CHECK(SetMathOp(g, v, "add", nullptr));
    CHECK(ShowsRows(g, *g.Find(v), 0));
    CHECK(ShowsRows(g, *g.Find(v), 1));
    CHECK(SetMathOp(g, v, "len", nullptr));
    CHECK(SetConst(g, v, "a", 2));
    CHECK(SetConst(g, v, "a.x", 9));
    const Value& edited = g.Find(v)->In("a")->value;
    CHECK(edited.type == Type::Vector && edited.v.x == 9 && edited.v.y == 2 && edited.v.z == 2);
    CHECK(ShowsRows(g, *g.Find(v), 0));
    CHECK(!ShowsRows(g, *g.Find(v), 1));
    CHECK(!ShowsRows(g, *g.Find(m), 0));
    for (const char* part : {"a.x", "a.y", "a.z"})
        CHECK(Connect(g, m, 0, v, part, nullptr));
    CHECK(Disconnect(g, v, "a.x"));
    CHECK(SetConst(g, v, "a.x", 9));
    const InputSlot& s = *g.Find(v)->In("a");
    CHECK(s.value.v.x == 9 && s.part[1].from == m && s.part[2].from == m);
    CHECK(!Connect(g, v, 0, m, "a", nullptr));
    Graph loaded;
    CHECK(Parse(Serialize(g), &loaded, nullptr));
    const Node* node = loaded.Find(v);
    CHECK(node && node->In("a") && node->In("a")->part[1].from == m);
    CHECK(RemoveNode(g, m));
    CHECK(!HasAdapter(s));
}

// ---- Task 5: copy and paste ----

TEST(copy_paste_keeps_inner_links)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, move, "geometry", &why));
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, move}), 500, 100, &why);
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    CHECK(ids[0] != grid && ids[1] != move);
    CHECK(g.Find(ids[0])->type == "grid" && g.Find(ids[1])->type == "move");
    CHECK(g.Find(ids[1])->In("geometry")->link.from == ids[0]);
    CHECK(g.Find(move)->In("geometry")->link.from == grid);
}

TEST(paste_drops_outside_links)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t move = AddNodeAt(g, "move", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, move, "geometry", &why));
    const auto ids = PasteNodes(g, CopyNodes(g, {move}), 500, 100, &why);
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    CHECK(!g.Find(ids[0])->In("geometry")->link.from);
    CHECK(g.Find(move)->In("geometry")->link.from == grid);
}

TEST(paste_expression_without_its_macro_node)
{
    Graph g;
    const uint32_t original = AddNodeAt(g, "expr", 250, 290);
    std::string why;
    CHECK(SetFormula(g, original, "s = m3 * 2", &why));
    const uint32_t originalMacro = g.Find(original)->In("m3")->link.from;
    g.Find(original)->In("m3")->value = Value::F(37.5);  // the value under the wire
    const size_t before = g.nodes.size();
    const auto ids = PasteNodes(g, CopyNodes(g, {original}), 500, 100, &why);
    CHECK(ids.size() == 1);
    CHECK(g.nodes.size() == before + 1);
    if (ids.empty()) return;
    const Node& expr = *g.Find(ids[0]);
    CHECK(expr.type == "expr" && expr.text == "s = m3 * 2");
    const InputSlot* m3 = expr.In("m3");
    CHECK(m3 && !m3->link.from);
    CHECK(m3 && m3->value.f == 37.5);
    CHECK(g.Find(original)->In("m3")->link.from == originalMacro);
}

TEST(paste_twice_unique_ids)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const auto text = CopyNodes(g, {grid});
    std::string why;
    CHECK(PasteNodes(g, text, 100, 0, &why).size() == 1);
    CHECK(PasteNodes(g, text, 200, 0, &why).size() == 1);
    std::set<uint32_t> ids;
    for (const Node& n : g.nodes) CHECK(ids.insert(n.id).second);
    CHECK(ids.size() == 3);
}

TEST(paste_centres_on_point)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 20, 10);
    const uint32_t move = AddNodeAt(g, "move", 220, 130);
    std::string why;
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, move}), 500, 300, &why);
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    const Node& a = *g.Find(ids[0]);
    const Node& b = *g.Find(ids[1]);
    CHECK(std::abs((a.x + b.x) / 2 - 500) < 1e-9 && std::abs((a.y + b.y) / 2 - 300) < 1e-9);
    CHECK(std::abs(b.x - a.x - 200) < 1e-9 && std::abs(b.y - a.y - 120) < 1e-9);
}

TEST(copy_skips_output)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t output = AddNodeAt(g, "output", 200, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, output, "geometry", &why));
    CHECK(CopyNodes(g, {output}).empty());
    const auto ids = PasteNodes(g, CopyNodes(g, {grid, output}), 400, 0, &why);
    CHECK(ids.size() == 1);
    if (ids.size() != 1) return;
    CHECK(g.Find(ids[0])->type == "grid");
    CHECK(g.Find(output)->In("geometry")->link.from == grid);
}

TEST(paste_keeps_seed_and_random)
{
    Graph g = Read("points(3) |> @{ @x = random(seed: 4) * 100 };");
    const std::vector<dxg::Element> before = Evaluate(g, TestCtx()).elements;
    const uint32_t points = FindType(g, "points"), set = FindType(g, "set_attr");
    std::string why;
    const auto ids = PasteNodes(g, CopyNodes(g, {points, set}), 0, 400, &why);
    CHECK(ids.size() == 2);
    if (ids.size() != 2) return;
    const uint32_t out = FindType(g, "output");
    g.Find(out)->In("geometry")->link = {g.Find(ids[0])->type == "set_attr" ? ids[0] : ids[1], 0};
    const std::vector<dxg::Element> after = Evaluate(g, TestCtx()).elements;
    CHECK(after.size() == 3 && before.size() == 3);
    for (size_t k = 0; k < after.size() && k < before.size(); k++) CHECK(after[k].pos[0] == before[k].pos[0]);
}

TEST(paste_copies_frames_and_inner_reroutes)
{
    Graph g;
    const uint32_t grid = AddNodeAt(g, "grid", 0, 0);
    const uint32_t move = AddNodeAt(g, "move", 300, 0);
    const uint32_t fade = AddNodeAt(g, "fade", 600, 0);
    std::string why;
    CHECK(Connect(g, grid, 0, move, "geometry", &why));
    CHECK(Connect(g, move, 0, fade, "geometry", &why));
    Reroute inner;
    inner.id = g.nextId++;
    inner.fromNode = grid;
    inner.x = 150;
    g.reroutes.push_back(inner);
    g.Find(move)->In("geometry")->link.via = inner.id;
    Reroute outer;
    outer.id = g.nextId++;
    outer.fromNode = move;
    outer.x = 450;
    g.reroutes.push_back(outer);
    g.Find(fade)->In("geometry")->link.via = outer.id;
    Frame f;
    f.id = g.nextId++;
    f.name = "Mine";
    f.nodes = {grid, move};
    f.reroutes = {inner.id};
    g.frames.push_back(f);
    const auto ids = PasteNodes(g, CopyNodes(g, {f.id}), 0, 300, &why);
    CHECK(g.frames.size() == 2 && g.reroutes.size() == 3);
    if (g.frames.size() != 2 || g.reroutes.size() != 3) return;
    const Frame& pasted = g.frames[1];
    CHECK(pasted.name == "Mine" && pasted.id != f.id && pasted.nodes.size() == 2 && pasted.reroutes.size() == 1);
    const Reroute& r = g.reroutes[2];
    CHECK(r.id != inner.id && r.fromNode != grid && g.Find(r.fromNode) && g.Find(r.fromNode)->type == "grid");
    uint32_t pastedMove = 0;
    for (uint32_t id : ids)
        if (g.Find(id) && g.Find(id)->type == "move") pastedMove = id;
    CHECK(pastedMove && g.Find(pastedMove)->In("geometry")->link.via == r.id);
}

TEST(paste_into_container)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)));");
    const uint32_t rotate = FindType(g, "rotate");
    std::string why;
    const auto ids = PasteNodes(g, CopyNodes(g, {rotate}), 0, 300, &why);
    CHECK(ids.size() == 1);
    if (ids.size() == 1) CHECK(g.Find(ids[0])->owner == 0);
}

// ---- Task 6: apply code, presets, scripts ----

namespace {

EvalContext CtxWith(const std::vector<MacroWrite>& writes)
{
    EvalContext ctx = TestCtx();
    auto values = std::make_shared<std::vector<MacroWrite>>(writes);
    ctx.macro = [values](int k, double) {
        double v = MacroDefault(k);
        for (const MacroWrite& w : *values)
            if (w.kind == MacroKind::Float && w.k == k) v = w.value;
        return v;
    };
    ctx.intMacro = [values](int k, double) {
        int64_t v = IntMacroDefault(k);
        for (const MacroWrite& w : *values)
            if (w.kind == MacroKind::Int && w.k == k) v = (int64_t)w.value;
        return v;
    };
    ctx.macro3 = [values](int k, double) {
        Vec3 v = Float3MacroDefault(k);
        for (const MacroWrite& w : *values)
            if (w.kind == MacroKind::Float3 && w.k == k) v = w.value3;
        return v;
    };
    return ctx;
}

}  // namespace

TEST(default_preset_draws_25_copies_at_100_percent)
{
    const Preset p = DefaultPreset();
    const auto r = Evaluate(p.graph, CtxWith(p.macros));
    CHECK(r.elements.size() == 25 && r.warnings.empty());
    if (r.elements.size() == 25) {
        CHECK(std::abs(r.elements[0].pos[0] + 200) < 1e-9);
        CHECK(std::abs(r.elements[24].pos[1] - 200) < 1e-9);
        CHECK(std::abs(r.elements[1].pos[0] - r.elements[0].pos[0] - 100) < 1e-9);
        CHECK(r.elements[7].scale[0] == 1 && r.elements[7].scale[1] == 1 && r.elements[7].scale[2] == 1);
    }
    CHECK(MacroLabel(p.graph, true, 0) == "Count");
    CHECK(MacroLabel(p.graph, false, 1) == "Spacing");
    CHECK(MacroLabel(p.graph, false, 2) == "Scale");
    CHECK(p.graph.intMacros[0].sliderMin == 1 && p.graph.intMacros[0].sliderMax == 50);
    CHECK(p.graph.macros[1].sliderMin == 0 && p.graph.macros[1].sliderMax == 400);
    CHECK(p.graph.macros[2].sliderMin == 0 && p.graph.macros[2].sliderMax == 200);
    CHECK(UsedIntMacros(p.graph) == 1u && UsedMacros(p.graph) == 6u);
    for (const MacroWrite& w : p.macros)
        CHECK(w.value == (w.kind == MacroKind::Int ? (double)IntMacroDefault(w.k) : MacroDefault(w.k)));
    const Preset c = CirclePreset();
    CHECK(Evaluate(c.graph, CtxWith(c.macros)).elements.size() == 12);
    CHECK(Presets().size() == 2);
}

// the user (12/18): a template's macros are named values (nodes in the node view), not macros typed into the fields;
// applying its code again keeps them
TEST(presets_macros_are_named_nodes)
{
    for (const PresetInfo& pi : Presets()) {
        const Preset p = pi.make();
        int named = 0;
        for (const Node& n : p.graph.nodes) {
            if (n.type == "expr") named++;
            for (const InputSlot& s : n.inputs) {
                MacroKind kind;
                const bool macroTyped = !s.expr.empty() && MacroName(s.expr, &kind);
                if (macroTyped) std::printf("   %s: %s.%s holds %s\n", pi.name, n.type.c_str(), s.name.c_str(), s.expr.c_str());
                CHECK(!macroTyped);
            }
        }
        CHECK(named == 3);
        // the named values a column left of the chain, their Macro nodes a column further: no card over another
        double chainLeft = 1e300;
        for (const Node& n : p.graph.nodes)
            if (n.type != "expr" && n.type != "macro" && n.type != "int_macro") chainLeft = std::min(chainLeft, n.x);
        for (const Node& n : p.graph.nodes) {
            if (n.type == "expr") CHECK(n.x + kNodeColumnStep <= chainLeft);
            if (n.type == "macro" || n.type == "int_macro") CHECK(n.x + 2 * kNodeColumnStep <= chainLeft);
        }
        const auto drawn = Evaluate(p.graph, CtxWith(p.macros));
        Graph again = p.graph;
        std::vector<Diag> errors, notes;
        CHECK(ApplyCode(again, GraphToCode(p.graph), &errors, &notes));
        int namedAgain = 0;
        for (const Node& n : again.nodes) namedAgain += n.type == "expr";
        CHECK(namedAgain == 3);
        CHECK(Evaluate(again, CtxWith(p.macros)).elements.size() == drawn.elements.size());
    }
}

TEST(apply_code_failure_leaves_graph)
{
    Graph g = DefaultPreset().graph;
    g.revision = 7;
    const std::string before = Serialize(g);
    std::vector<Diag> errors, notes;
    CHECK(!ApplyCode(g, "grid(count_x: ;", &errors, &notes));
    CHECK(!errors.empty());
    CHECK(Serialize(g) == before);
}

TEST(apply_code_keeps_revision_and_wires_expr_macros)
{
    Graph g = DefaultPreset().graph;
    g.revision = 7;
    std::vector<Diag> errors, notes;
    CHECK(ApplyCode(g, "a = m3 * 2;\npoints(1) |> @{ @x = a };", &errors, &notes));
    CHECK(g.revision == 7);
    const uint32_t e = FindType(g, "expr");
    const InputSlot* m3 = e ? g.Find(e)->In("m3") : nullptr;
    CHECK(m3 && m3->link.from && g.Find(m3->link.from)->type == "macro");
    CHECK(GraphToCode(g).find("a = m3 * 2;") != std::string::npos);
}

TEST(script_writes_only_the_addressed_macro_family)
{
    Graph g;
    CHECK(AddNodeAt(g, "move", 0, 0) != 0);
    for (int k = 0; k < kNumMacros; ++k) g.macros[k] = {"Float " + std::to_string(k), -20.0 - k, 30.0 + k};
    for (int k = 0; k < kNumIntMacros; ++k) g.intMacros[k] = {"Int " + std::to_string(k), 1.0 + k, 12.0 + k};
    std::vector<MacroWrite> writes;
    CHECK(RunScript(g, "value m1 18\nvalue i1 7\nset move position.x 80\nexpose move position\nvalue f3m2 50.5 -60.5 70",
                    &writes, nullptr));
    CHECK(writes.size() == 4);
    if (writes.size() != 4) return;
    CHECK(writes[0].kind == MacroKind::Float && writes[0].k == 0 && writes[0].value == 18);
    CHECK(writes[1].kind == MacroKind::Int && writes[1].k == 0 && writes[1].value == 7);
    CHECK(writes[2].kind == MacroKind::Float3 && writes[2].k == 0 && writes[2].value3.x == 80);
    CHECK(writes[3].kind == MacroKind::Float3 && writes[3].k == 1);
    CHECK(writes[3].value3.x == 50.5 && writes[3].value3.y == -60.5 && writes[3].value3.z == 70);
    bool same = true;
    for (int k = 0; k < kNumMacros; ++k)
        same = same && g.macros[k].name == "Float " + std::to_string(k) && g.macros[k].sliderMin == -20.0 - k;
    for (int k = 0; k < kNumIntMacros; ++k)
        same = same && g.intMacros[k].name == "Int " + std::to_string(k) && g.intMacros[k].sliderMin == 1.0 + k;
    CHECK(same);
    CHECK(!RunScript(g, "value f3m1 10", &writes, nullptr) && writes.size() == 4);
}

TEST(script_edits_macro3_without_value_writes)
{
    Graph g;
    const uint32_t move = AddNodeAt(g, "move", 0, 0);
    std::vector<MacroWrite> writes;
    CHECK(RunScript(g, "link move position f3m8", &writes, nullptr));
    CHECK(RunScript(g, "name f3m8 Wide spacing", &writes, nullptr));
    CHECK(RunScript(g, "range f3m8 -12.5 42.5", &writes, nullptr));
    CHECK(!RunScript(g, "range f3m8 42.5 -12.5", &writes, nullptr));
    CHECK(writes.empty());
    const Node* m = g.Find(g.Find(move)->In("position")->link.from);
    CHECK(m && m->type == "f3_macro" && m->setting == 8);
    const MacroSetting& f3 = g.float3Macros[7];
    CHECK(f3.name == "Wide spacing" && f3.sliderMin == -12.5 && f3.sliderMax == 42.5);
}

TEST(script_code_block)
{
    Graph g = DefaultPreset().graph;
    std::vector<MacroWrite> w;
    std::string err;
    CHECK(RunScript(g, "code\ncircle(count: 6, radius: 80)\n  |> @{ @scale = @scale * 0.5 };\nend\n", &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    CHECK(Evaluate(g, TestCtx()).elements.size() == 6);
    // nodes by alias, id or a type there is one of
    Graph h;
    CHECK(RunScript(h, "clear\nadd circle 40 60 as c\nadd modify 200 60 as m\nadd output 360 60 as o\nwire c m\nwire m o\n"
                       "set c count 6\nexpose c radius\nset m rotation.z 45\nset m opacity -50\n",
                    &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    const auto r = Evaluate(h, CtxWith(w));
    CHECK(r.elements.size() == 6);
    if (r.elements.size() == 6) CHECK(std::abs(r.elements[0].opacity - 0.5) < 1e-12);
    Graph d = DefaultPreset().graph;
    w.clear();
    CHECK(RunScript(d, "add grid 0 0 as g2\nremove g2\nset grid spacing_x 80\nexpose grid spacing_x\n", &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    CHECK(w.size() == 1 && w[0].kind == MacroKind::Float && w[0].k == 0 && w[0].value == 80);
    const auto copies = Evaluate(d, CtxWith(w)).elements;
    CHECK(copies.size() == 25);
    if (copies.size() == 25) CHECK(std::abs(copies[1].pos[0] - copies[0].pos[0] - 80) < 1e-9);
}

TEST(script_new_commands)
{
    Graph g;
    std::string err;
    std::vector<MacroWrite> w;
    CHECK(RunScript(g, "preset Grid\nadd math 0 0 as m\nop m sin\nadd expr 0 100 as e\nformula e v = (x: @index * 2, y: 3)\n",
                    &w, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    const Node* m = g.Find(FindType(g, "math"));
    const Node* e = nullptr;  // the preset has named values too: the one the script added
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.text.rfind("v =", 0) == 0) e = &n;
    CHECK(m && m->text == "sin");
    CHECK(e && OutputsOf(g, *e).size() == 2);
    CHECK(w.size() == 3);  // the preset's macro values
    CHECK(RunScript(g, "connectexpr grid spacing_x\n", &w, &err));
    const InputSlot* sx = g.Find(FindType(g, "grid"))->In("spacing_x");
    CHECK(sx && sx->link.from && g.Find(sx->link.from)->type == "expr");
    CHECK(!RunScript(g, "set nothing count 3\n", &w, &err) && err.find("line 1") != std::string::npos);
}

// ---- plan F1 final review ----

// C1: a formula typed into an Expression's own input reads the names as the code does (not the node's inputs)
TEST(final_expr_input_formula_reads_global_names)
{
    uint32_t e = 0;
    Graph g = WithValue(&e);
    std::string why;
    CHECK(SetFormula(g, e, "a = m3 * 2", &why));
    CHECK(Disconnect(g, e, "m3"));
    CHECK(SetConstText(g, e, "m3", "m3 + 1", &why));
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 2 ? 7.0 : 0.0; };
    CHECK(FirstX(g, ctx) == 16);  // the input is the macro m3 (7) + 1, times 2
}

// I1: a statement's name is no other statement's and no built-in name
TEST(final_formula_name_taken_refused)
{
    Graph g = Read("a = 1;\nb = 2;\npoints(1) |> @{ @x = a + b };");
    uint32_t b = 0;
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.text.rfind("b =", 0) == 0) b = n.id;
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetFormula(g, b, "a = @index", &why) && !why.empty());
    CHECK(!SetFormula(g, b, "m3 = 5", &why));
    CHECK(!SetFormula(g, b, "time = 5", &why));
    CHECK(!SetFormula(g, b, "sin = 5", &why));
    CHECK(Serialize(g) == before);
    CHECK(SetFormula(g, b, "b = 3", &why));
}

// I2: a field reaching a single value by a statement's name (an input's formula, another Expression's formula)
TEST(final_field_refused_through_names)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t a = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, a, "a = 1", &why));
    CHECK(SetConstText(g, grid, "count_x", "a", &why));
    const std::string before = Serialize(g);
    CHECK(!SetFormula(g, a, "a = @index", &why) && why.find("cannot vary per element") != std::string::npos);
    CHECK(Serialize(g) == before);
    const uint32_t b = AddNodeAt(g, "expr", 0, 100);
    CHECK(SetFormula(g, b, "b = a * 2", &why));
    CHECK(Connect(g, b, 0, grid, "count_y", &why));
    CHECK(SetConst(g, grid, "count_x", 3));
    CHECK(!SetFormula(g, a, "a = @index", &why) && why.find("cannot vary per element") != std::string::npos);
}

// I3: p.y is a field when p's output y is
TEST(final_member_reads_its_own_output)
{
    uint32_t grid = 0;
    Graph g = GridGraph(&grid);
    const uint32_t p = AddNodeAt(g, "expr", 0, 0);
    std::string why;
    CHECK(SetFormula(g, p, "p = (x: 1, y: @index)", &why));
    CHECK(!SetConstText(g, grid, "count_x", "p.y", &why));
    CHECK(SetConstText(g, grid, "count_x", "p.x", &why));
}

// I4: an Expression made for an input inside a map is written in the code and reads back
TEST(final_connect_expression_inside_map_round_trips)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, 30)));");
    const uint32_t rotate = FindType(g, "rotate");
    CHECK(ConnectExpression(g, rotate, "rotation"));
    Graph back;
    std::vector<Diag> errors, notes;
    const std::string code = GraphToCode(g);
    CHECK(CodeToGraph(code, Graph(), &back, &errors, &notes));
    if (!errors.empty()) std::printf("  %s\n%s\n", errors[0].msg.c_str(), code.c_str());
}

// I5: removing a container removes what it holds
TEST(final_remove_container_removes_inside)
{
    Graph g = Read("grid(count_x: 2, count_y: 2) |> map(rotate(rotation: vec(0, 0, m4)));");
    const uint32_t map = FindType(g, "map");
    CHECK(RemoveNode(g, map));
    for (const Node& n : g.nodes) CHECK(n.owner != map);
    CHECK(UsedMacros(g) == 0u);
}

// I6: an Expression's macro takes no Macro node of another lane
TEST(final_expr_macro_stays_in_its_lane)
{
    Graph g = Read("merge(points(1), points(2));");
    const uint32_t merge = FindType(g, "merge");
    const uint32_t e = AddNodeAt(g, "expr", 0, 0);
    g.Find(e)->owner = merge, g.Find(e)->lane = 0;
    const uint32_t other = PlaceMacroNode(g, false, 2, 0, 10);
    g.Find(other)->owner = merge, g.Find(other)->lane = 1;
    std::string why;
    CHECK(SetFormula(g, e, "a = m3", &why));
    const InputSlot* m3 = g.Find(e)->In("m3");
    CHECK(m3 && m3->link.from && m3->link.from != other);
}

// ---- plan G2a Task 1: a lane's result set in an opened container; pasting into a container ----

namespace {
// grid() |> merge(ident, circle(count: 3)) with a Points node added to lane 1, wired from the circle
Graph MergeWithPoints(uint32_t* merge, uint32_t* points)
{
    Graph g = Read("grid() |> merge(ident, circle(count: 3));");
    *merge = FindType(g, "merge");
    *points = AddNodeAt(g, "points", 0, 0, *merge, 1);
    std::string why;
    CHECK(Connect(g, FindType(g, "circle"), 0, *points, "geometry", &why));
    return g;
}
}  // namespace

TEST(set_lane_result_sets)
{
    uint32_t merge = 0, points = 0;
    Graph g = MergeWithPoints(&merge, &points);
    std::string why;
    CHECK(SetLaneResult(g, merge, 1, points, &why));
    CHECK(g.Find(merge)->results.size() == 2 && g.Find(merge)->results[1] == points);
    const std::string code = GraphToCode(g);
    CHECK(code.find("circle(count: 3) |> points(") != std::string::npos);
    CHECK(GraphToCode(Read(code)) == code);
}

TEST(set_lane_result_refuses_other_lane)
{
    uint32_t merge = 0, points = 0;
    Graph g = MergeWithPoints(&merge, &points);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetLaneResult(g, merge, 1, FindType(g, "ident"), &why) && !why.empty());
    CHECK(!SetLaneResult(g, merge, 0, points, &why));
    CHECK(!SetLaneResult(g, merge, 1, FindType(g, "grid"), &why));
    CHECK(!SetLaneResult(g, merge, 2, points, &why));
    CHECK(!SetLaneResult(g, FindType(g, "grid"), 0, points, &why));
    CHECK(Serialize(g) == before);
}

TEST(set_lane_result_refuses_value_node)
{
    Graph g = Read("grid() |> map(rotate());");
    const uint32_t map = FindType(g, "map");
    const uint32_t math = AddNodeAt(g, "math", 0, 0, map, 0);
    const std::string before = Serialize(g);
    std::string why;
    CHECK(!SetLaneResult(g, map, 0, math, &why) && !why.empty());
    CHECK(Serialize(g) == before);
}

// plan G3a: the AE tests' scripts copy a built-in group for themselves ("copygroup <node>": CopyGroupForSelf)
TEST(run_script_copygroup)
{
    Graph g = Read("grid(count_x: 3);");
    std::string error;
    CHECK(RunScript(g, "copygroup grid\nset grid_copy count_x 4\n", nullptr, &error));
    CHECK(error.empty() && FindType(g, "grid_copy") && FindUserGroup(g, "grid_copy"));
    CHECK(GraphToCode(g).find("grid_copy(count_x: 4)") != std::string::npos);
    CHECK(!RunScript(g, "copygroup grid_copy\n", nullptr, &error));  // not a built-in group
}

// G2a review I1: a pasted Expression stays in the drawn body (its statement is the whole code's), as AddNodeAt does
TEST(paste_nodes_keeps_expression_in_body)
{
    Graph g = Read("a = 2;\ngrid() |> map(rotate()) |> @{ @x = a };");
    const uint32_t map = FindType(g, "map");
    const std::string text = CopyNodes(g, {FindType(g, "expr")});
    std::string why;
    const auto ids = PasteNodes(g, text, 0, 0, &why, map, 0);
    CHECK(ids.size() == 1);
    const Node* pasted = ids.empty() ? nullptr : g.Find(ids[0]);
    CHECK(pasted && pasted->type == "expr" && pasted->owner == 0 && pasted->lane == 0);
}

// G2a review I2: a Map / Iterate added from the menu has its one lane; a Merge two lanes of ident (the rack's start)
TEST(add_node_at_container_has_lanes)
{
    Graph g = Read("grid();");
    const uint32_t map = AddNodeAt(g, "map", 0, 0);
    const uint32_t it = AddNodeAt(g, "iterate", 0, 0);
    const uint32_t merge = AddNodeAt(g, "merge", 0, 0);
    CHECK(g.Find(map)->results.size() == 1 && g.Find(it)->results.size() == 1);
    const Node* m = g.Find(merge);
    CHECK(m->results.size() == 2);
    for (int k = 0; k < 2 && k < (int)m->results.size(); ++k) {
        const Node* r = g.Find(m->results[(size_t)k]);
        CHECK(r && r->type == "ident" && r->owner == merge && r->lane == k);
    }
    // the lanes take a node and a pasted node
    const uint32_t p = AddNodeAt(g, "points", 0, 0, map, 0);
    std::string why;
    CHECK(SetLaneResult(g, map, 0, p, &why));
    CHECK(!PasteNodes(g, CopyNodes(g, {FindType(g, "grid")}), 0, 0, &why, merge, 1).empty());
}

TEST(paste_nodes_into_container)
{
    Graph g = Read("grid() |> map(rotate());");
    const uint32_t map = FindType(g, "map");
    int body = 0;
    for (const Node& n : g.nodes) body += n.owner == 0;
    const std::string text = CopyNodes(g, {FindType(g, "grid")});
    std::string why;
    const auto ids = PasteNodes(g, text, 0, 0, &why, map, 0);
    CHECK(ids.size() == 1);
    const Node* pasted = ids.empty() ? nullptr : g.Find(ids[0]);
    CHECK(pasted && pasted->owner == map && pasted->lane == 0);
    int after = 0;
    for (const Node& n : g.nodes) after += n.owner == 0;
    CHECK(after == body);
    // not a container: refused
    CHECK(PasteNodes(g, text, 0, 0, &why, FindType(g, "rotate"), 0).empty() && !why.empty());
}

// plan G3b2 Task 4: a Rotation field (Affine's) has X / Y / Z rows in degrees (01: rot(x, y, z), AE's order); a row
// typed keeps the other two
TEST(rotation_field_degree_rows)
{
    Graph g;
    const uint32_t a = AddNodeAt(g, "affine", 0, 0);
    const InputDef* d = InputDefOf(g, *g.Find(a), "rotation");
    CHECK(d && d->dims == 3 && d->HasXYZComponents());
    CHECK(SetConst(g, a, "rotation.x", 30));
    CHECK(SetConst(g, a, "rotation.y", 45));
    const Value& v = g.Find(a)->In("rotation")->value;
    CHECK(v.type == Type::Rotation && SameRotation(v.q, QuatXYZ(30, 45, 0), 1e-12));
    const Vec3 rows = XYZComponents(v);
    CHECK(rows.x == 30 && rows.y == 45 && rows.z == 0);
    CHECK(SetConst(g, a, "rotation.x", 30));  // again: y stays 45 (no 44.9999)
    CHECK(XYZComponents(g.Find(a)->In("rotation")->value).y == 45);
}

// G3b2 final review I2: past 90 degrees of Y the rows show the same rotation as another triple (Y within ±90: 01 keeps a
// quaternion), but what was typed is the rotation set
TEST(rotation_rows_past_90)
{
    Graph g;
    const uint32_t a = AddNodeAt(g, "affine", 0, 0);
    CHECK(SetConst(g, a, "rotation.y", 120));
    const Value& v = g.Find(a)->In("rotation")->value;
    CHECK(SameRotation(v.q, QuatXYZ(0, 120, 0), 1e-12));
    const Vec3 rows = XYZComponents(v);
    CHECK(std::abs(rows.y) <= 90 && SameRotation(QuatXYZ(rows.x, rows.y, rows.z), v.q, 1e-9));
}
