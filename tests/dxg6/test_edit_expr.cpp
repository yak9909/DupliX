// Plan F3b: an Expression node expanded into nodes, nodes collapsed into one, an Expression opened and closed.
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "dxg6/viewparts.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type)
{
    for (const Node& n : g.nodes)
        if (n.type == type) return n.id;
    return 0;
}

uint32_t Statement(const Graph& g, const std::string& name)
{
    for (const Node& n : g.nodes)
        if (n.type == "expr" && n.text.substr(0, n.text.find(' ')) == name) return n.id;
    return 0;
}

const MathOpDef* OpOf(const Graph& g, uint32_t id)
{
    const Node* n = g.Find(id);
    return n ? MathOpOf(*n) : nullptr;
}

bool SameDraw(const dxg::EvalResult& a, const dxg::EvalResult& b, double eps = 1e-9)
{
    if (a.elements.size() != b.elements.size()) {
        std::printf("  %zu elements, then %zu\n", a.elements.size(), b.elements.size());
        return false;
    }
    for (size_t i = 0; i < a.elements.size(); i++) {
        const dxg::Element &x = a.elements[i], &y = b.elements[i];
        bool same = std::abs(x.opacity - y.opacity) <= eps && x.visible == y.visible;
        for (int k = 0; k < 3; k++) same = same && std::abs(x.pos[k] - y.pos[k]) <= eps && std::abs(x.scale[k] - y.scale[k]) <= eps;
        for (int k = 0; k < 9; k++) same = same && std::abs(x.basis[k] - y.basis[k]) <= eps;
        if (!same) {
            std::printf("  element %zu: (%g, %g, %g) then (%g, %g, %g)\n", i, x.pos[0], x.pos[1], x.pos[2], y.pos[0], y.pos[1], y.pos[2]);
            return false;
        }
    }
    return true;
}

EvalContext MacroCtx()
{
    EvalContext ctx = TestCtx();
    ctx.macro = [](int k, double) { return k == 1 ? 7.0 : 0.0; };
    return ctx;
}

// points(4) |> move, with the statement `a` wired into the move's position.x
Graph IntoMove(const std::string& statements, const std::string& wireTo = "position.x", int output = 0, const std::string& name = "a")
{
    Graph g = Read(statements + "\npoints(4) |> @{ @x = 0 } |> move(position: vec(0, 0, 0));");
    std::string why;
    CHECK(Connect(g, Statement(g, name), output, TypeId(g, "move"), wireTo, &why));
    return g;
}

}  // namespace

// ---- Task 1: expand ----

TEST(expand_math)
{
    Graph g = IntoMove("a = @index * 30 + m2;");
    const auto before = Evaluate(g, MacroCtx());
    CHECK(ExpandExpression(g, Statement(g, "a")));
    CHECK(!Statement(g, "a"));
    const Link x = g.Find(TypeId(g, "move"))->In("position")->part[0];
    const MathOpDef* add = OpOf(g, x.from);
    CHECK(add && add->op == "add");
    if (add) {
        const Node& n = *g.Find(x.from);
        const MathOpDef* mul = OpOf(g, n.In("a")->link.from);
        CHECK(mul && mul->op == "mul");
        const Node* macro = g.Find(n.In("b")->link.from);
        CHECK(macro && macro->type == "macro" && macro->setting == 2);
    }
    CHECK(SameDraw(before, Evaluate(g, MacroCtx())));

    Graph c = IntoMove("a = @index > 1 ? 5 : -2;");
    const auto drawn = Evaluate(c, TestCtx());
    CHECK(ExpandExpression(c, Statement(c, "a")));
    CHECK(SameDraw(drawn, Evaluate(c, TestCtx())));
}

TEST(expand_tuple_outputs)
{
    Graph g = IntoMove("p = (x: @index, y: @index * 2);", "position.y", 1, "p");
    const auto before = Evaluate(g, TestCtx());
    CHECK(ExpandExpression(g, Statement(g, "p")));
    const MathOpDef* mul = OpOf(g, g.Find(TypeId(g, "move"))->In("position")->part[1].from);
    CHECK(mul && mul->op == "mul");
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(expand_inputs_and_names)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "a = k * 2", &why));
    CHECK(SetConst(g, e, "k", 5));
    CHECK(Connect(g, e, 0, TypeId(g, "move"), "position.x", &why));
    CHECK(ExpandExpression(g, e));
    const uint32_t mul = g.Find(TypeId(g, "move"))->In("position")->part[0].from;
    CHECK(OpOf(g, mul) && g.Find(mul)->In("a")->value.f == 5);

    Graph h = IntoMove("b = 3;\na = b + 1;");
    CHECK(ExpandExpression(h, Statement(h, "a")));
    const uint32_t add = h.Find(TypeId(h, "move"))->In("position")->part[0].from;
    CHECK(OpOf(h, add) && h.Find(add)->In("a")->link.from == Statement(h, "b"));
}

TEST(expand_random)
{
    for (const char* formula : {"a = random() * 100;", "a = random() * 100 + random();", "a = random(seed: 4) * 10;"}) {
        Graph g = IntoMove(formula);
        const auto before = Evaluate(g, TestCtx());
        CHECK(ExpandExpression(g, Statement(g, "a")));
        CHECK(SameDraw(before, Evaluate(g, TestCtx())));
    }
}

TEST(expand_refuses_unsupported)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "a = rank(@index)", &why));
    CHECK(Connect(g, e, 0, TypeId(g, "move"), "position.x", &why));
    const std::string before = Serialize(g);
    CHECK(!ExpandExpression(g, e));
    CHECK(Serialize(g) == before);
}

TEST(expand_name_use)
{
    Graph g = Read("a = @index * 2;\npoints(3) |> scale(scale: a);");
    const auto before = Evaluate(g, TestCtx());
    CHECK(ExpandExpression(g, Statement(g, "a")));
    const InputSlot& s = *g.Find(TypeId(g, "scale"))->In("scale");
    CHECK(s.expr.empty() && OpOf(g, s.link.from) && OpOf(g, s.link.from)->op == "mul");
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));

    // read by name in a formula (vec(a, 0, 0) is a component wire since plan G3b1)
    for (const char* code : {"a = @index * 2;\npoints(3) |> move(position: vec(a * 3, 0, 0));",
                             "a = @index * 2;\npoints(3) |> @{ @x = a * 2 };", "a = 2;\nb = a + 1;\npoints(3) |> scale(scale: b);"}) {
        Graph r = Read(code);
        const std::string rb = Serialize(r);
        CHECK(!ExpandExpression(r, Statement(r, "a")));
        CHECK(Serialize(r) == rb);
    }
}

TEST(expand_into_map)
{
    Graph g = Read("grid(count_x: 3) |> map(move(position: vec(0, 0, 0)));");
    const uint32_t map = TypeId(g, "map"), move = TypeId(g, "move");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "a = @index * 10", &why));
    CHECK(Connect(g, e, 0, move, "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(ExpandExpression(g, e));
    const uint32_t mul = g.Find(move)->In("position")->part[0].from;
    CHECK(OpOf(g, mul) && g.Find(mul)->owner == map);
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// ---- Task 2: collapse ----

namespace {

std::set<uint32_t> Ids(const Graph& g)
{
    std::set<uint32_t> s;
    for (const Node& n : g.nodes) s.insert(n.id);
    return s;
}

std::vector<uint32_t> NewIds(const Graph& g, const std::set<uint32_t>& before)
{
    std::vector<uint32_t> v;
    for (const Node& n : g.nodes)
        if (!before.count(n.id)) v.push_back(n.id);
    return v;
}

uint32_t OnlyExpr(const Graph& g)
{
    uint32_t id = 0;
    int count = 0;
    for (const Node& n : g.nodes)
        if (n.type == "expr") id = n.id, count++;
    return count == 1 ? id : 0;
}

}  // namespace

TEST(collapse_round_trip)
{
    Graph g = IntoMove("a = @index * 30 + m2;");
    const auto before = Evaluate(g, MacroCtx());
    std::set<uint32_t> ids = Ids(g);
    CHECK(ExpandExpression(g, Statement(g, "a")));
    CHECK(CollapseToExpression(g, NewIds(g, ids)));
    const uint32_t e = OnlyExpr(g);
    CHECK(e && g.Find(e)->text == "position = @index * 30 + m2");
    CHECK(g.Find(TypeId(g, "move"))->In("position")->part[0].from == e);
    CHECK(SameDraw(before, Evaluate(g, MacroCtx())));
}

TEST(collapse_outside_source)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t outside = AddNodeAt(g, "math_sin", -600, 0);
    const uint32_t mul = AddNodeAt(g, "math_mul", -300, 0);
    std::string why;
    CHECK(Connect(g, outside, 0, mul, "a", &why));
    CHECK(SetConst(g, mul, "b", 2));
    CHECK(Connect(g, mul, 0, TypeId(g, "move"), "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(CollapseToExpression(g, {mul}));
    const uint32_t e = OnlyExpr(g);
    CHECK(e && g.Find(e)->text == "position = in1 * 2");
    CHECK(e && g.Find(e)->In("in1") && g.Find(e)->In("in1")->link.from == outside);
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(collapse_two_exits)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t index = AddNodeAt(g, "attr", -600, 0);
    g.Find(index)->text = "index";
    const uint32_t mul = AddNodeAt(g, "math_mul", -300, 0), add = AddNodeAt(g, "math_add", -300, 100);
    std::string why;
    CHECK(Connect(g, index, 0, mul, "a", &why) && SetConst(g, mul, "b", 3));
    CHECK(Connect(g, mul, 0, add, "a", &why) && SetConst(g, add, "b", 1));
    CHECK(Connect(g, mul, 0, TypeId(g, "move"), "position.x", &why));
    CHECK(Connect(g, add, 0, TypeId(g, "move"), "position.y", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(CollapseToExpression(g, {index, mul, add}));
    const uint32_t e = OnlyExpr(g);
    CHECK(e && g.Find(e)->text.rfind("e = (", 0) == 0 && OutputsOf(g, *g.Find(e)).size() == 2);
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(collapse_random)
{
    Graph g = IntoMove("a = random() * 100;");
    const auto before = Evaluate(g, TestCtx());
    std::set<uint32_t> ids = Ids(g);
    CHECK(ExpandExpression(g, Statement(g, "a")));
    CHECK(CollapseToExpression(g, NewIds(g, ids)));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

TEST(collapse_refuses_inner_source)
{
    // an inner node no name reads (a Math inside the map, not chosen): the body's Expression cannot be wired from it
    Graph g = Read("grid(count_x: 3) |> map(move(position: vec(0, 0, 0)));");
    const uint32_t map = TypeId(g, "map"), move = TypeId(g, "move");
    const uint32_t inner = AddNodeAt(g, "math_sin", -600, 0, map);
    const uint32_t mul = AddNodeAt(g, "math_mul", -300, 0, map);
    std::string why;
    CHECK(Connect(g, inner, 0, mul, "a", &why) && Connect(g, mul, 0, move, "position.x", &why));
    const std::string before = Serialize(g);
    CHECK(!CollapseToExpression(g, {mul}));
    CHECK(Serialize(g) == before);
}

TEST(collapse_refuses_statement_read_by_name)
{
    Graph g = Read("a = 2;\npoints(3) |> move(position: vec(a * 3, 0, 0)) |> scale(scale: vec(50, 50, 50));");
    std::string why;
    CHECK(Connect(g, Statement(g, "a"), 0, TypeId(g, "scale"), "scale.x", &why));
    const std::string before = Serialize(g);
    CHECK(!CollapseToExpression(g, {Statement(g, "a")}));
    CHECK(Serialize(g) == before);
}

TEST(collapse_inside_map)
{
    Graph g = Read("grid(count_x: 3) |> map(move(position: vec(0, 0, 0)));");
    const uint32_t map = TypeId(g, "map"), move = TypeId(g, "move");
    const uint32_t index = AddNodeAt(g, "attr", -600, 0, map);
    g.Find(index)->text = "index";
    const uint32_t mul = AddNodeAt(g, "math_mul", -300, 0, map);
    std::string why;
    CHECK(Connect(g, index, 0, mul, "a", &why) && SetConst(g, mul, "b", 10));
    CHECK(Connect(g, mul, 0, move, "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(CollapseToExpression(g, {index, mul}));
    const uint32_t e = OnlyExpr(g);
    CHECK(e && g.Find(e)->owner == 0 && g.Find(move)->In("position")->part[0].from == e);
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// ---- Task 3: open and close ----

namespace {

uint32_t OpNode(const Graph& g, const std::string& op)
{
    for (const Node& n : g.nodes)
        if (const MathOpDef* m = MathOpOf(n); m && m->op == op) return n.id;
    return 0;
}

int Count(const Graph& g, const std::string& type)
{
    int k = 0;
    for (const Node& n : g.nodes) k += n.type == type;
    return k;
}

// `a = k * 2 + m3` with k wired from a Time node
Graph WithInputs(uint32_t* e)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    *e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, *e, "a = k * 2 + m3", &why));
    const uint32_t time = AddNodeAt(g, "time", -600, 0);
    CHECK(Connect(g, time, 0, *e, "k", &why));
    CHECK(Connect(g, *e, 0, TypeId(g, "move"), "position.x", &why));
    return g;
}

}  // namespace

TEST(open_expression_inside)
{
    uint32_t e = 0;
    Graph g = WithInputs(&e);
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    CHECK(Count(inside, "param") == 1 && inside.Find(TypeId(inside, "param"))->text == "k");
    CHECK(Count(inside, "expr_output") == 1 && inside.Find(TypeId(inside, "expr_output"))->text == "a");
    CHECK(OpNode(inside, "mul") && OpNode(inside, "add"));
    const uint32_t macro = TypeId(inside, "macro");
    CHECK(macro && inside.Find(macro)->setting == 3);
}

// plan G1: an opened Expression's output is its interface, as a group's input is: Ctrl+X / Ctrl+Delete keep it
TEST(open_expression_output_kept)
{
    uint32_t e = 0;
    Graph g = WithInputs(&e);
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    const uint32_t out = TypeId(inside, "expr_output");
    CHECK(out && IsGroupInterfaceNode(*inside.Find(out)));
    CHECK(!DeleteKeepingLinks(inside, {out}) && inside.Find(out));
}

TEST(open_close_unchanged)
{
    uint32_t e = 0;
    Graph g = WithInputs(&e);
    const std::string text = g.Find(e)->text;
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    for (Node& n : inside.nodes) n.x += 37;
    std::string why;
    CHECK(CloseExpression(g, e, inside, &why));
    CHECK(g.Find(e)->text == text);
}

TEST(close_edits_formula)
{
    uint32_t e = 0;
    Graph g = WithInputs(&e);
    const uint32_t time = TypeId(g, "time");
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    std::string why;
    CHECK(SetMathOp(inside, OpNode(inside, "mul"), "add", &why));
    CHECK(CloseExpression(g, e, inside, &why));
    CHECK(g.Find(e)->text == "a = k + 2 + m3");
    CHECK(g.Find(e)->In("k") && g.Find(e)->In("k")->link.from == time);
}

TEST(close_refuses)
{
    uint32_t e = 0;
    Graph g = WithInputs(&e);
    const std::string before = Serialize(g);
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    std::string why;
    Graph withGrid = inside;
    AddNode(withGrid, "grid", 0, 300);
    CHECK(!CloseExpression(g, e, withGrid, &why) && !why.empty());
    Graph noOutput = inside;
    CHECK(RemoveNode(noOutput, TypeId(noOutput, "expr_output")));
    why.clear();
    CHECK(!CloseExpression(g, e, noOutput, &why) && !why.empty());
    CHECK(Serialize(g) == before);
}

TEST(close_renames_output)
{
    Graph g = Read("a = 2;\npoints(3) |> scale(scale: a);");
    const uint32_t e = Statement(g, "a");
    Graph inside;
    CHECK(OpenExpression(g, e, &inside));
    inside.Find(TypeId(inside, "expr_output"))->text = "b";
    std::string why;
    CHECK(CloseExpression(g, e, inside, &why));
    CHECK(g.Find(e)->text == "b = 2");
    const InputSlot& s = *g.Find(TypeId(g, "scale"))->In("scale");
    CHECK(s.expr.empty() && s.link.from == e);

    Graph r = Read("a = 2;\npoints(3) |> move(position: vec(a * 3, 0, 0));");
    const std::string before = Serialize(r);
    CHECK(OpenExpression(r, Statement(r, "a"), &inside));
    inside.Find(TypeId(inside, "expr_output"))->text = "b";
    CHECK(!CloseExpression(r, Statement(r, "a"), inside, &why));
    CHECK(Serialize(r) == before);
}

TEST(open_close_random)
{
    Graph g = IntoMove("a = random() * 100;");
    Graph inside;
    CHECK(OpenExpression(g, Statement(g, "a"), &inside));
    CHECK(SetConst(inside, OpNode(inside, "mul"), "b", 50));
    std::string why;
    CHECK(CloseExpression(g, Statement(g, "a"), inside, &why));
    CHECK(SameDraw(Evaluate(IntoMove("a = random() * 50;"), TestCtx()), Evaluate(g, TestCtx())));
}

// ---- plan F3b final review ----

// I1: a negative constant left of ** keeps its brackets
TEST(final_collapse_negative_base)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t index = AddNodeAt(g, "attr", -600, 0);
    g.Find(index)->text = "index";
    const uint32_t pow = AddNodeAt(g, "math_pow", -300, 0);
    std::string why;
    CHECK(SetConst(g, pow, "a", -2) && Connect(g, index, 0, pow, "b", &why));
    CHECK(Connect(g, pow, 0, TypeId(g, "move"), "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(CollapseToExpression(g, {index, pow}));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// I2: a Random whose Seed holds a formula is not written without it
TEST(final_collapse_random_seed_formula)
{
    Graph g = Read("points(4) |> move(position: vec(0, 0, 0));");
    const uint32_t random = AddNodeAt(g, "random", -600, 0);
    g.Find(random)->In("seed")->expr = "3";
    const uint32_t mul = AddNodeAt(g, "math_mul", -300, 0);
    std::string why;
    CHECK(Connect(g, random, 0, mul, "a", &why) && SetConst(g, mul, "b", 100));
    CHECK(Connect(g, mul, 0, TypeId(g, "move"), "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    if (CollapseToExpression(g, {random, mul})) CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// I3: `origin` read per copy inside a Map: the expansion keeps the drawing (or refuses)
TEST(final_expand_origin_in_map)
{
    Graph g = Read("grid(count_x: 3, count_y: 1) |> map(move(position: vec(0, 0, 0)));");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "a = origin.x + 5", &why));
    CHECK(Connect(g, e, 0, TypeId(g, "move"), "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    const std::string saved = Serialize(g);
    if (ExpandExpression(g, e)) CHECK(SameDraw(before, Evaluate(g, TestCtx())));
    else CHECK(Serialize(g) == saved);
}

// I4: an Expression reading another statement's output opens and closes back
TEST(final_open_reads_tuple_member)
{
    Graph g = Read("p = (position: @index, scale: 2);\nb = p.scale * 2;\npoints(3) |> scale(scale: b);");
    const uint32_t b = Statement(g, "b");
    const std::string text = g.Find(b)->text;
    Graph inside;
    CHECK(OpenExpression(g, b, &inside));
    std::string why;
    CHECK(SetConst(inside, OpNode(inside, "mul"), "b", 3));
    CHECK(CloseExpression(g, b, inside, &why));
    CHECK(g.Find(b)->text == "b = p.scale * 3");
}

// I5: closing a tuple with one output left keeps the statement's name
TEST(final_close_tuple_keeps_name)
{
    Graph g = Read("p = (x: @index, y: @index * 2);\npoints(3) |> scale(scale: p.x);");
    const uint32_t p = Statement(g, "p");
    Graph inside;
    CHECK(OpenExpression(g, p, &inside));
    for (const Node& n : std::vector<Node>(inside.nodes))
        if (n.type == "expr_output" && n.text == "y") CHECK(RemoveNode(inside, n.id));
    std::string why;
    CHECK(CloseExpression(g, p, inside, &why));
    CHECK(g.Find(p)->text == "p = (x: @index)");
}

// ---- plan G3b1 Task 1 ----
// a statement written without spaces (`tilt=20`) is named `tilt` (F4e's ledger: ExprName read up to the first space)
TEST(expr_name_unspaced)
{
    Graph g = Read("grid() |> move(position: vec(0, 0, 0));");
    std::string why;
    const uint32_t e1 = AddNodeAt(g, "expr", -600, 0);
    CHECK(SetFormula(g, e1, "tilt=20", &why));
    const uint32_t e2 = AddNodeAt(g, "expr", -600, 100);
    CHECK(SetFormula(g, e2, "b = tilt * 2", &why));
    CHECK(g.Find(e2)->inputs.empty());  // `tilt` is the statement's value, not an input of its own
    const uint32_t e3 = AddNodeAt(g, "expr", -600, 200);
    CHECK(!SetFormula(g, e3, "tilt = 3", &why));  // the name is taken
}

// an Origin node inside a Map's unit gives each copy's position, as `origin` in a formula does (04: Origin)
TEST(origin_node_per_copy_in_map)
{
    const std::string code = "grid(count_x: 3, count_y: 1, spacing_x: 100) |> map(move(position: vec(0, 0, 0)));";
    Graph g = Read(code);
    const uint32_t o = AddNodeAt(g, "origin", -600, 0);
    std::string why;
    CHECK(Connect(g, o, 0, TypeId(g, "move"), "position", &why));
    const auto byNode = Evaluate(g, TestCtx());
    const auto byFormula = Evaluate(Read("grid(count_x: 3, count_y: 1, spacing_x: 100) |> map(move(position: origin));"), TestCtx());
    CHECK(SameDraw(byNode, byFormula));
    CHECK(!SameDraw(byNode, Evaluate(Read(code), TestCtx())));  // the copies moved (by their own positions)
    // outside a map: (0, 0, 0)
    Graph h = Read("grid(count_x: 3, count_y: 1, spacing_x: 100) |> move(position: vec(0, 0, 0));");
    const uint32_t o2 = AddNodeAt(h, "origin", -600, 0);
    CHECK(Connect(h, o2, 0, TypeId(h, "move"), "position", &why));
    CHECK(SameDraw(Evaluate(h, TestCtx()), Evaluate(Read("grid(count_x: 3, count_y: 1, spacing_x: 100);"), TestCtx())));
}

// an Expression reading `origin` inside a container expands (it was refused while the Origin node gave one value)
TEST(expand_expression_reading_origin_in_container)
{
    Graph g = Read("grid(count_x: 3, count_y: 1) |> map(move(position: vec(0, 0, 0)));");
    const uint32_t e = AddNodeAt(g, "expr", -300, 0);
    std::string why;
    CHECK(SetFormula(g, e, "a = origin.x + 5", &why));
    CHECK(Connect(g, e, 0, TypeId(g, "move"), "position.x", &why));
    const auto before = Evaluate(g, TestCtx());
    CHECK(ExpandExpression(g, e));
    CHECK(SameDraw(before, Evaluate(g, TestCtx())));
}

// G3b1 final review I1: an unspaced statement is kept as `name = formula`, so the code it gives reads back
TEST(expr_name_unspaced_code_reads_back)
{
    Graph g = Read("grid() |> move(position: vec(0, 0, 0));");
    std::string why;
    const uint32_t e = AddNodeAt(g, "expr", -600, 0);
    CHECK(SetFormula(g, e, "tilt=20", &why));
    CHECK(g.Find(e)->text == "tilt = 20");
    CHECK(Connect(g, e, 0, TypeId(g, "move"), "position.x", &why));
    Graph back;
    std::vector<Diag> errors;
    CHECK(CodeToGraph(GraphToCode(g), g, &back, &errors, nullptr));
}
