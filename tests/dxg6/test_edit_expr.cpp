// Plan F3b: an Expression node expanded into nodes, nodes collapsed into one, an Expression opened and closed.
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

    for (const char* code : {"a = @index * 2;\npoints(3) |> move(position: vec(a, 0, 0));",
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
