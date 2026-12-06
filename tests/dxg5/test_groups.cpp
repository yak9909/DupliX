// Task 7: the built-in groups: their code definitions and the C++ that stands in for them give the same elements;
#include <cmath>
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "graph/eval.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx(bool byDefinition, uint32_t layers = 0, int seed = 0)
{
    EvalContext c;
    c.macro = [](int k, double) { return k == 0 ? 4.0 : k == 1 ? 120.0 : k == 2 ? 100.0 : 0.0; };
    c.intMacro = [](int k, double) { return k == 0 ? (int64_t)3 : (int64_t)0; };
    c.groupsByDefinition = byDefinition;
    c.layersSet = layers;
    c.seed = seed;
    return c;
}

bool Read(const std::string& code, Graph* g)
{
    std::vector<Diag> errs, notes;
    if (CodeToGraph(code, Graph(), g, &errs, &notes)) return true;
    std::printf("  cannot read: %s (line %d)\n", errs.empty() ? "?" : errs[0].msg.c_str(), errs.empty() ? 0 : errs[0].pos.line);
    return false;
}

void Same(const std::string& code, uint32_t layers = 0, int seed = 0)
{
    Graph g;
    if (!Read(code, &g)) {
        CHECK(false);
        return;
    }
    const auto a = Evaluate(g, Ctx(true, layers, seed)), b = Evaluate(g, Ctx(false, layers, seed));
    for (const auto& w : a.warnings) std::printf("  definition warning: %s\n", w.c_str());
    for (const auto& w : b.warnings) std::printf("  native warning: %s\n", w.c_str());
    CHECK(a.warnings.empty() && b.warnings.empty());
    CHECK(a.elements.size() == b.elements.size());
    if (a.elements.size() != b.elements.size()) {
        std::printf("  %s: %zu vs %zu elements\n", code.c_str(), a.elements.size(), b.elements.size());
        return;
    }
    CHECK(!a.elements.empty());
    bool same = true;
    for (size_t k = 0; k < a.elements.size(); k++) {
        const dxg::Element &x = a.elements[k], &y = b.elements[k];
        bool s = x.id == y.id && x.source == y.source && std::fabs(x.opacity - y.opacity) <= 1e-9;
        for (int i = 0; i < 3; i++) s &= std::fabs(x.pos[i] - y.pos[i]) <= 1e-9 && std::fabs(x.scale[i] - y.scale[i]) <= 1e-9;
        for (int i = 0; i < 9; i++) s &= std::fabs(x.basis[i] - y.basis[i]) <= 1e-9;
        if (!s && same) {
            std::printf("  %s\n  element %zu: def pos %.9g %.9g %.9g src %d op %.6g / native pos %.9g %.9g %.9g src %d op %.6g\n", code.c_str(),
                        k, x.pos[0], x.pos[1], x.pos[2], x.source, x.opacity, y.pos[0], y.pos[1], y.pos[2], y.source, y.opacity);
        }
        same &= s;
    }
    CHECK(same);
}

}  // namespace

TEST(group_matches_native)
{
    Same("g = grid()\noutput(g)\n");
    Same("g = grid(4, 3, 30, 45.5) |> repeat(2, step: affine(position: vec(0, 0, 7))) |> set_position(position - vec(0, 0, 3.5))\n"
        "output(g)\n");
    Same("g = grid(count_x: i1, count_y: 1, spacing_x: m2, spacing_y: 100)\n"
        "output(g)\n");
    Same("c = circle()\noutput(c)\n");
    Same("c = circle(count: 7, radius: 90, sweep: 180) |> orbit(rotation: vec(0, 0, 120)) |> align_outward()\noutput(c)\n");
    Same("c = circle(count: 1, sweep: -400) |> align_outward()\noutput(c)\n");
    Same("p = polar()\noutput(p)\n");
    Same("p = polar(rings: 4, count: 7, radius: 35.5, step: 60)\noutput(p)\n");
    Same("p = polar(rings: 1, count: 1, radius: 0)\noutput(p)\n");
    Same("p = point()\noutput(p)\n");
    Same("c = circle(count: 3)\np = point(count: 4, geometry: c)\noutput(p)\n");
    Same("s = sphere()\noutput(s)\n");
    Same("s = sphere(rows: 3, cols: 5, radius: 77)\noutput(s)\n");
    Same("f = fibonacci()\noutput(f)\n");
    Same("f = fibonacci(count: 57, radius: 120, shape: 1)\noutput(f)\n");
    Same("f = fibonacci(count: 1, shape: 1)\noutput(f)\n");
    Same("l = line()\noutput(l)\n");
    Same("l = line(count: 5, offset: vec(65, 40, -10))\noutput(l)\n");
    Same("l = line(count: 1)\noutput(l)\n");
    Same("c = circle(count: 5) |> align_outward()\n"
        "m = c |> modify(position: vec(0, 5, 0), scale: -50, opacity: -30, rotation: vec(0, 0, 20))\n"
        "output(m)\n");
    Same("c = circle(count: 5)\nc = c |> set_weight(index / 4)\nm = c |> modify(position: vec(10, 0, 0), scale: 100, opacity: 50)\noutput(m)\n");
    // (Source is gone: Layer + Choose, tests/dxg5/test_choose.cpp)
}

// P2 Task 1: Polar's places (ring r at radius + r * step, 12 o'clock first, clockwise)
TEST(group_polar_places)
{
    Graph g;
    CHECK(Read("p = polar(rings: 2, count: 4, radius: 10, step: 5)\noutput(p)\n", &g));
    const dxg::EvalResult r = Evaluate(g, Ctx(false));
    CHECK(r.elements.size() == 8);
    if (r.elements.size() == 8) {
        CHECK_NEAR(r.elements[0].pos[0], 0, 1e-9);
        CHECK_NEAR(r.elements[0].pos[1], -10, 1e-9);
        CHECK_NEAR(r.elements[5].pos[0], 15, 1e-9);  // ring 1, the second: 90 degrees
        CHECK_NEAR(r.elements[5].pos[1], 0, 1e-9);
    }
}

TEST(group_field_input)
{
    Graph g;
    CHECK(Read("c = circle(count: 36, radius: 100 + index * 5)\noutput(c)\n", &g));
    const auto r = Evaluate(g, Ctx(false));
    CHECK(r.elements.size() == 36 && r.warnings.empty());
    if (r.elements.size() == 36) {
        const double r0 = std::hypot(r.elements[0].pos[0], r.elements[0].pos[1]);
        const double r9 = std::hypot(r.elements[9].pos[0], r.elements[9].pos[1]);
        CHECK_NEAR(r0, 100, 1e-9);
        CHECK_NEAR(r9, 145, 1e-9);
    }
    // the attributes the groups keep can be read after them
    Graph h;
    CHECK(Read("g = grid(count_x: 3, count_y: 2)\n"
        "g = g |> set_position(vec(ix * 10, iy * 100, u))\n"
        "output(g)\n", &h));
    const auto s = Evaluate(h, Ctx(false));
    CHECK(s.elements.size() == 6);
    if (s.elements.size() == 6) {
        CHECK_NEAR(s.elements[5].pos[0], 20, 0);
        CHECK_NEAR(s.elements[5].pos[1], 100, 0);
        CHECK_NEAR(s.elements[5].pos[2], 1, 0);
    }
}

TEST(grid_counts_round_per_axis)
{
    Graph g;
    CHECK(Read("counts = combine_xyz(2.6, 2.4, 1)\na = grid(counts.x, counts.y)\noutput(a)\n", &g));
    const Node* a = g.FindKey("a");
    if (!a) return;
    for (const char* axis : {"count_x", "count_y"}) {
        const InputSlot* count = a->In(axis);
        CHECK(count && count->value.type == Type::Int && count->link.from && !HasAdapter(*count));
    }
    for (bool byDefinition : {false, true}) {
        const auto result = Evaluate(g, Ctx(byDefinition));
        CHECK(result.warnings.empty() && result.elements.size() == 6);
    }
}

// ---- Orbit (Rack design 3): a Set group that turns the positions about the parent's origin ----
namespace {

struct Elems {
    std::vector<Vec3> pos;
    std::vector<bool> plainBasis;  // the element's own rotation is none (identity basis)
};

Elems Run(const std::string& code)
{
    Elems e;
    Graph g;
    if (!Read(code, &g)) {
        CHECK(false);
        return e;
    }
    const auto r = Evaluate(g, Ctx(false));
    for (const auto& w : r.warnings) std::printf("  warning: %s\n", w.c_str());
    CHECK(r.warnings.empty());
    for (const auto& x : r.elements) {
        e.pos.push_back({x.pos[0], x.pos[1], x.pos[2]});
        bool id = true;
        for (int i = 0; i < 9; i++) id &= std::fabs(x.basis[i] - ((i % 4 == 0) ? 1.0 : 0.0)) <= 1e-9;
        e.plainBasis.push_back(id);
    }
    return e;
}

bool Near(Vec3 a, Vec3 b) { return std::fabs(a.x - b.x) <= 1e-6 && std::fabs(a.y - b.y) <= 1e-6 && std::fabs(a.z - b.z) <= 1e-6; }

// each element of `with` is `without` turned by r about the center of its run of `run` elements
bool TurnedInRuns(const Elems& with, const Elems& without, size_t run, const Rot& r)
{
    if (with.pos.size() != without.pos.size() || with.pos.empty() || with.pos.size() % run) return false;
    bool ok = true;
    for (size_t s = 0; s < with.pos.size(); s += run) {
        Vec3 c{0, 0, 0};
        for (size_t k = s; k < s + run; k++) c = c + without.pos[k] * (1.0 / run);
        for (size_t k = s; k < s + run; k++) {
            const Vec3 want = c + r * (without.pos[k] - c);
            if (!Near(with.pos[k], want)) {
                std::printf("  element %zu: %.6g %.6g %.6g, want %.6g %.6g %.6g\n", k, with.pos[k].x, with.pos[k].y,
                            with.pos[k].z, want.x, want.y, want.z);
                ok = false;
            }
            ok &= with.plainBasis[k];
        }
    }
    return ok;
}

}  // namespace

TEST(orbit_moves_positions_only)
{
    const Elems a = Run("g = grid(count_x: 3, count_y: 1, spacing_x: 100, spacing_y: 100) |> orbit(rotation: vec(0, 0, 90))\noutput(g)\n");
    const Elems b = Run("g = grid(count_x: 3, count_y: 1, spacing_x: 100, spacing_y: 100)\noutput(g)\n");
    CHECK(a.pos.size() == 3);
    CHECK(TurnedInRuns(a, b, 3, RotXYZ(0, 0, 90)));
    // all three axes: rot(x, y, z), After Effects' order
    const Elems c = Run("g = grid(3, 2) |> repeat(2, step: affine(position: vec(0, 0, 100))) |> set_position(position - vec(0, 0, 50)) |> flatten() |> orbit(rotation: vec(20, 35, 50))\noutput(g)\n");
    const Elems d = Run("g = grid(3, 2) |> repeat(2, step: affine(position: vec(0, 0, 100))) |> set_position(position - vec(0, 0, 50)) |> flatten()\noutput(g)\n");
    CHECK(TurnedInRuns(c, d, 12, RotXYZ(20, 35, 50)));
}

TEST(orbit_turns_each_ring)
{
    const Elems a = Run("g = circle(count: 4) |> orbit(rotation: vec(0, 0, 30)) |> grid(count_x: 2, count_y: 1)\noutput(g)\n");
    const Elems b = Run("g = circle(count: 4) |> grid(count_x: 2, count_y: 1)\noutput(g)\n");
    CHECK(a.pos.size() == 8);
    CHECK(TurnedInRuns(a, b, 4, RotXYZ(0, 0, 30)));
}

TEST(orbit_after_user_group_placement)
{
    const std::string group = "group ring2(geometry: geometry) {\n  p = points(4, geometry: geometry)\n"
                              "  q = p |> set_position(vec(100 * index, 0, 0))\n  return q\n}\n";
    const Elems a = Run(group + "g = ring2() |> orbit(rotation: vec(0, 0, 30))\noutput(g)\n");
    const Elems b = Run(group + "g = ring2()\noutput(g)\n");
    CHECK(a.pos.size() == 4);
    // about the parent's origin (not the center): the run's center is not used here
    bool ok = a.pos.size() == b.pos.size();
    for (size_t k = 0; ok && k < a.pos.size(); k++) ok = Near(a.pos[k], RotXYZ(0, 0, 30) * b.pos[k]) && a.plainBasis[k];
    CHECK(ok);
}

TEST(orbit_selection)
{
    const Elems a = Run("g = grid(count_x: 3, count_y: 1) |> orbit(rotation: vec(0, 0, 90), selection: index == 0)\noutput(g)\n");
    const Elems b = Run("g = grid(count_x: 3, count_y: 1)\noutput(g)\n");
    CHECK(a.pos.size() == 3 && b.pos.size() == 3);
    if (a.pos.size() != 3 || b.pos.size() != 3) return;
    CHECK(Near(a.pos[0], RotXYZ(0, 0, 90) * b.pos[0]));
    CHECK(Near(a.pos[1], b.pos[1]) && Near(a.pos[2], b.pos[2]));
}

TEST(level_refused_on_placement_group)
{
    Graph g;
    std::vector<Diag> errs, notes;
    CHECK(!CodeToGraph("a = points(2)\ng = grid(geometry: a, level: a)\noutput(g)\n", Graph(), &g, &errs, &notes));
    CHECK(!errs.empty() && errs[0].msg.find("level:") != std::string::npos);
    // a depth-0 group takes it
    CHECK(Read("g = circle(count: 4) |> grid(count_x: 2, count_y: 1) |> orbit(rotation: vec(0, 0, 90), level: g_circle)\noutput(g)\n", &g));
}

TEST(orbit_code_round_trip)
{
    for (const char* code : {"g = grid(count_x: 3, count_y: 1) |> orbit(rotation: vec(0, 0, 90))\noutput(g)\n",
                             "g = circle(count: 4) |> grid(count_x: 2, count_y: 1) |> orbit(rotation: vec(0, 0, 30), level: g_circle)\noutput(g)\n"}) {
        Graph g;
        CHECK(Read(code, &g));
        const std::string printed = GraphToCode(g);
        CHECK(printed == code);
        if (printed != code) std::printf("  printed:\n%s", printed.c_str());
        Graph back;
        CHECK(Read(printed, &back));
        std::string why;
        CHECK(SameGraph(g, back, &why));
    }
}

TEST(transform_refused)
{
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("g = points(1)\nh = g |> transform()\noutput(h)\n",
                       Graph{}, &g, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("transform()") != std::string::npos);
    CHECK(!CodeToGraph("h = transform()\noutput(h)\n", Graph{}, &g, &errors, &notes));
}

TEST(line_offset)
{
    const std::string code = "g = line(count: 3, offset: vec(0, 0, 50))\noutput(g)\n";
    Graph g;
    const bool read = Read(code, &g);
    CHECK(read);
    if (!read) return;
    Same(code);
    const auto scene = Evaluate(g, Ctx(false));
    CHECK(scene.elements.size() == 3);
    if (scene.elements.size() != 3) return;
    for (size_t i = 0; i < 3; ++i) {
        CHECK_NEAR(scene.elements[i].pos[0], 0, 1e-9);
        CHECK_NEAR(scene.elements[i].pos[1], 0, 1e-9);
        CHECK_NEAR(scene.elements[i].pos[2], (static_cast<double>(i) - 1) * 50, 1e-9);
    }
}

TEST(line_depth_grid)
{
    const std::string cases[] = {
        "g = line(count: 3, offset: vec(0, 0, 50)) |> grid(2, 2)\noutput(g)\n",
        "g = grid(2, 2) |> line(count: 3, offset: vec(0, 0, 50))\noutput(g)\n",
    };
    for (int order = 0; order < 2; ++order) {
        Graph g;
        const bool read = Read(cases[order], &g);
        CHECK(read);
        if (!read) continue;
        const auto scene = Evaluate(g, Ctx(false));
        CHECK(scene.elements.size() == 12);
        if (scene.elements.size() != 12) continue;
        for (int i = 0; i < 12; ++i) {
            const int xy = order == 0 ? i / 3 : i % 4;
            const int z = order == 0 ? i % 3 : i / 4;
            CHECK_NEAR(scene.elements[i].pos[0], xy % 2 * 100 - 50, 1e-9);
            CHECK_NEAR(scene.elements[i].pos[1], xy / 2 * 100 - 50, 1e-9);
            CHECK_NEAR(scene.elements[i].pos[2], (z - 1) * 50, 1e-9);
        }
    }
}

TEST(circle_sweep_symmetric)
{
    const std::string code = "g = circle(count: 3, radius: 100, sweep: 180)\noutput(g)\n";
    Graph g;
    const bool read = Read(code, &g);
    CHECK(read);
    if (!read) return;
    Same(code);
    const auto scene = Evaluate(g, Ctx(false));
    CHECK(scene.elements.size() == 3);
    if (scene.elements.size() != 3) return;
    for (int i = 0; i < 3; ++i) {
        CHECK_NEAR(scene.elements[i].pos[0], (i - 1) * 100, 1e-9);
        CHECK_NEAR(scene.elements[i].pos[1], i == 1 ? -100 : 0, 1e-9);
        CHECK_NEAR(scene.elements[i].basis[0], 1, 1e-9);
        CHECK_NEAR(scene.elements[i].basis[4], 1, 1e-9);
    }
}

TEST(circle_closed_starts_up)
{
    Graph g;
    const bool read = Read("g = circle(count: 3, radius: 100)\noutput(g)\n", &g);
    CHECK(read);
    if (!read) return;
    for (bool byDefinition : {false, true}) {
        const auto scene = Evaluate(g, Ctx(byDefinition));
        CHECK(scene.warnings.empty());
        CHECK(scene.elements.size() == 3);
        if (scene.elements.size() != 3) continue;
        CHECK_NEAR(scene.elements[0].pos[0], 0, 1e-9);
        CHECK_NEAR(scene.elements[0].pos[1], -100, 1e-9);
        CHECK(scene.elements[1].pos[0] > 0);
    }
}

TEST(align_outward_after_orbit)
{
    Graph g;
    const bool read = Read(
        "g = circle(count: 4, radius: 100) |> orbit(rotation: vec(0, 0, 45)) |> align_outward()\noutput(g)\n", &g);
    CHECK(read);
    if (!read) return;
    const auto scene = Evaluate(g, Ctx(false));
    CHECK(scene.warnings.empty() && scene.elements.size() == 4);
    for (const auto& e : scene.elements) {
        CHECK_NEAR(std::abs(e.pos[0]), std::sqrt(0.5) * 100, 1e-9);
        CHECK_NEAR(-e.basis[1], e.pos[0] / 100, 1e-9);
        CHECK_NEAR(-e.basis[4], e.pos[1] / 100, 1e-9);
        CHECK_NEAR(-e.basis[7], 0, 1e-9);
    }

    const bool selected = Read(
        "g = points(3) |> set_position(vec(index == 1 ? 100 : 0, 0, index == 2 ? 100 : 0)) "
        "|> set_rotation(rot(0, 0, 30)) |> align_outward(selection: index != 1)\noutput(g)\n", &g);
    CHECK(selected);
    if (!selected) return;
    const auto rows = Evaluate(g, Ctx(false));
    CHECK(rows.warnings.empty() && rows.elements.size() == 3);
    if (rows.elements.size() != 3) return;
    CHECK_NEAR(-rows.elements[0].basis[1], 0.5, 1e-9);  // origin
    CHECK_NEAR(-rows.elements[1].basis[1], 0.5, 1e-9);  // selection off
    CHECK_NEAR(-rows.elements[2].basis[7], 1, 1e-9);
}

TEST(circle_start_angle_refused)
{
    for (const char* arg : {"start_angle: 10", "align: 1"}) {
        Graph g;
        std::vector<Diag> errors, notes;
        CHECK(!CodeToGraph(std::string("c = circle(count: 3, ") + arg + ")\noutput(c)\n",
                           Graph{}, &g, &errors, &notes));
        CHECK(!errors.empty() && errors.front().msg.find("no input") != std::string::npos);
    }
}
