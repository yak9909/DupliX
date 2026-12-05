// Task 6: graph -> code, and the round trips (design v5 8.2, 13).
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

bool Read(const std::string& code, Graph* g, const Graph& prev = Graph())
{
    std::vector<Diag> errs, notes;
    if (CodeToGraph(code, prev, g, &errs, &notes)) return true;
    std::printf("  cannot read: %s (line %d)\n%s\n", errs.empty() ? "?" : errs[0].msg.c_str(), errs.empty() ? 0 : errs[0].pos.line,
                code.c_str());
    return false;
}

// code -> graph -> code -> graph: the graphs are the same and the second code is the first
void RoundTrip(const std::string& code)
{
    Graph a, b;
    if (!Read(code, &a)) {
        CHECK(false);
        return;
    }
    const std::string c1 = GraphToCode(a);
    if (!Read(c1, &b, a)) {
        CHECK(false);
        return;
    }
    std::string why;
    const bool same = SameGraph(a, b, &why);
    if (!same) std::printf("  not the same: %s\n--- code:\n%s\n", why.c_str(), c1.c_str());
    CHECK(same);
    const std::string c2 = GraphToCode(b);
    if (c2 != c1) std::printf("--- first:\n%s--- second:\n%s", c1.c_str(), c2.c_str());
    CHECK(c2 == c1);
}

const char* kCodes[] = {
    "g = points(5)\ng = g |> set_position(position + vec(0, sin(index * 0.3) * 20, 0))\noutput(g)\n",
    "g = points(i1)\ng = g |> set_position(vec(index * m2, 6 * 2, 0))\ng = g |> set_scale(scale: m3 / 100)\noutput(g)\n",
    "g = points(3)\ng = g |> set_position(vec(index, 0, 0))\nb = g.position\ng = g |> set_position(vec(0, 0, 0))\n"
    "g = g |> store(\"old\", b)\ng = g |> set_position(old)\noutput(g)\n",
    "p = (e) => e.index * 10\ng = points(3)\ng = g |> set_position(vec(p, 0, 0))\n"
    "h = g |> set_position(vec(position.x, at(g, index - 1).position.x, p))\noutput(h)\n",
    "g = points(3)\ng = g |> set_scale(vec(0.8, 0.8, 0.8), selection: index == 0)\nh = each g {\n"
    "  if scale.x < 1 {\n    scale *= 2\n    position += vec(1, 0, 0)\n  } else {\n    opacity = 0.5\n  }\n  old = position\n"
    "  position = vec(9, 0, 0)\n  store(\"was\", old)\n}\nk = h |> set_position(was)\noutput(k)\n",
    "g = points(4)\nr = random(salt: 0x3fa1)\ng = g |> set_opacity(r)\ng = g |> set_position(vec(r * 100, accumulate(1), 0))\n"
    "c = bounds(g, position).center\ng = g |> set_position(position - c)\noutput(g)\n",
    "g = points(2)\ng_b, b = capture(g, index * 3)\nh = g_b |> set_position(vec(b, 0, 0))\nh = h |> set_position(position + math_add(vec(1, 0, 0), position))\noutput(h)\n",
};

}  // namespace

TEST(macro3_code_round_trip)
{
    Graph g, read, saved;
    const bool readCode = Read("g = points(i8)\np = g |> set_position(f3m1)\noutput(p)\n", &g);
    CHECK(readCode);
    if (!readCode) return;
    CHECK(RenameMacroK(g, MacroKind::Float3, 0, "Offset"));
    CHECK(RenameMacroK(g, MacroKind::Int, 7, "Count"));
    g.float3Macros[0].sliderMin = -100;
    g.intMacros[7].sliderMax = 50;
    CHECK(MacroTitle(MacroKind::Float3, 1, g.float3Macros[0].name) == "F3M1 (Offset)");
    CHECK(MacroTitle(MacroKind::Int, 1, g.intMacros[7].name) == "I1 (Count)");

    const std::string printed = GraphToCode(g);
    CHECK(printed.find("position: f3m1") != std::string::npos);
    CHECK(printed.find("count: i8") != std::string::npos);
    CHECK(Read(printed, &read, g) && GraphToCode(read) == printed);

    CHECK(Parse(Serialize(g), &saved));
    CHECK(saved.float3Macros[0].name == "Offset" && saved.float3Macros[0].sliderMin == -100);
    CHECK(saved.intMacros[7].name == "Count" && saved.intMacros[7].sliderMax == 50);
    CHECK(GraphToCode(saved) == printed);
}

TEST(print_parse_roundtrip)
{
    for (const char* c : kCodes) RoundTrip(c);
}

TEST(expression_vs_math)
{
    Graph a;
    CHECK(Read("g = points(2)\ng = g |> set_position(math_add(position, vec(1, 0, 0)))\nh = g |> set_position(position + vec(1, 0, 0))\noutput(h)\n", &a));
    const Node* m = a.FindKey("g_2.position");
    CHECK(m && m->type == "math" && m->text == "add");
    const Node* e = a.FindKey("h.position");
    CHECK(e && e->type == "expr");
    const std::string code = GraphToCode(a);
    CHECK(code.find("position: math_add(position, vec(1, 0, 0))") != std::string::npos);
    CHECK(code.find("g_2 |> set_position(position: position + vec(1, 0, 0))") != std::string::npos);
}

TEST(chained_expressions_normalized)
{
    Graph a;
    CHECK(Read("g = points(2)\ng = g |> set_position(vec(index * 2, 0, 0))\noutput(g)\n", &a));
    // split the formula in two Expression nodes by hand: x = index * 2, then vec(x, 0, 0)
    Graph b = a;
    Node* e = b.FindKey("g_2.position");
    CHECK(e != nullptr);
    if (!e) return;
    const uint32_t inner = AddNode(b, "expr", "g_2.position.x", 0, 0);
    b.Find(inner)->text = "index * 2";
    e = b.FindKey("g_2.position");
    e->text = "vec(x, 0, 0)";
    InputSlot s;
    s.name = "x";
    s.link = {inner, 0};
    e->inputs.push_back(s);
    std::string why;
    CHECK(SameGraph(a, b, &why));
    if (!why.empty()) std::printf("  %s\n", why.c_str());
    CHECK(ExprText(b, e->id, 0) == "vec(index * 2, 0, 0)");
}

TEST(code_form_pipe_single_node)
{
    Graph g;
    if (!Read("g = points(2)\nh = g |> set_position(vec(1, 2, 3))\noutput(h)\n", &g)) {
        CHECK(false);
        return;
    }
    const std::string code = GraphToCode(g);
    CHECK(code.find("\nh = g |> set_position(") != std::string::npos);
    RoundTrip(code);
}

TEST(code_form_geometry_named)
{
    Graph named, piped;
    CHECK(Read("g = points(2)\nh = set_position(geometry: g, vec(1, 2, 3))\noutput(h)\n", &named));
    CHECK(Read("g = points(2)\nh = g |> set_position(vec(1, 2, 3))\noutput(h)\n", &piped));
    CHECK(SameGraph(named, piped, nullptr));
}

TEST(code_form_elm_refused)
{
    Graph g;
    std::vector<Diag> errors, notes;
    // The removed input name must be rejected, even when the other arguments are valid.
    CHECK(!CodeToGraph("c = circle()\ng = grid(count_x: 2, count_y: 2, elm: c)\noutput(g)\n",
                       Graph(), &g, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("elm") != std::string::npos);
}

TEST(grid_counts_xy)
{
    Graph g;
    if (!Read("g = grid(3, 2)\nh = g |> set_position(vec(ix, iy, 0))\noutput(h)\n", &g)) {
        CHECK(false);
        return;
    }
    for (bool byDefinition : {false, true}) {
        EvalContext ctx;
        ctx.groupsByDefinition = byDefinition;
        const auto result = Evaluate(g, ctx);
        CHECK(result.warnings.empty());
        CHECK(result.elements.size() == 6);
        if (result.elements.size() != 6) continue;
        for (int k = 0; k < 6; ++k) {
            CHECK_NEAR(result.elements[k].pos[0], k % 3, 1e-9);
            CHECK_NEAR(result.elements[k].pos[1], k / 3, 1e-9);
        }
    }

    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("g = grid(3, 2)\nh = g |> set_position(vec(0, 0, iz))\noutput(h)\n",
                       Graph(), &g, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("iz") != std::string::npos);
}

TEST(int3_refused)
{
    Graph g;
    std::vector<Diag> errors, notes;
    // Neither the removed constructor nor the removed saved-value tag is supported.
    CHECK(!CodeToGraph("g = points(int3(1, 2, 3).x)\noutput(g)\n", Graph(), &g, &errors, &notes));
    const std::string saved = "DupliX graph " + std::to_string(kFormatVersion) +
        "\nnode 1 points 0 0 g\nin 1 count const j:1,2,3\n";
    CHECK(!Parse(saved, &g));
}

TEST(q_s_removed)
{
    for (const char* attribute : {"q", "s"}) {
        Graph g;
        std::vector<Diag> errors, notes;
        const std::string code = "g = points(2)\nh = g |> set_position(vec(" +
            std::string(attribute) + ", 0, 0))\noutput(h)\n";
        CHECK(!CodeToGraph(code, Graph(), &g, &errors, &notes));
        CHECK(!errors.empty() && errors.front().msg.find(attribute) != std::string::npos);
    }
}
