// Task 5: code -> graph (names, types, keys, capture, each), and the Expression node's evaluation.
#include <cmath>
#include <string>

#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx()
{
    EvalContext c;
    c.macro = [](int k, double) { return k == 1 ? 2.0 : 0.0; };
    c.intMacro = [](int k, double) { return k == 0 ? (int64_t)3 : (int64_t)0; };
    return c;
}

bool Build(const std::string& code, Graph* g, std::string* firstError = nullptr, std::vector<Diag>* notes = nullptr,
           const Graph& prev = Graph())
{
    std::vector<Diag> errs, n;
    const bool ok = CodeToGraph(code, prev, g, &errs, notes ? notes : &n);
    if (firstError) *firstError = errs.empty() ? "" : std::to_string(errs[0].pos.line) + ": " + errs[0].msg;
    if (!ok && errs.empty()) std::printf("  (no error given)\n");
    if (!ok && !firstError) std::printf("  %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return ok;
}

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

}  // namespace

TEST(lower_basic)
{
    Graph g;
    CHECK(Build("g = points(5)\ng = g |> set_position(position + vec(0, sin(index * 0.3) * 20, 0))\noutput(g)\n", &g));
    const auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 5 && r.warnings.empty());
    if (r.elements.size() == 5) CHECK_NEAR(r.elements[3].pos[1], std::sin(0.9) * 20, 1e-12);
    for (const auto& w : r.warnings) std::printf("  warning: %s\n", w.c_str());
}

TEST(selection_code_round_trip)
{
    const std::string code = "a = set_scale(geometry: points(3), vec(2,2,2), selection: index == 1)\noutput(a)";
    Graph g;
    const bool built = Build(code, &g);
    CHECK(built);
    if (!built) return;
    const std::string printed = GraphToCode(g);
    CHECK(Has(printed, "selection: index == 1"));
    CHECK(!Has(printed, "where"));
    Graph roundTrip;
    CHECK(Build(printed, &roundTrip) && GraphToCode(roundTrip) == printed);
}

TEST(selection_rejects_old_argument)
{
    Graph g;
    std::string error;
    CHECK(!Build("a = set_scale(geometry: points(3), vec(2,2,2), where: index == 1)\noutput(a)", &g, &error));
    CHECK(Has(error, "set_scale() has no input 'where'"));
}

TEST(lower_macros_and_constants)
{
    Graph g;
    CHECK(Build("g = points(i1)\ng = g |> set_position(vec(index * m2, 6 * 2, 0))\ng = g |> set_scale(0.5)\noutput(g)\n", &g));
    const auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 3);
    if (r.elements.size() == 3) {
        CHECK_NEAR(r.elements[2].pos[0], 4, 1e-12);
        CHECK_NEAR(r.elements[2].pos[1], 12, 1e-12);
        CHECK_NEAR(r.elements[2].scale[0], 0.5, 0);
    }
    CHECK_NEAR(r.copyScale, 1, 0);
    const Node* p = g.FindKey("g");
    CHECK(p && p->type == "points" && g.Find(p->In("count")->link.from)->key == "i1");
}

TEST(lower_rejects_unknown_name)
{
    Graph g;
    std::string e;
    CHECK(!Build("g = points(3)\ng2 = g |> set_position(vec(ix, 0, 0))\noutput(g2)\n", &g, &e));
    CHECK(Has(e, "2: ") && Has(e, "unknown name 'ix'"));
    // a group that keeps ix makes it known (Task 7); a store does now
    CHECK(Build("g = points(3)\ng = g |> store(\"ix\", index)\ng2 = g |> set_position(vec(ix, 0, 0))\noutput(g2)\n", &g, &e));
}

TEST(lower_rejects_field_in_variable)
{
    Graph g;
    std::string e;
    CHECK(!Build("p = position\n", &g, &e));
    CHECK(Has(e, "(e) =>") && Has(e, "g.position"));
    CHECK(!Build("g = points(2)\nq = index * 2\n", &g, &e));
    CHECK(Build("n = m2 * 2\ng = points(n)\noutput(g)\n", &g, &e));  // a single value may be named
}

TEST(lower_rejects_field_to_count)
{
    Graph g;
    std::string e;
    CHECK(!Build("g = points(index)\n", &g, &e));
    CHECK(Has(e, "cannot vary per element"));
}

TEST(lower_rejects_type)
{
    Graph g;
    std::string e;
    CHECK(!Build("g = points(3)\nh = g |> set_position(true)\n", &g, &e));
    CHECK(Has(e, "type mismatch"));
    CHECK(!Build("g = points(3)\nh = set_position(geometry: points(2), g)\n", &g, &e));
    CHECK(!Build("output(5)\n", &g, &e));
}

TEST(lower_rejects_loop)
{
    Graph g;
    std::string e;
    CHECK(!Build("a = b |> set_position(vec(1, 0, 0))\nb = a |> set_position(vec(1, 0, 0))\n", &g, &e));
    CHECK(Has(e, "unknown name 'b'"));
    CHECK(!Build("output(points(1))\noutput(points(2))\n", &g, &e) && Has(e, "Output"));
}

TEST(reapply_keeps_keys)
{
    const std::string code = "s = points(4)\ns = s |> set_scale(vec(2, 2, 2))\noutput(s)\n";
    Graph a, b;
    std::vector<Diag> notes;
    CHECK(Build(code, &a, nullptr, &notes));
    bool renamed = false;
    for (const Diag& d : notes) renamed |= Has(d.msg, "renamed s to s_2");
    CHECK(renamed);
    CHECK(a.FindKey("s") && a.FindKey("s_2"));
    CHECK(Build(code, &b, nullptr, nullptr, a));
    const auto ra = Evaluate(a, Ctx()), rb = Evaluate(b, Ctx());
    CHECK(ra.elements.size() == 4 && rb.elements.size() == 4);
    if (ra.elements.size() == 4 && rb.elements.size() == 4) CHECK(ra.elements[2].id == rb.elements[2].id);
    CHECK(a.FindKey("s")->id == b.FindKey("s")->id);
    // a node moved in the editor keeps its place when the code is applied again
    a.FindKey("s")->x = 777;
    Graph c;
    CHECK(Build(code, &c, nullptr, nullptr, a));
    CHECK(c.FindKey("s")->x == 777);
}

TEST(capture_syntax)
{
    Graph g;
    CHECK(Build("g = points(3)\ng = g |> set_position(vec(index, 0, 0))\nb = g.position\ng = g |> set_position(vec(0, 0, 0))\n"
                "g = g |> store(\"old\", b)\ng = g |> set_position(old)\noutput(g)\n",
                &g));
    const auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 3);
    if (r.elements.size() == 3) CHECK_NEAR(r.elements[2].pos[0], 2, 0);
    Graph h;
    CHECK(Build("g = points(2)\ng_b, b = capture(g, index * 3)\nh = g_b |> set_position(vec(b, 0, 0))\noutput(h)\n", &h));
    const auto s = Evaluate(h, Ctx());
    CHECK(s.elements.size() == 2 && s.elements[1].pos[0] == 3);
}

TEST(lambda_and_at)
{
    Graph g;
    CHECK(Build("p = (e) => e.index * 10\ng = points(3)\ng = g |> set_position(vec(p, 0, 0))\n"
                "h = g |> set_position(vec(position.x, at(g, index - 1).position.x, 0))\noutput(h)\n",
                &g));
    const auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 3);
    if (r.elements.size() == 3) {
        CHECK_NEAR(r.elements[2].pos[0], 20, 0);
        CHECK_NEAR(r.elements[2].pos[1], 10, 0);
        CHECK_NEAR(r.elements[0].pos[1], 0, 0);
    }
    std::string e;
    CHECK(!Build("p = (e) => position\n", &g, &e) && Has(e, "e.position"));
}

TEST(each_if_once)
{
    Graph g;
    CHECK(Build("g = points(3)\ng = g |> set_scale(vec(0.8, 0.8, 0.8), selection: index == 0)\nh = each g {\n"
                "  if scale.x < 1 {\n    scale *= 2\n    position += vec(1, 0, 0)\n  }\n  old = position\n"
                "  position = vec(9, 0, 0)\n  store(\"was\", old)\n}\nk = h |> set_position(was)\noutput(k)\n",
                &g));
    const auto r = Evaluate(g, Ctx());
    CHECK(r.elements.size() == 3);
    for (const auto& w : r.warnings) std::printf("  warning: %s\n", w.c_str());
    if (r.elements.size() == 3) {
        CHECK_NEAR(r.elements[0].scale[0], 1.6, 1e-12);
        CHECK_NEAR(r.elements[0].pos[0], 1, 0);   // moved although its scale is no longer < 1
        CHECK_NEAR(r.elements[1].scale[0], 1, 0);
        CHECK_NEAR(r.elements[1].pos[0], 0, 0);
    }
    const Node* z = g.FindKey("h");
    CHECK(z && z->type == "each" && z->body);
    const Node* cond = z && z->body ? z->body->FindKey("h.1") : nullptr;
    CHECK(cond && cond->type == "capture" && cond->text.empty());
    std::string e;
    CHECK(!Build("g = points(1)\nif true { }\n", &g, &e));
}
