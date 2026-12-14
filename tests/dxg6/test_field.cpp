// Plan E Task 6: fields and value nodes (EvalField over a geometry; geometry nodes come in Task 7).
#include <cmath>
#include <string>

#include "dxg6/eval_internal.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

Geometry Pts(size_t n)
{
    Geometry g = MakePoints(n);
    for (size_t k = 0; k < n; k++) g.id[k] = k + 1;
    return g;
}

// `expr` written in a Float input of a grid, over ctx
Column Eval(const Graph& g, const std::string& expr, const Geometry& ctx, dxg::EvalResult* res = nullptr,
            const EvalContext& ec = EvalContext())
{
    dxg::EvalResult local;
    Evaluator ev(g, ec, res ? *res : local);
    Node owner;
    owner.type = "grid";
    InputSlot s;
    s.name = "spacing_x";
    s.expr = expr;
    return ev.EvalField(owner, s, ctx, FieldScope());
}
Column Eval(const std::string& expr, const Geometry& ctx, dxg::EvalResult* res = nullptr)
{
    return Eval(Graph(), expr, ctx, res);
}

}  // namespace

// final review I3: a formula reads another geometry by calling a group (design 03 "別の並びを読む")
TEST(field_reads_group_call_geometry)
{
    const auto a = Run("marks = () => grid(count_x: 3, count_y: 1); points(2) |> @{ @x = at(marks(), 2).x };");
    CHECK(a.size() == 2);
    for (const auto& x : a) CHECK(x.pos[0] == 100);
    const auto b = Run("marks = (n: 3) => grid(count_x: n, count_y: 1); points(1) |> @{ @x = bounds(marks(n: 5)).max.x };");
    CHECK(b.size() == 1);
    if (b.size() == 1) CHECK(b[0].pos[0] == 200);
    const auto c = Run("points(1) |> @{ @x = reduce(grid(count_x: 4, count_y: 1), @index, op: 0) };");
    CHECK(c.size() == 1);
    if (c.size() == 1) CHECK(c[0].pos[0] == 6);
}

TEST(field_index_and_count)
{
    const Geometry ctx = Pts(5);
    const Column i = Eval("@index", ctx);
    CHECK(i.size() == 5 && i.type == Type::Int);
    for (size_t k = 0; k < i.size(); k++) CHECK(i.Get(k).i == (int64_t)k);
    const Column c = Eval("@count", ctx);
    CHECK(c.size() == 1 && c.Get(0).i == 5);  // a single value (design 02)
    const Column id = Eval("@id", ctx);
    CHECK(id.size() == 5 && id.Get(2).i == 3);
    const Column x = Eval("@index * 10 + 1", ctx);
    CHECK(x.size() == 5 && x.Get(4).i == 41);
}

TEST(field_division_and_mod)
{
    const Geometry ctx = Pts(1);
    const Column d = Eval("3 / 2", ctx);
    CHECK(d.size() == 1 && d.type == Type::Float && d.Get(0).f == 1.5);
    CHECK(Eval("-7 % 3", ctx).Get(0).i == 2);
    CHECK(Eval("floordiv(-7, 3)", ctx).Get(0).i == -3);
    CHECK(Eval("2 ** 3", ctx).Get(0).i == 8);
    CHECK(Eval("1 < 2 && !(3 == 4) ? 10 : 20", ctx).Get(0).i == 10);
    const Column v = Eval("vec(1, 2, 3) * 2", ctx);
    CHECK(v.type == Type::Vector && v.Get(0).v.y == 4);
    CHECK(Eval("vec(1, 2, 3).z", ctx).Get(0).f == 3);
    CHECK_NEAR(Eval("sin(0) + cos(0) + clamp(5, 0, 2)", ctx).Get(0).f, 3, 1e-12);
    const Column r = Eval("rot(0, 0, 90) * vec(1, 0, 0)", ctx);
    CHECK_NEAR(r.Get(0).v.y, 1, 1e-12);
}

TEST(field_attributes)
{
    Geometry ctx = Pts(3);
    ctx.attrs.at("position").v = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    ctx.attrs.at("opacity").f = {0.5, 0.25, 1};
    CHECK(Eval("@x", ctx).Get(1).f == 4);
    CHECK(Eval("@position.y", ctx).Get(2).f == 8);
    CHECK(Eval("@z + @opacity", ctx).Get(0).f == 3.5);
    CHECK(Eval("@pick", ctx).Get(0).i == -1);
    CHECK(Eval("@visible", ctx).Get(0).i == 1);
    ctx.attrs["ix"] = MakeColumn(Type::Int, 3, Value::I(7));
    CHECK(Eval("@ix", ctx).Get(2).i == 7);
    const Column w = Eval("@world.position", ctx);
    CHECK(w.size() == 3 && w.Get(2).v.x == 7);
}

TEST(field_names_and_builtins)
{
    const Geometry ctx = Pts(3);
    // value statements: an Expression node of the graph, read by its name (design 05)
    Graph g = Read("tilt = @index * 15;\np = (a: 1, b: @index + 2);\npoints(1);");
    const Column t = Eval(g, "tilt + 1", ctx);
    CHECK(t.size() == 3 && t.Get(2).i == 31);
    CHECK(Eval(g, "p.b", ctx).Get(1).i == 3);
    CHECK(Eval(g, "p.a", ctx).Get(0).i == 1);
    // built-in values
    EvalContext ec;
    ec.time = 2;
    ec.seed = 9;
    ec.macro = [](int k, double) { return k == 1 ? 50.0 : 0.0; };
    ec.intMacro = [](int k, double) { return int64_t(k + 1); };
    CHECK(Eval(g, "time * m2 + i3 + random_seed", ctx, nullptr, ec).Get(0).f == 2 * 50 + 3 + 9);
    CHECK(Eval(g, "origin", ctx).Get(0).v.x == 0);
    // a FieldScope's origin and iteration
    dxg::EvalResult res;
    Evaluator ev(g, ec, res);
    Node owner;
    owner.type = "grid";
    InputSlot s;
    s.name = "spacing_x";
    s.expr = "origin.x + @iteration";
    FieldScope scope;
    scope.origin = {5, 0, 0};
    scope.iteration = 2;
    CHECK(ev.EvalField(owner, s, ctx, scope).Get(0).f == 7);
}

TEST(field_random_uses_key)
{
    const Geometry ctx = Pts(4);
    const Column a = Eval("random()", ctx), b = Eval("random(seed: 0)", ctx), c = Eval("random(seed: 1)", ctx);
    CHECK(a.size() == 4 && b.size() == 4 && c.size() == 4);
    bool same = true, differ = false;
    for (size_t k = 0; k < 4; k++) {
        same = same && a.Get(k).f == b.Get(k).f;
        differ = differ || a.Get(k).f != c.Get(k).f;
        CHECK(a.Get(k).f == dxg::Rand01(ctx.id[k], 0, uint32_t(KeyHash("random", 0))));
    }
    CHECK(same && differ);
    CHECK(KeyHash("random", 0) == HashStr("random#0"));
    // the random node: the same
    Graph g;
    const uint32_t r = AddNode(g, "random", 0, 0);
    g.Find(r)->In("seed")->value = Value::I(1);
    dxg::EvalResult res;
    EvalContext ec;
    Evaluator ev(g, ec, res);
    const Column n = ev.Field(r, 0, ctx, FieldScope());
    CHECK(n.size() == 4 && n.Get(3).f == c.Get(3).f);
}

TEST(field_named_attr_missing_is_zero_with_problem)
{
    dxg::EvalResult res;
    const Column c = Eval("@ix", Pts(3), &res);
    CHECK(c.size() == 3 && AsFloat(c.Get(1)) == 0);
    CHECK(res.warnings.size() == 1);
    // the outermost level has no parent
    dxg::EvalResult res2;
    const Column p = Eval("@parent.ix", Pts(2), &res2);
    CHECK(p.size() == 2 && AsFloat(p.Get(0)) == 0 && res2.warnings.size() == 1);
}

TEST(field_weighted_random_fixed)
{
    // the current core's WeightedPick with ids 1..12, weights 3 1 2, seed 7 (plan E, decision 5)
    const Geometry ctx = Pts(12);
    Graph g;
    const uint32_t w = AddNode(g, "weighted_random", 0, 0);
    g.Find(w)->text = "3 1 2";
    g.Find(w)->In("seed")->value = Value::I(7);
    dxg::EvalResult res;
    EvalContext ec;
    Evaluator ev(g, ec, res);
    const Column c = ev.Field(w, 0, ctx, FieldScope());
    const int64_t want[12] = {0, 2, 2, 2, 1, 2, 0, 0, 2, 2, 0, 1};
    CHECK(c.size() == 12);
    for (size_t k = 0; k < 12 && k < c.size(); k++) CHECK(c.Get(k).i == want[k]);
    // keys stored with the rows
    g.Find(w)->text = "3 1 2\nkeys:5 9 2";
    dxg::EvalResult res2;
    Evaluator ev2(g, ec, res2);
    const Column d = ev2.Field(w, 0, ctx, FieldScope());
    const int64_t want2[12] = {1, 1, 0, 1, 2, 2, 0, 0, 2, 0, 2, 2};
    for (size_t k = 0; k < 12 && k < d.size(); k++) CHECK(d.Get(k).i == want2[k]);
    // an index table
    const uint32_t t = AddNode(g, "index_table", 0, 0);
    g.Find(t)->text = "0 0 1";
    dxg::EvalResult res3;
    Evaluator ev3(g, ec, res3);
    const Column e = ev3.Field(t, 0, ctx, FieldScope());
    CHECK(e.size() == 12 && e.Get(2).i == 1 && e.Get(3).i == 0);
}

TEST(field_round_half_away)
{
    Graph g;
    const uint32_t p = AddNode(g, "points", 0, 0);
    dxg::EvalResult res;
    EvalContext ec;
    Evaluator ev(g, ec, res);
    Node n = *g.Find(p);
    n.In("count")->value = Value::F(2.5);
    CHECK(ev.EvalSingle(n, *n.In("count"), FieldScope()).i == 3);
    n.In("count")->value = Value::F(-2.5);
    CHECK(ev.EvalSingle(n, *n.In("count"), FieldScope()).i == -3);
    n.In("count")->expr = "5 / 2";
    CHECK(ev.EvalSingle(n, *n.In("count"), FieldScope()).i == 3);
    // a field in a structural input: the default, with a problem
    n.In("count")->expr = "@index";
    const size_t before = res.warnings.size();
    CHECK(ev.EvalSingle(n, *n.In("count"), FieldScope()).i == 1);
    CHECK(res.warnings.size() == before + 1);
}

TEST(field_math_node_and_wire)
{
    const Geometry ctx = Pts(3);
    Graph g = Read("grid(spacing_x: math_add(@index, 10));");
    const Node* grid = nullptr;
    for (const Node& n : g.nodes)
        if (n.type == "grid") grid = &n;
    CHECK(grid != nullptr);
    if (!grid) return;
    dxg::EvalResult res;
    EvalContext ec;
    Evaluator ev(g, ec, res);
    const Column c = ev.EvalField(*grid, *grid->In("spacing_x"), ctx, FieldScope());
    CHECK(c.size() == 3 && c.Get(2).i == 12);
}

// plan G3b2 Task 3: the names Add ▸ Geometry ▸ Read gives an Attribute node all read (no "no attribute" warning)
TEST(read_menu_names_read)
{
    for (const char* name : {"position", "index", "id", "rotation", "scale", "conv", "world.position", "world.rotation",
                             "world.scale", "opacity", "pick", "visible", "weight", "count", "iteration"}) {
        std::vector<std::string> warnings;
        Run(std::string("points(2) |> @{ @tmp = @") + name + " };", TestCtx(), &warnings);
        for (const std::string& w : warnings) std::printf("  @%s: %s\n", name, w.c_str());
        CHECK(warnings.empty());
    }
}
