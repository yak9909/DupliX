// Plan E2 (speed): every element of these graphs, bit for bit, as the core gave them before the speed work (the slow
// ways keep those bits). The fast ways match them bit for bit, except a turned value's last bits (Task 7, see Close).
#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "dxg6/eval.h"
#include "dxg6/eval_internal.h"
#include "dxg6/graph.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint64_t Fnv(uint64_t h, const void* p, size_t n)
{
    const unsigned char* b = static_cast<const unsigned char*>(p);
    for (size_t k = 0; k < n; k++) h = (h ^ b[k]) * 1099511628211ull;
    return h;
}

// id, place, position, basis, scale, opacity, layer, weight and visible of every element
uint64_t HashOf(const dxg::EvalResult& r)
{
    uint64_t h = 1469598103934665603ull;
    const uint64_t n = r.elements.size();
    h = Fnv(h, &n, sizeof n);
    for (const dxg::Element& e : r.elements) {
        h = Fnv(h, &e.id, sizeof e.id);
        h = Fnv(h, &e.index, sizeof e.index);
        h = Fnv(h, e.pos, sizeof e.pos);
        h = Fnv(h, e.basis, sizeof e.basis);
        h = Fnv(h, e.scale, sizeof e.scale);
        h = Fnv(h, &e.opacity, sizeof e.opacity);
        h = Fnv(h, &e.source, sizeof e.source);
        h = Fnv(h, &e.weight, sizeof e.weight);
        const unsigned char v = e.visible;
        h = Fnv(h, &v, 1);
    }
    return h;
}

// Plan E2 Task 7 (the user, 12/11: a difference about the 16th digit is allowed, so Rotate may be faster): the fast
// ways keep rotations as matrices (Rot * Vec3, Rot * Rot) where the slow ways go through quaternions, so a rotated
// value may differ in its last bits. Everything else matches exactly: id, place, layer, visible and the count; a
// number within 1e-12 of the other, relative to it (or to 1 near zero).
double g_maxDiff = 0;  // the largest difference seen (reported in the ledger)
bool Close(const dxg::EvalResult& a, const dxg::EvalResult& b)
{
    if (a.elements.size() != b.elements.size()) return false;
    // a position is measured against the largest coordinate of the scene: a rotation about the origin of a far point
    // to near the origin keeps the far point's error
    double far = 1;
    for (const auto* r : {&a, &b})
        for (const dxg::Element& e : r->elements)
            for (double p : e.pos) far = std::max(far, std::abs(p));
    auto near = [](double x, double y, double scale = 1) {
        const double d = std::abs(x - y) / std::max({scale, std::abs(x), std::abs(y)});
        g_maxDiff = std::max(g_maxDiff, d);
        return d <= 1e-12;
    };
    for (size_t k = 0; k < a.elements.size(); k++) {
        const dxg::Element &x = a.elements[k], &y = b.elements[k];
        if (x.id != y.id || x.index != y.index || x.source != y.source || x.visible != y.visible) return false;
        for (int i = 0; i < 3; i++)
            if (!near(x.pos[i], y.pos[i], far) || !near(x.scale[i], y.scale[i])) return false;
        for (int i = 0; i < 9; i++)
            if (!near(x.basis[i], y.basis[i])) return false;
        if (!near(x.opacity, y.opacity) || !near(x.weight, y.weight)) return false;
    }
    return true;
}

dxg::EvalResult Slow(const Graph& g)
{
    g_slowPathsOnly = true;
    dxg::EvalResult r = Evaluate(g, TestCtx());
    g_slowPathsOnly = false;
    return r;
}

std::string SpeedGraph()
{
    std::string code = "grid(count_x: 100, count_y: 100)";
    const char* units[] = {"@{ @y = @y + sin(@index * 0.1) * 10 }", "rotate(rotation: vec(0, 0, @index % 360))",
                           "move(position: vec(1, 2, 0))", "fade(opacity: 90)"};
    for (int k = 0; k < 20; k++) code += std::string("\n  |> ") + units[k % 4];
    return code + ";";
}

}  // namespace

TEST(golden_speed_work_changes_nothing)
{
    // the hashes are the slow ways' (the bits before the speed work); the fast ways are Close to them, and match them
    // bit for bit where nothing turns (Task 7)
    struct Case {
        std::string code;
        uint64_t want;
        bool turns;
    };
    const Case cases[] = {
        {SpeedGraph(), 0x6bf924aafe527e10ull, true},
        {"grid(count_x: 7, count_y: 5) |> rotate(rotation: vec(10 + @index, 20, 30 * @u));", 0x49369e6c8cf7a74dull, true},
        {"grid(count_x: 7, count_y: 5) |> rotate(rotation: vec(10, @index * 7, 30), local: true);", 0xe910b85e9a649858ull, true},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> map(rotate(rotation: vec(0, 0, @index * 15)));", 0xd382dbc64b9c4d79ull, true},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 200, 100));", 0x545391a44e438105ull, false},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> map(scale(scale: vec(150, 80, 100), local: true));", 0x4800cc9eeae33f85ull, false},
        {"grid(count_x: 9, count_y: 9) |> @{ @x = @x + random(seed: 3) * 50; @opacity = random() ; @scale = vec(1, 2, 3) * random(seed: 5) };", 0xa1320e3d4fc30f8aull, false},
        {"merge(layer[0], layer[1], layer[2]) |> grid(count_x: 12, count_y: 1) |> pick(weighted_random(\"3 1 2\", seed: 7));", 0x9245f6bb69e7f25cull, false},
        {"grid(count_x: 4, count_y: 4) |> move(position: vec(@x * 0.5, sin(@y), 3)) |> fade(opacity: 50 + @index) |> orbit(rotation: vec(10, 20, 30)) |> align_outward();", 0xb816ef9c25315b99ull, true},
        {"points(3) |> iterate(count: 3, map(level: leaves, circle(count: 3, radius: 10 + @iteration * 5) |> rotate(rotation: vec(0, @index * 9, 0))));", 0x02848f47f9f65ab2ull, true},
    };
    for (const Case& c : cases) {
        const Graph g = Read(c.code);
        const dxg::EvalResult slow = Slow(g), fast = Evaluate(g, TestCtx());
        const uint64_t h = HashOf(slow);
        if (h != c.want) std::printf("  golden 0x%016" PRIx64 "ull: %s\n", h, c.code.substr(0, 60).c_str());
        CHECK(h == c.want);
        CHECK(Close(fast, slow));
        if (!c.turns) CHECK(HashOf(fast) == c.want);
    }
    std::printf("  largest difference of the fast ways: %.3g\n", g_maxDiff);
}

// Task 7: Close is not loose enough to let a real mistake through
TEST(golden_close_catches_mistakes)
{
    const char* base = "grid(count_x: 5, count_y: 4) |> @{ @rotation = rot(30, 0, @index) }";
    const Graph g = Read(std::string(base) + " |> rotate(rotation: vec(10, 20, @index * 7));");
    const dxg::EvalResult r = Evaluate(g, TestCtx());
    CHECK(Close(r, r));
    // the other order of two turns
    const Graph swapped = Read(std::string(base) + " |> @{ @rotation = @rotation * rot(10, 20, @index * 7);"
                               " @position = rot(10, 20, @index * 7) * @position };");
    CHECK(!Close(Evaluate(swapped, TestCtx()), r));
    dxg::EvalResult hidden = r;
    hidden.elements[3].visible = !hidden.elements[3].visible;
    CHECK(!Close(hidden, r));
    dxg::EvalResult nudged = r;
    nudged.elements[2].basis[4] += 1e-9;
    CHECK(!Close(nudged, r));
}

// plan E2 Task 4: the column-wise operations give the bits MathOp gives, for every type pairing they take
TEST(golden_fast_apply_equals_mathop)
{
    const char* code =
        "grid(count_x: 7, count_y: 3, spacing_x: 0.37, spacing_y: 1.3)"
        " |> @{ @a = @index - 9; @b = @index % 4; @f = @x * 3.1 - 1; @t = @index > 5; @v = vec(@x, -@y, @index) }"
        " |> @{ @x = @a + @b + @a * @b + @a - @b + min(@a, @b) + max(@a, 2) + @a / @b + @a % @b + @a % 0 + -@a % 3;"
        "       @y = @f + @a + @f * @b + @f / 0 + @f % 0.7 + @f % 0 + min(@f, @a) + max(@t, @f) + sin(@a) + cos(@f) + -@f;"
        "       @z = (@a < @b) + (@f <= 0) + (@t > 0) + (@a >= @f) + @t + @t * 3;"
        "       @position = @v * 2 + @v - vec(1, 2, 3) * @f + min(@v, 0.5) + max(@v, @v * -1) + @v % 0.3 + -@v + @v / @a;"
        "       @scale = vec((@v * @f).x, sep_y(@v), (@v / 0).z + 1) };";
    const Graph g = Read(code);
    const dxg::EvalResult fast = Evaluate(g, TestCtx());
    const dxg::EvalResult slow = Slow(g);
    CHECK(fast.elements.size() == 21 && slow.elements.size() == 21);
    CHECK(HashOf(fast) == HashOf(slow));
    CHECK(fast.warnings == slow.warnings);
    // the turns: Close (Task 7)
    const Graph turns = Read(
        "grid(count_x: 7, count_y: 3, spacing_x: 0.37, spacing_y: 1.3) |> @{ @a = @index - 9; @f = @x * 3.1 - 1 }"
        " |> @{ @scale = rot(@f, 10, @a) * vec(@x, -@y, @index); @rotation = rot(@a, @f, 30) * rot(@index, 0, 0) * rot(1, 2, 3) };");
    const dxg::EvalResult tf = Evaluate(turns, TestCtx()), ts = Slow(turns);
    CHECK(tf.elements.size() == 21);
    CHECK(Close(tf, ts));
    CHECK(tf.warnings == ts.warnings);
}

// plan E2 Task 5a: ?: on one condition (each pairing of branch types) and the writes of a block with a part selected
TEST(golden_fast_writes_equal_slow)
{
    const char* code =
        "grid(count_x: 6, count_y: 4, spacing_x: 0.71, spacing_y: 1.9)"
        " |> @{ @n = @index * 3; @f = @x * 1.7; @v = vec(@x, @y, @index); @t = @index % 3 == 0; @r = rot(@index, @x, 7) }"
        " |> set_attr(selection: @index % 3 != 1, @{"
        "      @x = (m1 > 0 ? @n : @n + 1) + (m1 < 0 ? @n : @f) + (true ? @f : @n);"
        "      @y = (false ? @v : @f).y + (true ? @v : 2).x + (true ? @t : false);"
        "      @scale = true ? @v * 0.5 : vec(1, 1, 1);"
        "      @opacity = true ? @f : 1;"
        "      @n2 = true ? @n : @n * 2; @t2 = true ? @t : false; @v2 = @v })"
        " |> @{ @z = @n2 + @t2 + @v2.z };";
    const Graph g = Read(code);
    const dxg::EvalResult fast = Evaluate(g, TestCtx());
    const dxg::EvalResult slow = Slow(g);
    CHECK(fast.elements.size() == 24);
    CHECK(HashOf(fast) == HashOf(slow));
    CHECK(fast.warnings == slow.warnings);
    // the turns: ?: of two rotations, a rotation written in part and read back (Close, Task 7)
    const Graph turns = Read(
        "grid(count_x: 6, count_y: 4, spacing_x: 0.71, spacing_y: 1.9) |> @{ @r = rot(@index, @x, 7) }"
        " |> set_attr(selection: @index % 3 != 1, @{"
        "      @rotation = (true ? @r : rot(1, 2, 3)) * (false ? @r : @rotation); @r2 = @r })"
        " |> @{ @z = (@r2 * vec(1, 0, 0)).y };");
    const dxg::EvalResult tf = Evaluate(turns, TestCtx()), ts = Slow(turns);
    CHECK(tf.elements.size() == 24);
    CHECK(Close(tf, ts));
    CHECK(tf.warnings == ts.warnings);
}

// plan E2 final review C1: Expression nodes wired into Set Attributes' Selection, while the block's call memo is active
// (their parsed formulas must not be freed and their addresses reused under another call's text)
TEST(golden_expr_nodes_in_selection_equal_slow)
{
    std::string code = "grid(count_x: 10, count_y: 10)";
    for (int k = 0; k < 12; k++) code += " |> @{ @x = @x + " + std::to_string(k + 1) + " }";
    Graph g = Read(code + ";");
    int k = 0;
    for (size_t i = 0; i < g.nodes.size(); i++) {
        if (g.nodes[i].type != "set_attr") continue;
        const uint32_t to = g.nodes[i].id;
        const uint32_t e = AddNode(g, "expr", 0, 0);
        g.Find(e)->text = "s" + std::to_string(k) + " = sin(@index * 0.7) + cos(@index * 0.7) > 0.3";
        g.Find(to)->In("selection")->link = {e, 0, 0};
        k++;
    }
    CHECK(k == 12);
    const dxg::EvalResult fast = Evaluate(g, TestCtx());
    g_slowPathsOnly = true;
    const dxg::EvalResult slow = Evaluate(g, TestCtx());
    g_slowPathsOnly = false;
    CHECK(fast.elements.size() == 100);
    CHECK(HashOf(fast) == HashOf(slow));
}

// plan E2 final review I1: ?: whose other branch widens per row (Int and Float mixed), and the warnings' order
TEST(golden_cond_types_and_warnings_equal_slow)
{
    for (const char* code : {"points(6) |> @{ @x = (true ? @index : 2 ** (3 - @index)) ** 40 };",
                             "points(6) |> @{ @x = (false ? @index : 2 ** (3 - @index)) * 1.5 };",
                             "points(3) |> @{ @x = (false ? @position.w : @position.q).x };"}) {
        const Graph g = Read(code);
        const dxg::EvalResult fast = Evaluate(g, TestCtx());
        g_slowPathsOnly = true;
        const dxg::EvalResult slow = Evaluate(g, TestCtx());
        g_slowPathsOnly = false;
        CHECK(HashOf(fast) == HashOf(slow));
        CHECK(fast.warnings == slow.warnings);
    }
}
