// Plan F1: the editor's operations on the new core (src/dxg6/edit.h).
#include <cmath>
#include <cstdio>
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
