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

TEST(note_round_trip)
{
    const std::string code = "// the ring\na = circle(count: 3)\noutput(a)\n";
    Graph g;
    if (!Read(code, &g)) {
        CHECK(false);
        return;
    }
    const Node* a = g.FindKey("a");
    CHECK(a && a->label == "the ring");
    CHECK(GraphToCode(g) == code);
}

TEST(note_multiline)
{
    const std::string code = "// the ring\n// second line\n// \n// last line\na = circle(count: 3)\noutput(a)\n";
    Graph g, saved;
    CHECK(Read(code, &g));
    const Node* a = g.FindKey("a");
    CHECK(a && a->label == "the ring\nsecond line\n\nlast line");
    CHECK(Parse(Serialize(g), &saved));
    CHECK(GraphToCode(saved) == code);
}

TEST(note_on_chain_last)
{
    const std::string code = "// x\na = circle(count: 3)\n  |> rotate()\noutput(a)\n";
    Graph g;
    if (!Read(code, &g)) {
        CHECK(false);
        return;
    }
    const Node* last = g.FindKey("a_rotate");
    Node* first = g.FindKey("a_circle");
    CHECK(last && last->label == "x");
    if (!first) {
        CHECK(false);
        return;
    }
    CHECK(first->label.empty());
    CHECK(GraphToCode(g) == "// x\na = circle(count: 3) |> rotate()\noutput(a)\n");

    first->label = "the ring";
    const std::string split = GraphToCode(g);
    Graph back;
    CHECK(Read(split, &back));
    first = back.FindKey("a_circle");
    last = back.FindKey("a_rotate");
    CHECK(first && first->label == "the ring");
    CHECK(last && last->label == "x" && first && last->In("geometry")->link.from == first->id);
    CHECK(GraphToCode(back) == split);
}

TEST(note_survives_node_edit)
{
    Graph g;
    CHECK(Read("// the ring\na = circle(count: 3)\noutput(a)\n", &g));
    const Node* a = g.FindKey("a");
    CHECK(a && SetConst(g, a->id, "count", 5));
    CHECK(a && a->label == "the ring");
    CHECK(GraphToCode(g) == "// the ring\na = circle(count: 5)\noutput(a)\n");
}

TEST(note_goes_with_node)
{
    Graph g;
    CHECK(Read("// the ring\na = circle(count: 3)\noutput(a)\n", &g));
    const Node* a = g.FindKey("a");
    CHECK(a && a->label == "the ring");
    CHECK(a && RemoveNode(g, a->id));
    CHECK(!g.FindKey("a"));
    CHECK(GraphToCode(g).find("the ring") == std::string::npos);
}

TEST(note_absent_clears)
{
    const std::string code = "a = circle(count: 3)\noutput(a)\n";
    Graph prev, g;
    CHECK(Read(code, &prev));
    Node* a = prev.FindKey("a");
    if (!a) {
        CHECK(false);
        return;
    }
    a->label = "the ring";
    CHECK(Read(code, &g, prev));
    const Node* now = g.FindKey("a");
    CHECK(now && now->id == a->id && now->label.empty());
    CHECK(GraphToCode(g) == code);
}

TEST(note_ignores_trailing_and_block_comments)
{
    Graph g;
    CHECK(Read("a = circle(radius: m1 /*Spread*/) // trailing\n// detached\n\noutput(a)\n", &g));
    const Node* a = g.FindKey("a");
    CHECK(a && a->label.empty());
    CHECK(g.OutputNode() && g.OutputNode()->label.empty());
}

TEST(note_in_group_and_set_block)
{
    const std::string code =
        "group dim(geometry: geometry) {\n"
        "  // copy opacity\n"
        "  a = geometry |> each {\n"
        "  // fifty percent\n"
        "  opacity = 0.5\n"
        "}\n"
        "  // group output\n"
        "  return a\n"
        "}\n"
        "a = circle(count: 3) |> dim()\n"
        "// final output\n"
        "output(a)\n";
    Graph g, back;
    if (!Read(code, &g) || g.groups.empty() || !g.groups[0].body) {
        CHECK(false);
        return;
    }
    const Node* a = g.groups[0].body->FindKey("a");
    const Node* ret = g.groups[0].body->FindKey("return");
    CHECK(a && a->body && a->label == "copy opacity");
    CHECK(ret && ret->label == "group output");
    CHECK(g.OutputNode() && g.OutputNode()->label == "final output");
    const std::string printed = GraphToCode(g);
    CHECK(printed.find("// fifty percent\n    opacity = 0.5") != std::string::npos);
    CHECK(Read(printed, &back) && GraphToCode(back) == printed);
}

TEST(note_without_a_statement_warns)
{
    const std::string code =
        "a = points(1)\n"
        "// on a pipe\n"
        "  |> rotate()\n"
        "b = each a {\n"
        "  if index == 0 {\n"
        "    opacity = 0.5\n"
        "    // before close\n"
        "  }\n"
        "  // before else\n"
        "  else {\n"
        "    opacity = 1\n"
        "  }\n"
        "}\n"
        "// alias note\n"
        "c = b\n"
        "// constant note\n"
        "v = 3\n"
        "output(c)\n"
        "// end note\n";
    Graph g;
    std::vector<Diag> errs, notes;
    CHECK(CodeToGraph(code, Graph(), &g, &errs, &notes));
    CHECK(errs.empty());
    CHECK(notes.size() == 6);
    for (int line : {2, 7, 9, 14, 16, 19}) {
        bool warned = false;
        for (const Diag& note : notes)
            warned |= note.pos.line == line;
        CHECK(warned);
    }
    CHECK(g.OutputNode() && g.OutputNode()->label.empty());
}

TEST(note_on_macro_warns_and_does_not_print_a_self_assignment)
{
    Graph g;
    std::vector<Diag> errs, notes;
    const std::string code = "// spread\nm1 = m1\na = circle(radius: m1)\noutput(a)\n";
    CHECK(CodeToGraph(code, Graph(), &g, &errs, &notes));
    CHECK(errs.empty() && notes.size() == 1);
    CHECK(!notes.empty() && notes[0].pos.line == 1);
    const std::string printed = GraphToCode(g);
    CHECK(printed.find("// spread") == std::string::npos && printed.find("m1 = m1") == std::string::npos);
    CHECK(printed.find("radius: m1") != std::string::npos);
}

TEST(note_on_group_return_chain)
{
    Graph g, back;
    const std::string code = "group turn(geometry: geometry) {\n  // x\n"
                             "  return geometry |> circle(count: 3) |> rotate()\n}\n"
                             "a = points(1) |> turn()\noutput(a)\n";
    if (!Read(code, &g) || g.groups.empty() || !g.groups[0].body) {
        CHECK(false);
        return;
    }
    const Graph& body = *g.groups[0].body;
    const Node* ret = body.FindKey("return");
    const Node* last = ret ? body.Find(ret->In("geometry")->link.from) : nullptr;
    CHECK(last && last->type == "rotate" && last->label == "x");
    const std::string printed = GraphToCode(g);
    CHECK(printed.find("  // x\n") != std::string::npos);
    CHECK(Read(printed, &back) && GraphToCode(back) == printed);
}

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
    CHECK(!CodeToGraph("g = points(int3(1, 2, 3).x)\noutput(g)\n", Graph(), &g, &errors, &notes));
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
