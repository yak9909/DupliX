// D54 (the user, 12/17): a field's formula expanded into nodes (05 "Expand into Nodes").
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t Id(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

bool Same(const dxg::EvalResult& a, const dxg::EvalResult& b)
{
    if (a.elements.size() != b.elements.size()) return false;
    for (size_t i = 0; i < a.elements.size(); i++) {
        const auto &x = a.elements[i], &y = b.elements[i];
        if (x.id != y.id || x.source != y.source || x.opacity != y.opacity) return false;
        for (int k = 0; k < 3; k++)
            if (x.pos[k] != y.pos[k] || x.scale[k] != y.scale[k]) return false;
    }
    return true;
}

}  // namespace

TEST(expand_field_formula_into_math_nodes)
{
    Graph g = Read("grid(count_x: 3, count_y: 1) |> fade(opacity: @index * 10 + m2);");
    const dxg::EvalResult before = Evaluate(g, TestCtx());
    const uint32_t fade = Id(g, "fade");
    std::string why;
    CHECK(ExpandFieldFormula(g, fade, "opacity", &why));
    const InputSlot* s = g.Find(fade)->In("opacity");
    CHECK(s->expr.empty() && s->link.from);
    const Node* from = g.Find(s->link.from);
    CHECK(from && from->type != "expr");
    CHECK(Id(g, "expr") == 0);
    CHECK(Same(Evaluate(g, TestCtx()), before));
}

TEST(expand_field_macro_alone)
{
    Graph g = Read("circle(count: i2);");
    const uint32_t c = Id(g, "circle");
    std::string why;
    CHECK(ExpandFieldFormula(g, c, "count", &why));
    // a named value reading the macro (the user, 12/18: an assignment is a node)
    const Node* from = g.Find(g.Find(c)->In("count")->link.from);
    CHECK(from && from->type == "expr" && from->text == "circle_count = i2");
    CHECK(g.Find(c)->In("count")->expr.empty());
}

// the code's named values keep their order when the code is read again (they flipped on every read)
TEST(named_values_keep_their_order)
{
    const Graph g = Read("c = i1;\ns = m2;\nr = m3;\ncircle(count: c, radius: s * r);");
    const std::string once = GraphToCode(g);
    CHECK(once.find("c = i1;") < once.find("s = m2;") && once.find("s = m2;") < once.find("r = m3;"));
    Graph again = g;
    std::vector<Diag> errs, notes;
    CHECK(ApplyCode(again, once, &errs, &notes));
    CHECK(GraphToCode(again) == once);
}

TEST(expand_field_keeps_expression_when_it_cannot)
{
    Graph g = Read("grid(count_x: 4, count_y: 1) |> fade(opacity: index_table(\"0 1\") * 50);");
    const dxg::EvalResult before = Evaluate(g, TestCtx());
    const uint32_t fade = Id(g, "fade");
    std::string why;
    CHECK(ExpandFieldFormula(g, fade, "opacity", &why));
    const Node* from = g.Find(g.Find(fade)->In("opacity")->link.from);
    CHECK(from && from->type == "expr");
    CHECK(Same(Evaluate(g, TestCtx()), before));
}

TEST(expand_field_inside_map)
{
    Graph g = Read("points(3) |> map(circle(count: 4) |> fade(opacity: @index * 20));");
    const dxg::EvalResult before = Evaluate(g, TestCtx());
    const uint32_t fade = Id(g, "fade");
    std::string why;
    CHECK(ExpandFieldFormula(g, fade, "opacity", &why));
    const Node* from = g.Find(g.Find(fade)->In("opacity")->link.from);
    CHECK(from && from->type != "expr" && from->owner == g.Find(fade)->owner);
    CHECK(Same(Evaluate(g, TestCtx()), before));
}

// the code after expanding, applied again: the nodes stay nodes (they do not fold back into the field)
TEST(expand_field_survives_the_code)
{
    Graph g = Read("grid(count_x: 3, count_y: 1) |> fade(opacity: @index * 10 + m2);");
    const uint32_t fade = Id(g, "fade");
    std::string why;
    CHECK(ExpandFieldFormula(g, fade, "opacity", &why));
    const std::string code = GraphToCode(g);
    std::printf("   code after expanding:\n%s\n", code.c_str());
    std::vector<Diag> errs, notes;
    Graph again = g;
    CHECK(ApplyCode(again, code, &errs, &notes));
    const Node* f = again.Find(Id(again, "fade"));
    CHECK(f && f->In("opacity")->expr.empty() && f->In("opacity")->link.from);
}

// the picture stays for random numbers and time too
TEST(expand_field_random_and_time)
{
    EvalContext ctx = TestCtx();
    ctx.time = 1.5;
    for (const char* code : {"grid(count_x: 4, count_y: 1) |> fade(opacity: random() * 100);",
                             "grid(count_x: 4, count_y: 1) |> fade(opacity: random(seed: 3) * 100);",
                             "grid(count_x: 4, count_y: 1) |> fade(opacity: time * 20 + @index);",
                             "grid(count_x: 4, count_y: 1) |> move(position: vec(random(seed: 5) * 50, @index, 0));"}) {
        Graph g = Read(code);
        const dxg::EvalResult before = Evaluate(g, ctx);
        const uint32_t n = Id(g, "fade") ? Id(g, "fade") : Id(g, "move");
        const std::string input = Id(g, "fade") ? "opacity" : "position";
        std::string why;
        const bool ok = ExpandFieldFormula(g, n, input, &why);
        if (!ok) std::printf("   refused (%s): %s\n", why.c_str(), code);
        CHECK(ok);
        const bool same = Same(Evaluate(g, ctx), before);
        if (!same) std::printf("   the picture changed: %s\n", code);
        CHECK(same);
    }
}

// final review C1: inside a user group's body, a formula reading the group's parameter keeps reading it
TEST(expand_field_in_group_body_reads_param)
{
    for (const char* code : {"g = (k: 2.0) => circle(count: 4) |> fade(opacity: @index * k);\ng(k: 3.0);",
                             "g = (k: 2.0) => circle(count: 4) |> fade(opacity: k + m1);\ng(k: 3.0);"}) {
        Graph g = Read(code);
        const dxg::EvalResult before = Evaluate(g, TestCtx());
        Graph body;
        bool readOnly = false;
        CHECK(OpenGroup(g, Id(g, "g"), &body, &readOnly) && !readOnly);
        std::string why;
        CHECK(ExpandFieldFormula(body, Id(body, "fade"), "opacity", &why, true));
        CHECK(SetGroupBody(g, "g", body, &why));
        if (!why.empty()) std::printf("   %s\n", why.c_str());
        const bool same = Same(Evaluate(g, TestCtx()), before);
        if (!same) std::printf("   the picture changed: %s\n%s\n", code, GraphToCode(g).c_str());
        CHECK(same);
    }
}

// final review I1: in a group's body no Expression may stay: a formula nodes cannot say is refused there
TEST(expand_field_in_group_body_refuses_expression)
{
    Graph g = Read("g = () => circle(count: 4) |> fade(opacity: index_table(\"0 1\") * 50);\ng();");
    Graph body;
    bool readOnly = false;
    CHECK(OpenGroup(g, Id(g, "g"), &body, &readOnly));
    const Graph was = body;
    std::string why;
    CHECK(!ExpandFieldFormula(body, Id(body, "fade"), "opacity", &why, true));
    CHECK(!why.empty() && body.nodes.size() == was.nodes.size());
}

// a macro alone expanded: after the code is applied again it is still a Macro node
TEST(expand_field_macro_survives_the_code)
{
    Graph g = Read("circle(count: i2);");
    std::string why;
    CHECK(ExpandFieldFormula(g, Id(g, "circle"), "count", &why));
    const std::string code = GraphToCode(g);
    std::printf("   code: %s\n", code.c_str());
    std::vector<Diag> errs, notes;
    Graph again = g;
    CHECK(ApplyCode(again, code, &errs, &notes));
    const Node* c = again.Find(Id(again, "circle"));
    CHECK(c && c->In("count")->expr.empty() && c->In("count")->link.from);
}

TEST(expand_field_refuses_without_formula)
{
    Graph g = Read("circle(count: 4);");
    std::string why;
    CHECK(!ExpandFieldFormula(g, Id(g, "circle"), "count", &why));
    CHECK(!why.empty());
}
