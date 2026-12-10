// Plan E Task 9: the built-in groups: the C++ stand-ins agree with the definitions; the group's Seed; structural
// parameters.
#include <cmath>
#include <string>

#include "dxg6/eval_internal.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

// the tree the body draws, flattened (all its attributes)
Geometry Leaves(const std::string& code, bool byDefinition)
{
    const Graph g = Read(code);
    EvalContext ctx = TestCtx();
    ctx.groupsByDefinition = byDefinition;
    dxg::EvalResult res;
    Evaluator ev(g, ctx, res);
    const Node* out = g.OutputNode();
    if (!out) return Geometry();
    return FlattenLeaves(*AsTree(ev.InputGeo(*out)), 100000, nullptr);
}

bool Near(const Value& a, const Value& b)
{
    if (a.type != b.type) return false;
    const double eps = 1e-9;
    switch (a.type) {
    case Type::Float: return std::fabs(a.f - b.f) <= eps * (1 + std::fabs(a.f));
    case Type::Int:
    case Type::Bool: return a.i == b.i;
    case Type::Vector:
        return std::fabs(a.v.x - b.v.x) <= eps * (1 + std::fabs(a.v.x)) && std::fabs(a.v.y - b.v.y) <= eps * (1 + std::fabs(a.v.y)) &&
               std::fabs(a.v.z - b.v.z) <= eps * (1 + std::fabs(a.v.z));
    case Type::Rotation: return SameRotation(a.q, b.q, 1e-9);
    default: return true;
    }
}

bool Same(const std::string& code)
{
    const Geometry a = Leaves(code, false), b = Leaves(code, true);
    bool ok = a.count == b.count && a.id == b.id && a.layer == b.layer;
    for (const auto& [name, col] : b.attrs) {
        auto it = a.attrs.find(name);
        if (it == a.attrs.end() || it->second.size() != col.size()) {
            ok = false;
            std::printf("  %s: column %s\n", code.c_str(), name.c_str());
            continue;
        }
        for (size_t k = 0; k < col.size(); k++)
            if (!Near(it->second.Get(k), col.Get(k))) {
                std::printf("  %s: %s[%zu] differs\n", code.c_str(), name.c_str(), k);
                ok = false;
                break;
            }
    }
    for (const auto& kv : a.attrs)
        if (!b.attrs.count(kv.first)) ok = false, std::printf("  %s: extra column %s\n", code.c_str(), kv.first.c_str());
    if (a.count != b.count) std::printf("  %s: %zu vs %zu\n", code.c_str(), a.count, b.count);
    return ok;
}

}  // namespace

TEST(groups_native_equals_definition)
{
    const char* codes[] = {
        "grid();", "circle();", "line();", "polar();", "fibonacci();", "fibonacci(shape: 1);", "sphere();", "point();",
        "grid(count_x: 4, count_y: 3, spacing_x: 50, spacing_y: 80);",
        "circle(count: 7, radius: 100 + @index * 5, sweep: 180);",
        "circle(count: 1);",
        "line(count: 4, offset: vec(10, 20, 30));",
        "line(count: 1);",
        "circle(count: 3) |> grid();",
        "layer[2] |> grid(count_x: 2, count_y: 2) |> circle(count: 3, radius: random() * 100);",
        "grid() |> rotate(rotation: vec(10, 20, 30));",
        "grid() |> map(rotate(rotation: vec(10, 20, 30), local: true));",
        "grid() |> scale(scale: vec(50, 200, 100));",
        "grid() |> map(scale(scale: vec(150, 150, 150)));",
        "grid() |> move(position: vec(1, 2, 3));",
        "grid() |> map(move(position: vec(1, 2, 3)));",
        "grid() |> fade(opacity: 40);",
        "grid() |> orbit(rotation: vec(0, 0, 45));",
        "circle(count: 5) |> align_outward();",
        "grid() |> map(align_outward());",
        "points(2) |> grid(count_x: 3, count_y: 1) |> map(level: 2, circle(count: @index.0 + 1));",
        "points(1) |> iterate(count: 3, map(level: leaves, line(count: 2)));",
        // final review I5: fields that read the attributes the definition's earlier blocks wrote
        "circle(count: 4, radius: 100 + @t * 50);",
        "circle(count: 4, radius: 100 + @angle);",
        "circle(count: 5, sweep: 360 - @t * 400);",
        "grid(count_x: 3, count_y: 2, spacing_x: 10 + @ix * 5, spacing_y: 10 + @iy * 3);",
        "polar(rings: 2, count: 3, radius: 50 + @angle, step: 10 + @ring + @ix);",
        "fibonacci(count: 6, radius: 100 + @t * 10 + @h + @angle);",
        "sphere(rows: 2, cols: 3, radius: 100 + @lat + @lon + @row + @ix);",
        "line(count: 3, offset: vec(10 + @t, 0, 0));",
    };
    for (const char* c : codes) CHECK(Same(c));
}

TEST(groups_ids_from_points_key)
{
    const Geometry g = Leaves("grid(count_x: 2, count_y: 1);", false);
    CHECK(g.count == 2);
    if (g.count == 2) {
        CHECK(g.id[0] == dxg::MixId(KeyHash("points", 0), 0));
        CHECK(g.id[1] == dxg::MixId(KeyHash("points", 0), 1));
    }
    const Geometry d = Leaves("grid(count_x: 2, count_y: 1);", true);
    CHECK(d.id == g.id);
}

TEST(groups_rotate_outside_map_turns_positions)
{
    const auto e = Run("layer[0] |> points(1) |> move(position: vec(100, 0, 0)) |> rotate(rotation: vec(0, 0, 90));");
    CHECK(e.size() == 1);
    if (e.size() != 1) return;
    CHECK_NEAR(e[0].pos[0], 0, 1e-9);
    CHECK_NEAR(e[0].pos[1], 100, 1e-9);
    CHECK_NEAR(std::atan2(e[0].basis[3], e[0].basis[0]) * 180 / 3.14159265358979323846, 90, 1e-9);
    CHECK(e[0].source == 0);
}

TEST(groups_seed_mixing)
{
    const std::string h = "h = (seed: 0) => points(3) |> @{ @x = random() };\n";
    const auto a = Run(h + "h();");
    const auto b = Run(h + "h(seed: 0);");
    const auto c = Run(h + "h(seed: 5);");
    CHECK(a.size() == 3 && b.size() == 3 && c.size() == 3);
    bool differ = false;
    for (size_t k = 0; k < a.size() && k < b.size() && k < c.size(); k++) {
        CHECK(a[k].pos[0] == b[k].pos[0]);
        differ = differ || a[k].pos[0] != c[k].pos[0];
    }
    CHECK(differ);
    // a group without seed called inside: not mixed
    const std::string hk = "k = () => points(3) |> @{ @x = random() };\nh = (seed: 0) => k();\n";
    const auto d = Run(hk + "h();");
    const auto f = Run(hk + "h(seed: 5);");
    CHECK(d.size() == 3 && f.size() == 3);
    for (size_t k = 0; k < d.size() && k < f.size(); k++) {
        CHECK(d[k].pos[0] == f[k].pos[0]);
        CHECK(d[k].id == f[k].id);
    }
    // a group with seed called inside: mixed
    const std::string hj = "j = (seed: 0) => points(3) |> @{ @x = random() };\nh = (seed: 0) => j();\n";
    const auto p = Run(hj + "h();");
    const auto q = Run(hj + "h(seed: 5);");
    bool mixed = false;
    for (size_t k = 0; k < p.size() && k < q.size(); k++) mixed = mixed || p[k].pos[0] != q[k].pos[0];
    CHECK(mixed);
}

TEST(groups_structural_param)
{
    const Graph g = Read("ring = (n: 6) => circle(count: n);\nring(n: 3);");
    const UserGroup* u = FindUserGroup(g, "ring");
    CHECK(u && !u->params.empty() && u->params[0].structural);
    CHECK(ReadError("ring = (n: 6) => circle(count: n);\nring(n: @index);").find("要素ごとに変えられない") != std::string::npos);
    CHECK(Run("ring = (n: 6) => circle(count: n);\nring(n: 3);").size() == 3);
}

TEST(groups_source_and_defs)
{
    const std::string* s = GroupSource("grid");
    CHECK(s && s->rfind("grid = (", 0) == 0);
    CHECK(GroupSource("nothing") == nullptr);
    for (const NodeDef& d : GroupDefs()) CHECK(GroupSource(d.name) != nullptr);
}
