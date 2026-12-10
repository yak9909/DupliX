// Plan E Task 7: geometry nodes, built-in groups from their definitions, and the Output.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include "dxg6/eval_internal.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

bool Has(const std::vector<std::string>& w, const std::string& part)
{
    for (const std::string& s : w)
        if (s.find(part) != std::string::npos) return true;
    return false;
}
double Len(const dxg::Element& e) { return std::hypot(e.pos[0], e.pos[1], e.pos[2]); }

}  // namespace

TEST(geo_layer_values_become_leaves)
{
    const auto a = Run("layer[0] |> points(5);");
    CHECK(a.size() == 5);
    for (const auto& e : a) CHECK(e.source == 0);
    const auto b = Run("points(3);");
    CHECK(b.size() == 3);
    for (const auto& e : b) CHECK(e.source == -1);
    const auto c = Run("layer[4];");
    CHECK(c.size() == 1 && c[0].source == 4);
}

TEST(geo_placements)
{
    const auto g = Run("grid(count_x: 3, count_y: 1, spacing_x: 100);");
    CHECK(g.size() == 3);
    if (g.size() == 3) CHECK(g[0].pos[0] == -100 && g[1].pos[0] == 0 && g[2].pos[0] == 100);
    // a field in a placement's input that is not structural: per copy (02, D46)
    const auto c = Run("circle(count: 4, radius: 100 + @index * 10);");
    CHECK(c.size() == 4);
    for (size_t k = 0; k < c.size(); k++) CHECK_NEAR(Len(c[k]), 100 + 10.0 * k, 1e-9);
    // the first copy of a full circle is at 12 o'clock (-y)
    if (!c.empty()) CHECK_NEAR(c[0].pos[1], -100, 1e-9);
    const auto r = Run("repeat(count: 3, step: affine(position: vec(10, 0, 0)));");
    CHECK(r.size() == 3);
    if (r.size() == 3) CHECK_NEAR(r[2].pos[0], 20, 1e-9);
    const auto nested = Run("circle(count: 3, radius: 10) |> grid(count_x: 2, count_y: 1, spacing_x: 100);");
    CHECK(nested.size() == 6);
    const auto d = Run("points(5) |> delete(selection: @index % 2 == 1);");
    CHECK(d.size() == 3);
}

TEST(geo_fan_merge)
{
    const auto e = Run("layer[0] |> merge(ident, circle(count: 3));");
    CHECK(e.size() == 4);
    if (e.size() != 4) return;
    CHECK(Len(e[0]) == 0);
    for (size_t k = 1; k < 4; k++) CHECK_NEAR(Len(e[k]), 300, 1e-9);
    for (const auto& x : e) CHECK(x.source == 0);
}

TEST(geo_source_lane_ignores_input)
{
    // lane 1 wraps the 2 copies into one entry (they stay 2 leaves); lane 2 starts with a source and does not take them
    const auto e = Run("points(2) |> merge(ident, layer[2] |> points(3));");
    CHECK(e.size() == 5);
    if (e.size() != 5) return;
    CHECK(e[0].source == -1 && e[1].source == -1);
    for (size_t k = 2; k < 5; k++) CHECK(e[k].source == 2);
}

TEST(geo_pick_writes_to_nearest_candidate_merge)
{
    const auto a = Run("merge(layer[0], layer[1]) |> grid(count_x: 6, count_y: 1) |> pick(@index % 2);");
    CHECK(a.size() == 6);
    for (size_t k = 0; k < a.size(); k++) CHECK(a[k].source == (int)(k % 2));
    const auto b = Run("merge(layer[0], layer[1]) |> merge(ident, circle(count: 3)) |> circle(count: 4) |> pick(@index % 2);");
    CHECK(b.size() == 16);
    for (size_t k = 0; k < b.size(); k++) CHECK(b[k].source == (int)(k % 2));
    // without pick: both candidates drawn
    CHECK(Run("merge(layer[0], layer[1]) |> grid(count_x: 6, count_y: 1);").size() == 12);
}

// final review I1: fan lanes of different depth: pick writes on the entries that hold the candidates, in each lane
TEST(geo_pick_fan_lanes_of_different_depth)
{
    const auto e = Run("merge(layer[0], layer[1]) |> merge(ident, circle(count: 3) |> line(count: 2)) |> pick(@index % 2);");
    CHECK(e.size() == 7);
    for (size_t k = 0; k < e.size(); k++) CHECK(e[k].source == (int)(k % 2));
}

// final review minor 2: one stage past the cap is not cut before a Delete; the output is (design 02 "上限")
TEST(geo_stage_not_cut_before_delete)
{
    std::vector<std::string> w;
    CHECK(Run("points(200000) |> delete(selection: @index < 150000);", TestCtx(), &w).size() == 50000);
    CHECK(!Has(w, "cut to"));
    CHECK(Run("points(200000);", TestCtx(), &w).size() == 100000);
    CHECK(Has(w, "cut to"));
}

TEST(geo_pick_without_target_is_problem)
{
    std::vector<std::string> w;
    const auto e = Run("pick(1) |> grid(count_x: 2, count_y: 1);", TestCtx(), &w);
    CHECK(e.size() == 2);
    CHECK(Has(w, "候補を受け取る配置がありません"));
    std::vector<std::string> w2;
    Run("merge(layer[0], layer[1]) |> pick(1);", TestCtx(), &w2);
    CHECK(Has(w2, "候補を受け取る配置がありません"));
}

TEST(geo_pick_keeps_ids)
{
    const auto a = Run("merge(layer[0], layer[1]) |> grid(count_x: 6, count_y: 1) |> pick(0);");
    const auto b = Run("merge(layer[0], layer[1]) |> grid(count_x: 6, count_y: 1) |> pick(1);");
    CHECK(a.size() == 6 && b.size() == 6);
    for (size_t k = 0; k < a.size() && k < b.size(); k++) {
        CHECK(a[k].id == b[k].id);
        CHECK(a[k].source == 0 && b[k].source == 1);
    }
}

TEST(geo_set_attr_reads_before)
{
    const auto e = Run("points(1) |> @{ @x = 10; @y = 20 } |> @{ @x = @y; @y = @x };");
    CHECK(e.size() == 1);
    if (e.size() == 1) CHECK(e[0].pos[0] == 20 && e[0].pos[1] == 10);
    const auto s = Run("points(3) |> set_attr(selection: @index == 1, @{ @x = 5 });");
    CHECK(s.size() == 3);
    if (s.size() == 3) CHECK(s[0].pos[0] == 0 && s[1].pos[0] == 5 && s[2].pos[0] == 0);
    // a named attribute written and read downstream
    const auto n = Run("points(3) |> @{ @k = @index * 2 } |> @{ @z = @k };");
    if (n.size() == 3) CHECK(n[2].pos[2] == 4);
}

TEST(geo_weight_downstream_wins)
{
    const auto a = Run("points(1) |> @{ @weight = 0.25 } |> @{ @weight = 0.5 };");
    CHECK(a.size() == 1 && a[0].weight == 0.5);
    const auto b = Run("points(2) |> @{ @weight = 0.25 } |> grid(count_x: 2, count_y: 1) |> @{ @weight = 0.75 };");
    CHECK(b.size() == 4);
    for (const auto& e : b) CHECK(e.weight == 0.75);
    const auto c = Run("points(2) |> @{ @weight = 0.25 } |> grid(count_x: 2, count_y: 1);");
    for (const auto& e : c) CHECK(e.weight == 0.25);
}

TEST(geo_same_expression_same_result)
{
    const auto e = Run("h = () => points(2) |> @{ @x = random() * 100 };\nmerge(h(), h());");
    CHECK(e.size() == 4);
    if (e.size() != 4) return;
    CHECK(e[0].pos[0] == e[2].pos[0] && e[1].pos[0] == e[3].pos[0]);
    CHECK(e[0].pos[0] != e[1].pos[0]);
    CHECK(e[0].id != e[2].id && e[1].id != e[3].id);
}

TEST(geo_cap_counted_before_expanding)
{
    // the shortest of 3 runs: what is checked is that nothing is expanded (160000 x 160000 leaves would take minutes),
    // not the machine's load at the time (dev-log 6, 12/10 21:40)
    std::vector<std::string> w;
    std::vector<dxg::Element> e;
    double sec = 1e9;
    for (int run = 0; run < 3; run++) {
        const auto t0 = std::chrono::steady_clock::now();
        e = Run("grid(count_x: 400, count_y: 400) |> grid(count_x: 400, count_y: 400);", TestCtx(), &w);
        sec = std::min(sec, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    std::printf("  400x400 |> 400x400: %.3f s (shortest of 3)\n", sec);
    CHECK(e.size() == 100000);
    CHECK(sec < 1.0);
    int cuts = 0;
    for (const std::string& s : w)
        if (s.find("cut to") != std::string::npos) cuts++;
    CHECK(cuts == 1);
}

TEST(geo_flatten_keeps_ids_and_world)
{
    const auto a = Run("circle(count: 3) |> grid(count_x: 2, count_y: 2) |> @{ @z = 5 };");
    const auto b = Run("circle(count: 3) |> grid(count_x: 2, count_y: 2) |> @{ @z = 5 } |> flatten();");
    CHECK(a.size() == 12 && b.size() == 12);
    for (size_t k = 0; k < a.size() && k < b.size(); k++) {
        CHECK(a[k].id == b[k].id);
        for (int i = 0; i < 3; i++) CHECK_NEAR(a[k].pos[i], b[k].pos[i], 1e-9);
    }
}

TEST(geo_set_layer)
{
    const auto e = Run("merge(layer[0] |> points(2), points(2)) |> set_layer(3);");
    CHECK(e.size() == 4);
    for (const auto& x : e) CHECK(x.source == 3);
    const auto s = Run("points(3) |> set_layer(@index, selection: @index > 0);");
    CHECK(s.size() == 3);
    if (s.size() == 3) CHECK(s[0].source == -1 && s[1].source == 1 && s[2].source == 2);
    // a placed tree: every leaf under the entry
    const auto t = Run("points(2) |> grid(count_x: 2, count_y: 1) |> set_layer(@index + 4);");
    CHECK(t.size() == 4);
    if (t.size() == 4) CHECK(t[0].source == 4 && t[1].source == 4 && t[2].source == 5 && t[3].source == 5);
}

TEST(geo_layer_range_skips_empty)
{
    EvalContext ctx = TestCtx();
    ctx.layersSet = 0b1011;  // layer[0], layer[1], layer[3]
    const auto e = Run("layer_range(0, count: 4) |> points(1);", ctx);
    CHECK(e.size() == 3);
    if (e.size() == 3) CHECK(e[0].source == 0 && e[1].source == 1 && e[2].source == 3);
}

TEST(geo_builtin_groups_draw)
{
    // the definitions read and run: counts of the placements
    CHECK(Run("polar(rings: 2, count: 5);").size() == 10);
    CHECK(Run("fibonacci(count: 7);").size() == 7);
    CHECK(Run("sphere(rows: 2, cols: 3);").size() == 8);
    CHECK(Run("point(count: 4);").size() == 4);
    CHECK(Run("line(count: 3);").size() == 3);
    const auto o = Run("grid(count_x: 2, count_y: 1, spacing_x: 100) |> orbit(rotation: vec(0, 0, 90));");
    CHECK(o.size() == 2);
    if (o.size() == 2) CHECK_NEAR(o[1].pos[1], 50, 1e-9);
    const auto m = Run("points(1) |> move(position: vec(3, 4, 0)) |> fade(opacity: 50);");
    CHECK(m.size() == 1);
    if (m.size() == 1) CHECK(m[0].pos[0] == 3 && m[0].pos[1] == 4 && m[0].opacity == 0.5);
    // a user's group
    const auto u = Run("ring = (n: 6) => circle(count: n, radius: 20);\nring(n: 3) |> grid(count_x: 2, count_y: 1);");
    CHECK(u.size() == 6);
}

TEST(geo_builtin_definitions_read)
{
    const std::vector<std::string> errors = BuiltinDefinitionErrors();
    for (const std::string& e : errors) std::printf("  %s\n", e.c_str());
    CHECK(errors.empty());
}
