// Set Block is an owned, depth-zero group (design 03).
#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

bool ReadEach(const std::string& code, Graph* g)
{
    std::vector<Diag> errors, notes;
    if (CodeToGraph(code, Graph{}, g, &errors, &notes)) return true;
    for (const Diag& e : errors) std::printf("  line %d: %s\n", e.pos.line, e.msg.c_str());
    return false;
}

bool HasBody(const Graph& g, const Node* node)
{
    return node && Serialize(g).find("group_body " + std::to_string(node->id) + "\n") != std::string::npos;
}

void CheckEachRoundTrip(const std::string& code, const char* form)
{
    Graph first, saved, second;
    if (!ReadEach(code, &first)) {
        CHECK(false);
        return;
    }
    CHECK(Parse(Serialize(first), &saved));
    const std::string printed = GraphToCode(saved);
    CHECK(printed.find(form) != std::string::npos);
    CHECK(ReadEach(printed, &second));
    std::string why;
    const bool same = SameGraph(first, second, &why);
    if (!same) std::printf("  %s\n  code:\n%s\n", why.c_str(), printed.c_str());
    CHECK(same);
    CHECK(GraphToCode(second) == printed);
}

}  // namespace

TEST(each_is_a_group_node)
{
    Graph g;
    CHECK(ReadEach("g = grid(3, 1)\nh = each g { scale *= 2 }\noutput(h)\n", &g));
    const Node* node = g.FindKey("h");
    CHECK(HasBody(g, node));
    if (!node) return;
    CHECK(node->type == "each" && DepthChange(g, *node) == 0);
    CHECK(node->inputs.size() == 1 && node->In("geometry") && OutputsOf(g, *node).size() == 1);
    CHECK(!g.FindKey("h.1"));
    CHECK(Serialize(g).find(" h.1\n") != std::string::npos);
}

TEST(each_group_matches_zone_ids)
{
    Graph g;
    CHECK(ReadEach(R"CODE(g = grid(3, 1)
s = g |> set_scale(vec(0.8, 0.8, 0.8), selection: index == 0)
h = each s {
  if scale.x < 1 {
    scale *= 2
    position += vec(0, 7, 0)
  }
  opacity = random()
}
output(h)
)CODE", &g));
    CHECK(HasBody(g, g.FindKey("h")));
    EvalContext ctx;
    ctx.seed = 27;
    CHECK(!g.FindKey("h.4.opacity") && Serialize(g).find(" h.4.opacity\n") != std::string::npos);
    const auto got = Evaluate(g, ctx);
    CHECK(got.warnings.empty());
    // Taken from dxg5_test on b851ddb with the same code and seed, before changing the representation.
    const char* expected = R"RESULT(elements 3 copyScale 1.000000
e 0 79bf0750dbe16325 pos -100.0000 7.0000 0.0000 basis 1.000000 0.000000 0.000000 0.000000 1.000000 0.000000 0.000000 0.000000 1.000000 scale 1.600000 1.600000 1.600000 op 0.083375 src -1
e 1 8b68552349ba4502 pos 0.0000 0.0000 0.0000 basis 1.000000 0.000000 0.000000 0.000000 1.000000 0.000000 0.000000 0.000000 1.000000 scale 1.000000 1.000000 1.000000 op 0.775723 src -1
e 2 4bf5f1018582f0fa pos 100.0000 0.0000 0.0000 basis 1.000000 0.000000 0.000000 0.000000 1.000000 0.000000 0.000000 0.000000 1.000000 scale 1.000000 1.000000 1.000000 op 0.464643 src -1
)RESULT";
    const std::string actual = dxg::FormatElements(got);
    if (actual != expected) std::printf("  expected:\n%s  actual:\n%s", expected, actual.c_str());
    CHECK(actual == expected);
}

TEST(each_inlets_for_outer_names)
{
    Graph g;
    CHECK(ReadEach(
        "k = math_add(3, 7)\ng2 = grid(3, 1)\ng = points(3)\n"
        "h = each g { position += vec(k, at(g2, index).position.x, 0); opacity = k / 20 }\noutput(h)\n", &g));
    const Node* node = g.FindKey("h");
    CHECK(HasBody(g, node));
    if (!node) return;
    CHECK(node->inputs.size() == 3);
    if (node->inputs.size() != 3) return;
    CHECK(node->inputs[0].name == "geometry" && node->inputs[1].name == "k" && node->inputs[2].name == "g2");
    CHECK(g.FindKey("k") && node->inputs[1].link.from == g.FindKey("k")->id);
    CHECK(g.FindKey("g2") && node->inputs[2].link.from == g.FindKey("g2")->id);
    const auto got = Evaluate(g, {});
    CHECK(got.warnings.empty() && got.elements.size() == 3);
    for (size_t i = 0; i < got.elements.size(); ++i) {
        CHECK_NEAR(got.elements[i].pos[0], 10, 1e-9);
        CHECK_NEAR(got.elements[i].pos[1], (double(i) - 1) * 100, 1e-9);
        CHECK_NEAR(got.elements[i].opacity, 0.5, 1e-9);
    }
    CheckEachRoundTrip(
        "k = math_add(3, 7)\ng2 = grid(3, 1)\ng = points(3)\n"
        "h = each g { position += vec(k, at(g2, index).position.x, 0); opacity = k / 20 }\noutput(h)\n",
        "h = each g {");
}

TEST(each_in_chain_round_trip)
{
    CheckEachRoundTrip(
        "g = grid(3, 1) |> each { position += vec(0, 10, 0) } |> set_opacity(0.5)\noutput(g)\n",
        " |> each {\n");
}

TEST(each_single_statement_round_trip)
{
    const std::string code = "g = grid(3, 1)\nh = each g { scale *= 2 }\noutput(h)\n";
    CheckEachRoundTrip(code, "h = each g {\n");
    Graph g;
    CHECK(ReadEach(code, &g));
    CHECK(HasBody(g, g.FindKey("h")));
}

TEST(each_call_level)
{
    const std::string start = "g = circle(count: 3, radius: 20) |> grid(2, 1)\n";
    Graph g, ref;
    CHECK(ReadEach(start + "h = g |> each(level: g_circle) { scale *= 2 }\noutput(h)\n", &g));
    CHECK(ReadEach(start + "h = g |> set_scale(scale * 2, level: g_circle)\noutput(h)\n", &ref));
    const auto actual = Evaluate(g, {});
    CHECK(actual.warnings.empty() && actual.elements.size() == 6);
    CHECK(dxg::FormatElements(actual) == dxg::FormatElements(Evaluate(ref, {})));
}

TEST(each_pick_assignment)
{
    Graph g;
    CHECK(ReadEach(
        "m = merge(layer(1), layer(2))\ng = grid(4, 1, geometry: m)\nh = each g { pick = index % 2 }\noutput(h)\n", &g));
    CHECK(HasBody(g, g.FindKey("h")));
    CHECK(!g.FindKey("h.1"));
    CHECK(Serialize(g).find(" pick ") != std::string::npos);
    EvalContext ctx;
    ctx.layersSet = 3;
    const auto got = Evaluate(g, ctx);
    CHECK(got.warnings.empty() && got.elements.size() == 4);
    for (size_t i = 0; i < got.elements.size(); ++i) CHECK(got.elements[i].source == int(i % 2));
}

TEST(each_if_once_as_group)
{
    Graph g;
    CHECK(ReadEach(
        "g = points(3)\ns = g |> set_scale(vec(0.8, 0.8, 0.8), selection: index == 0)\nh = each s {\n"
        "  if scale.x < 1 { scale *= 2; position += vec(10, 0, 0) } else { opacity = 0.5 }\n}\noutput(h)\n", &g));
    CHECK(HasBody(g, g.FindKey("h")));
    CHECK(!g.FindKey("h.1") && Serialize(g).find(" capture ") != std::string::npos);
    const auto got = Evaluate(g, {});
    CHECK(got.warnings.empty() && got.elements.size() == 3);
    if (got.elements.size() != 3) return;
    CHECK_NEAR(got.elements[0].scale[0], 1.6, 1e-9);
    CHECK_NEAR(got.elements[0].pos[0], 10, 1e-9);
    CHECK_NEAR(got.elements[0].opacity, 1, 1e-9);
    CHECK_NEAR(got.elements[1].opacity, 0.5, 1e-9);
}

TEST(each_ungroup_preserves_result)
{
    Graph g;
    CHECK(ReadEach(
        "g = grid(3, 1)\nh = each g { old = position; scale *= 2; position = old + vec(0, 10, 0); opacity = random() }\noutput(h)\n", &g));
    const Node* block = g.FindKey("h");
    CHECK(block);
    if (!block) return;
    const auto before = Evaluate(g, {});
    CHECK(before.warnings.empty() && before.elements.size() == 3);
    CHECK(UngroupNode(g, block->id));
    CHECK(!g.FindKey("h"));
    for (const char* key : {"h_1", "h_2", "h_3", "h_4"}) CHECK(g.FindKey(key));
    const auto after = Evaluate(g, {});
    CHECK(after.warnings.empty() && dxg::FormatElements(before) == dxg::FormatElements(after));
    Graph read;
    CHECK(ReadEach(GraphToCode(g), &read));
    CHECK(dxg::FormatElements(before) == dxg::FormatElements(Evaluate(read, {})));
}

TEST(each_constant_inlet_round_trip)
{
    CheckEachRoundTrip("g = grid(3, 1)\nk = 7\nh = each g { position += vec(0, k, 0) }\noutput(h)\n", "h = each g {");
}

TEST(each_reads_an_outer_field_and_capture)
{
    const char* code =
        "g = points(3)\np = g |> set_position(vec(index, 0, 0))\n"
        "base, old = capture(p, position)\nf = (e) => e.position.x * 2\n"
        "h = each base { position += vec(10, 0, 0); opacity = (f - old.x) / 100 }\n"
        "output(h)\n";
    Graph g;
    CHECK(ReadEach(code, &g));
    const Node* node = g.FindKey("h");
    CHECK(node && node->inputs.size() == 3 && node->In("f") && node->In("old"));
    const auto got = Evaluate(g, {});
    CHECK(got.warnings.empty() && got.elements.size() == 3);
    for (size_t i = 0; i < got.elements.size(); ++i) {
        CHECK_NEAR(got.elements[i].pos[0], 10 + double(i), 1e-9);
        CHECK_NEAR(got.elements[i].opacity, (20 + double(i)) / 100, 1e-9);
    }
    CheckEachRoundTrip(code, "h = each ");
}

TEST(each_nested_if_round_trip)
{
    CheckEachRoundTrip(
        "g = points(3)\nh = each g {\n"
        "  if index < 2 {\n"
        "    if index == 0 { opacity = 0.3 } else { opacity = 0.7 }\n"
        "    position += vec(1, 0, 0)\n"
        "  } else { scale *= 2 }\n}\noutput(h)\n",
        "h = each g {");
}
