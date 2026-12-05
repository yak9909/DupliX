// design v5 20.4: the level an operation works on, space: world, world.*, parent.* and named attributes outward.
#include "dxg5/eval_internal.h"
#include "dxg5/lang.h"
#include "dxg5/tree.h"
#include "test.h"

#include <chrono>
#include <cmath>
#include <set>

using namespace dx5;

namespace {

// h: a circle of 6 (radius 20) in each point of a 2 x 1 grid (spacing 100)
const char* kScene = "c = circle(count: 6, radius: 20)\n"
        "h = grid(geometry: c, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n";

Graph Scene(const std::string& rest)
{
    Graph g;
    std::vector<Diag> errors, notes;
    const bool ok = CodeToGraph(std::string(kScene) + rest, Graph{}, &g, &errors, &notes);
    CHECK(ok);
    for (const auto& e : errors) std::printf("  line %d: %s\n", e.pos.line, e.msg.c_str());
    return g;
}

void On(Graph& g, const std::string& key, const std::string& level, int space = 0)
{
    Node* n = g.FindKey(key);
    CHECK(n != nullptr);
    if (!n) return;
    n->level = level;
    n->space = space;
}

bool HasWarning(const dxg::EvalResult& r, const std::string& part)
{
    for (const auto& w : r.warnings)
        if (w.find(part) != std::string::npos) return true;
    return false;
}

void CheckSame(const dxg::EvalResult& a, const dxg::EvalResult& b)
{
    CHECK(a.elements.size() == b.elements.size());
    if (a.elements.size() != b.elements.size()) return;
    for (size_t k = 0; k < a.elements.size(); ++k) {
        CHECK(a.elements[k].id == b.elements[k].id);
        for (int i = 0; i < 3; ++i) CHECK_NEAR(a.elements[k].pos[i], b.elements[k].pos[i], 1e-9);
        for (int i = 0; i < 9; ++i) CHECK_NEAR(a.elements[k].basis[i], b.elements[k].basis[i], 1e-9);
    }
}

// the leaves of a node's geometry, flattened (named attributes: the nearest entry's)
Geometry Leaves(const Graph& g, const std::string& key)
{
    dxg::EvalResult result;
    const EvalContext ctx;
    Evaluator ev(g, ctx, result);
    const Node* n = g.FindKey(key);
    if (!n) return Geometry{};
    return FlattenLeaves(*ev.Geo(n->id, 0), 1000, nullptr);
}

Vec3 ElementPos(const dxg::Element& e) { return {e.pos[0], e.pos[1], e.pos[2]}; }

// every node of `type` numbers with this setting / level
void Numbered(Graph& g, const std::string& type, int setting, const std::string& level = "")
{
    for (Node& n : g.nodes)
        if (n.type == type) n.setting = setting, n.level = level;
}

int64_t IntAt(const Geometry& g, const std::string& name, size_t k)
{
    auto it = g.attrs.find(name);
    CHECK(it != g.attrs.end() && k < g.count);
    return it != g.attrs.end() && k < g.count ? AsInt(it->second.Get(k)) : -1;
}

// index and count stored on the leaves of the scene, numbered with setting / level
Geometry LeafNumbers(int setting, const std::string& level = "")
{
    Graph g = Scene("a = h |> store(\"n\", index)\ns = a |> store(\"c\", count)\noutput(s)\n");
    On(g, "a", "leaves");
    On(g, "s", "leaves");
    Numbered(g, "index", setting, level);
    Numbered(g, "count", setting, level);
    CHECK(Evaluate(g, {}).warnings.empty());
    return Leaves(g, "s");
}

}  // namespace

TEST(index_default_flat)
{
    const Geometry g = LeafNumbers(0);
    CHECK(g.count == 12);
    CHECK(IntAt(g, "n", 7) == 7 && IntAt(g, "c", 7) == 12);
}

TEST(index_within_parent)
{
    const Geometry g = LeafNumbers(1);
    CHECK(IntAt(g, "n", 7) == 1 && IntAt(g, "c", 7) == 6);
    CHECK(IntAt(g, "n", 5) == 5 && IntAt(g, "n", 6) == 0);
}

TEST(index_level_ref)
{
    const Geometry g = LeafNumbers(2, "h");
    CHECK(IntAt(g, "n", 7) == 1 && IntAt(g, "c", 7) == 2);
    const Geometry missing = LeafNumbers(2, "nosuch");
    CHECK(IntAt(missing, "n", 7) == 0 && IntAt(missing, "c", 7) == 1);
}

TEST(index_levels_range)
{
    const Geometry g = LeafNumbers(3, "h..c");
    CHECK(IntAt(g, "n", 7) == 7 && IntAt(g, "c", 7) == 12);
    const Geometry inner = LeafNumbers(3, "c..c");
    CHECK(IntAt(inner, "n", 7) == 1 && IntAt(inner, "c", 7) == 6);
}

TEST(rank_by_value)
{
    Graph g = Scene("a = h |> store(\"x\", world.position.x)\ns = a |> store(\"r\", rank(world.position.x))\noutput(s)\n");
    On(g, "a", "leaves");
    On(g, "s", "leaves");
    CHECK(Evaluate(g, {}).warnings.empty());
    const Geometry leaves = Leaves(g, "s");
    CHECK(leaves.count == 12);
    if (leaves.count != 12) return;
    auto x = [&](size_t k) { return AsFloat(leaves.attrs.at("x").Get(k)); };
    std::set<int64_t> ranks;
    for (size_t a = 0; a < 12; ++a) {
        ranks.insert(IntAt(leaves, "r", a));
        for (size_t b = a + 1; b < 12; ++b) {
            const bool before = x(a) <= x(b);  // ties keep flatten order
            CHECK((IntAt(leaves, "r", a) < IntAt(leaves, "r", b)) == before);
        }
    }
    CHECK(ranks.size() == 12 && *ranks.begin() == 0 && *ranks.rbegin() == 11);
}

TEST(one_level_numbering_same)
{
    const std::pair<int, const char*> settings[] = {{0, ""}, {1, ""}, {2, "g"}, {3, "g..g"}};
    for (const auto& [setting, level] : settings) {
        Graph g;
        std::vector<Diag> errors, notes;
        CHECK(CodeToGraph("g = grid(count_x: 3, count_y: 2)\na = g |> store(\"n\", index)\ns = a |> store(\"c\", count)\noutput(s)\n", Graph{}, &g,
                          &errors, &notes));
        Numbered(g, "index", setting, level);
        Numbered(g, "count", setting, level);
        CHECK(Evaluate(g, {}).warnings.empty());
        const Geometry leaves = Leaves(g, "s");
        CHECK(leaves.count == 6);
        for (size_t k = 0; k < leaves.count; ++k) CHECK(IntAt(leaves, "n", k) == (int64_t)k && IntAt(leaves, "c", k) == 6);
    }
}

TEST(accumulate_within_parent)
{
    Graph g = Scene("s = h |> store(\"a\", accumulate(1))\noutput(s)\n");
    On(g, "s", "leaves");
    Numbered(g, "accumulate", 1);
    const Geometry leaves = Leaves(g, "s");
    CHECK(IntAt(leaves, "a", 5) == 6 && IntAt(leaves, "a", 6) == 1 && IntAt(leaves, "a", 11) == 6);
}

TEST(set_rotation_outer_default)
{
    const auto base = Evaluate(Scene("output(h)\n"), {});
    const auto circle = Evaluate(Scene("output(c)\n"), {});
    const auto r = Evaluate(Scene("a = h |> set_rotation(rot(0, 0, 90))\noutput(a)\n"), {});
    CHECK(r.warnings.empty() && r.elements.size() == 12 && base.elements.size() == 12 && circle.elements.size() == 6);
    if (r.elements.size() != 12 || base.elements.size() != 12 || circle.elements.size() != 6) return;
    const Vec3 c0 = ElementPos(circle.elements[0]);
    const Vec3 grid0 = ElementPos(base.elements[0]) - c0;
    const Vec3 want = grid0 + RotXYZ(0, 0, 90) * c0;
    CHECK_NEAR(r.elements[0].pos[0], want.x, 1e-9);
    CHECK_NEAR(r.elements[0].pos[1], want.y, 1e-9);
    CHECK_NEAR(r.elements[0].pos[2], want.z, 1e-9);
}

TEST(set_rotation_leaves)
{
    const auto base = Evaluate(Scene("output(h)\n"), {});
    Graph g = Scene("a = h |> set_rotation(rot(0, 0, 90))\noutput(a)\n");
    On(g, "a", "leaves");
    const auto r = Evaluate(g, {});
    CHECK(r.warnings.empty() && r.elements.size() == 12);
    if (r.elements.size() != 12 || base.elements.size() != 12) return;
    for (size_t k = 0; k < 12; ++k) {
        CHECK(r.elements[k].id == base.elements[k].id);
        for (int i = 0; i < 3; ++i) CHECK_NEAR(r.elements[k].pos[i], base.elements[k].pos[i], 1e-9);
    }
    const Rot want = RotXYZ(0, 0, 90);
    for (int i = 0; i < 9; ++i) CHECK_NEAR(r.elements[0].basis[i], want.m[i], 1e-9);
}

TEST(level_by_ref)
{
    const std::string code = "a = h |> set_rotation(rot(0, 0, 90))\noutput(a)\n";
    const auto outer = Evaluate(Scene(code), {});
    Graph leavesGraph = Scene(code);
    On(leavesGraph, "a", "leaves");
    const auto leaves = Evaluate(leavesGraph, {});

    Graph byGrid = Scene(code);
    On(byGrid, "a", "h");
    const auto grid = Evaluate(byGrid, {});
    CHECK(grid.warnings.empty());
    CheckSame(grid, outer);

    Graph byCircle = Scene(code);
    On(byCircle, "a", "c");
    const auto circle = Evaluate(byCircle, {});
    CHECK(circle.warnings.empty());
    CheckSame(circle, leaves);
}

TEST(level_missing_target_warns)
{
    const auto base = Evaluate(Scene("output(h)\n"), {});
    Graph g = Scene("a = h |> set_rotation(rot(0, 0, 90))\noutput(a)\n");
    On(g, "a", "nosuch");
    const auto r = Evaluate(g, {});
    CHECK(HasWarning(r, "a: On: target not found"));
    CheckSame(r, base);
}

TEST(parent_attr_reads_outer)
{
    Graph g = Scene("o = h |> store(\"ix\", index)\ns = o |> store(\"px\", parent.ix)\noutput(s)\n");
    On(g, "s", "leaves");
    const Geometry leaves = Leaves(g, "s");
    CHECK(leaves.count == 12);
    auto px = leaves.attrs.find("px");
    CHECK(px != leaves.attrs.end());
    if (px == leaves.attrs.end() || leaves.count != 12) return;
    CHECK_NEAR(AsFloat(px->second.Get(7)), 1, 1e-12);
    CHECK_NEAR(AsFloat(px->second.Get(0)), 0, 1e-12);
    CHECK(Evaluate(g, {}).warnings.empty());
}

TEST(parent_at_outermost_warns)
{
    const auto r = Evaluate(Scene("s = h |> store(\"px\", parent.ix)\noutput(s)\n"), {});
    CHECK(HasWarning(r, "no parent at the outermost level"));
}

TEST(world_position_read)
{
    const auto base = Evaluate(Scene("output(h)\n"), {});
    Graph g = Scene("s = h |> store(\"wp\", world.position)\noutput(s)\n");
    On(g, "s", "leaves");
    const Geometry leaves = Leaves(g, "s");
    auto wp = leaves.attrs.find("wp");
    CHECK(wp != leaves.attrs.end() && leaves.count == 12 && base.elements.size() == 12);
    if (wp == leaves.attrs.end() || leaves.count != 12 || base.elements.size() != 12) return;
    for (size_t k = 0; k < 12; ++k) {
        const Vec3 p = wp->second.Get(k).v;
        CHECK_NEAR(p.x, base.elements[k].pos[0], 1e-9);
        CHECK_NEAR(p.y, base.elements[k].pos[1], 1e-9);
        CHECK_NEAR(p.z, base.elements[k].pos[2], 1e-9);
    }
}

TEST(space_world_set)
{
    Graph g = Scene("s = h |> set_position(vec(0, 0, 0))\noutput(s)\n");
    On(g, "s", "leaves", 1);
    const auto r = Evaluate(g, {});
    CHECK(r.warnings.empty() && r.elements.size() == 12);
    for (const auto& e : r.elements)
        for (int i = 0; i < 3; ++i) CHECK_NEAR(e.pos[i], 0, 1e-9);
}

TEST(leaves_random_differs_per_path)
{
    Graph g = Scene("s = h |> store(\"r\", random())\noutput(s)\n");
    On(g, "s", "leaves");
    const Geometry leaves = Leaves(g, "s");
    auto r = leaves.attrs.find("r");
    CHECK(r != leaves.attrs.end() && leaves.count == 12);
    if (r == leaves.attrs.end()) return;
    std::set<double> values;
    for (size_t k = 0; k < leaves.count; ++k) values.insert(AsFloat(r->second.Get(k)));
    CHECK(values.size() == 12);
}

TEST(level_outward_not_written_back)
{
    // the leaves read ix from the grid; a later store on the grid wins over that read
    Graph g = Scene("o = h |> store(\"ix\", index)\ns = o |> set_opacity(attr(\"ix\") * 0.5)\n"
                    "t = s |> store(\"ix\", 5)\noutput(t)\n");
    On(g, "s", "leaves");
    const Geometry leaves = Leaves(g, "t");
    auto ix = leaves.attrs.find("ix");
    CHECK(ix != leaves.attrs.end() && leaves.count == 12);
    if (ix == leaves.attrs.end() || leaves.count != 12) return;
    for (size_t k = 0; k < 12; ++k) CHECK_NEAR(AsFloat(ix->second.Get(k)), 5, 1e-12);
    const auto r = Evaluate(g, {});
    CHECK(r.elements.size() == 12);
    if (r.elements.size() == 12) CHECK_NEAR(r.elements[7].opacity, 0.5, 1e-12);
}

TEST(level_delete_leaves_keeps_empty_level)
{
    Graph g = Scene("d = h |> delete(selection: position.x > -1000)\noutput(d)\n");
    On(g, "d", "leaves");
    const auto r = Evaluate(g, {});
    CHECK(r.elements.empty());
}

TEST(level_group_call_key)
{
    // a group whose body makes one level is named by the call's key
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph("group two(geometry: geometry) {\n  a = points(2, geometry: geometry)\n  b = points(3, geometry: a)\n  return b\n}\n"
                      "x = points(1)\ny = x |> two()\ns = y |> set_opacity(0.5)\noutput(s)\n",
                      Graph{}, &g, &errors, &notes));
    dxg::EvalResult result;
    const EvalContext ctx;
    Evaluator ev(g, ctx, result);
    const GeoPtr y = ev.Geo(g.FindKey("y")->id, 0);
    std::string why;
    CHECK(ResolveLevel(*y, "x", &why));
    CHECK(!ResolveLevel(*y, "y", &why));  // two levels: name one of them
    CHECK(why.find("more than one level") != std::string::npos);
    CHECK(ResolveLevel(*y, "y/a", &why));
    On(g, "s", "y/a");
    const auto r = Evaluate(g, {});
    CHECK(r.warnings.empty() && r.elements.size() == 6);
    for (const auto& e : r.elements) CHECK_NEAR(e.opacity, 0.5, 1e-12);
}

namespace {

dxg::EvalResult EvalCode(const std::string& code, Graph* out = nullptr)
{
    Graph g;
    std::vector<Diag> errors, notes;
    const bool ok = CodeToGraph(code, Graph{}, &g, &errors, &notes);
    CHECK(ok);
    for (const auto& e : errors) std::printf("  line %d: %s\n", e.pos.line, e.msg.c_str());
    if (out) *out = g;
    return Evaluate(g, {});
}

void CheckSources(const dxg::EvalResult& r, size_t n, int source)
{
    CHECK(r.warnings.empty() && r.elements.size() == n);
    for (const auto& e : r.elements) CHECK(e.source == source);
}

}  // namespace

TEST(later_source_wins_outer)
{
    // the circle's own source is set first; the grid's, set later, wins (v5 20.3.2)
    CheckSources(EvalCode("c = circle(count: 3, radius: 10)\n"
        "c2 = c |> set_source(2)\n"
        "h = grid(geometry: c2, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n"
        "s = h |> set_source(3)\n"
        "output(s)\n"),
                 6, 3);
}

TEST(later_source_wins_leaves)
{
    Graph g = Scene("a = h |> set_source(3)\nb = a |> set_source(4)\noutput(b)\n");
    On(g, "b", "leaves");
    CheckSources(Evaluate(g, {}), 12, 4);
    Graph back = Scene("a = h |> set_source(4)\nb = a |> set_source(3)\noutput(b)\n");
    On(back, "a", "leaves");
    CheckSources(Evaluate(back, {}), 12, 3);  // the outer one, set later, wins over the leaves'
}

TEST(place_template_wins)
{
    CheckSources(EvalCode("x0 = points(2)\nx = x0 |> set_source(4)\nt0 = points(3)\nt = t0 |> set_source(3)\n"
                          "p = place(geometry: x, template: t)\noutput(p)\n"),
                 6, 3);
}

TEST(unset_source_is_own_layer)
{
    CheckSources(EvalCode("g = grid(count_x: 3, count_y: 2)\noutput(g)\n"), 6, -1);
    CheckSources(Evaluate(Scene("output(h)\n"), {}), 12, -1);
    // a field reads an unset source as -1
    Graph g = Scene("s = h |> set_opacity(source + 2)\noutput(s)\n");
    const auto r = Evaluate(g, {});
    CHECK(r.elements.size() == 12);
    for (const auto& e : r.elements) CHECK_NEAR(e.opacity, 1, 1e-12);
}

TEST(later_weight_wins)
{
    Graph g = Scene("a = h |> set_weight(0.25)\noutput(a)\n");
    On(g, "a", "leaves");
    const auto r = Evaluate(g, {});
    CHECK(r.elements.size() == 12);
    for (size_t k = 0; k < r.elements.size(); ++k) {
        CHECK_NEAR(r.elements[k].weight, 0.25, 1e-12);
        CHECK(r.elements[k].index == k);
    }
}

// ---- final review fixes (C1, I1, I2, I5, M1) ----

TEST(level_leaves_big_tree_fast)
{
    // a level: leaves op on a tree past the cap (100000 x 1000 leaves): only the viewed rows are walked (C1, I1)
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph("i = points(1000)\nh = points(100000, geometry: i)\ns = h |> set_opacity(0.5, level: leaves)\noutput(s)\n",
                      Graph{}, &g, &errors, &notes));
    const auto t0 = std::chrono::steady_clock::now();
    const auto r = Evaluate(g, {});
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  level: leaves on 100000 x 1000: %.2f s\n", sec);
    CHECK(sec < 2.0);
    CHECK(r.elements.size() == 100000);
    if (!r.elements.empty()) CHECK_NEAR(r.elements.back().opacity, 0.5, 1e-12);
}

TEST(level_after_merge_and_flatten)
{
    // the placement that made each entry survives merge (per entry) and flatten (I2, v5 20.4.1)
    auto r = EvalCode("c = circle(count: 3, radius: 10)\n"
        "p = points(2)\n"
        "m = merge(c, p)\n"
        "h = grid(geometry: m, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n"
        "s = h |> set_opacity(0.5, level: c)\n"
        "output(s)\n");
    CHECK(r.warnings.empty() && r.elements.size() == 10);
    for (size_t k = 0; k < r.elements.size(); ++k) CHECK_NEAR(r.elements[k].opacity, k % 5 < 3 ? 0.5 : 1.0, 1e-12);
    r = EvalCode("c = circle(count: 3, radius: 10)\n"
        "h = grid(geometry: c, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n"
        "f = h |> flatten()\n"
        "s = f |> set_opacity(0.5, level: c)\n"
        "output(s)\n");
    CHECK(r.warnings.empty() && r.elements.size() == 6);
    for (const auto& e : r.elements) CHECK_NEAR(e.opacity, 0.5, 1e-12);
}

TEST(levels_numbering_ragged_unique)
{
    // index and count of levels: K1..K2 count the same units; a path without K1 counts from the root (I5)
    for (const char* level : {", level: leaves", ""}) {
        Graph g;
        const auto r = EvalCode(std::string("c = circle(count: 3, radius: 10)\n"
        "g = grid(geometry: c, count_x: 2, count_y: 1)\n"
        "p = points(2)\n"
        "m = merge(g, p)\n"
        "a = m |> store(\"n\", index(levels: g..leaves)") + level +
                                    ")\ns = a |> store(\"k\", count(levels: g..leaves)" + level + ")\noutput(s)\n",
                                &g);
        CHECK(r.warnings.empty());
        dxg::EvalResult res;
        const EvalContext ctx;
        Evaluator ev(g, ctx, res);
        const Geometry& top = *ev.Geo(g.FindKey("s")->id, 0);
        const Geometry rows = *level ? FlattenLeaves(top, 1000, nullptr) : top;
        std::set<int64_t> seen;
        for (size_t k = 0; k < rows.count; ++k) {
            const int64_t n = IntAt(rows, "n", k), c = IntAt(rows, "k", k);
            CHECK(c == 8 && n >= 0 && n < c);
            seen.insert(n);
        }
        CHECK(seen.size() == rows.count);
    }
}

TEST(level_store_same_value_written)
{
    // the leaves store ix (equal to the grid's); a later store on the grid does not reach them (M1)
    const auto r = EvalCode("c = circle(count: 6, radius: 20)\n"
        "h = grid(geometry: c, count_x: 2, count_y: 1, spacing_x: 100, spacing_y: 100)\n"
        "o = h |> store(\"ix\", index)\n"
        "a = o |> store(\"ix\", attr(\"ix\"), level: leaves)\n"
        "b = a |> store(\"ix\", 7)\n"
        "d = b |> set_opacity(attr(\"ix\") * 0.1, level: leaves)\n"
        "output(d)\n");
    CHECK(r.elements.size() == 12);
    if (r.elements.size() == 12) CHECK_NEAR(r.elements[7].opacity, 0.1, 1e-12);
}

// design v5 12: a depth-0 group's call takes level:, and the Set nodes in its body with no level of their own use it
TEST(depth0_group_call_level)
{
    auto run = [](const std::string& code) {
        Graph g;
        std::vector<Diag> errors, notes;
        CHECK(CodeToGraph(code, Graph{}, &g, &errors, &notes));
        for (const auto& e : errors) std::printf("  line %d: %s\n", e.pos.line, e.msg.c_str());
        const auto r = Evaluate(g, EvalContext{});
        CHECK(r.warnings.empty());
        std::vector<Vec3> p;
        for (const auto& e : r.elements) p.push_back(ElementPos(e));
        return p;
    };
    const std::string chain = "g = circle(count: 4) |> grid(count_x: 2, count_y: 1)";
    const auto base = run(chain + "\noutput(g)\n");
    const auto inner = run(chain + " |> orbit(rotation: vec(0, 0, 90), level: g_circle)\noutput(g)\n");
    const auto outer = run(chain + " |> orbit(rotation: vec(0, 0, 90))\noutput(g)\n");
    CHECK(base.size() == 8 && inner.size() == 8 && outer.size() == 8);
    if (base.size() != 8 || inner.size() != 8 || outer.size() != 8) return;
    const Rot r = RotXYZ(0, 0, 90);
    bool ringsTurned = true, gridTurned = true;
    for (size_t s = 0; s < 8; s += 4) {
        Vec3 c{0, 0, 0};
        for (size_t k = s; k < s + 4; k++) c = c + base[k] * 0.25;
        for (size_t k = s; k < s + 4; k++) {
            const Vec3 a = c + r * (base[k] - c), b = r * c + (base[k] - c);
            ringsTurned &= std::fabs(inner[k].x - a.x) < 1e-6 && std::fabs(inner[k].y - a.y) < 1e-6;
            gridTurned &= std::fabs(outer[k].x - b.x) < 1e-6 && std::fabs(outer[k].y - b.y) < 1e-6;
        }
    }
    CHECK(ringsTurned);  // level: g_circle: inside each ring
    CHECK(gridTurned);   // no level: the grid (the outermost level) turns, the rings move with it
}

TEST(level_merge_key)
{
    Graph g;
    std::vector<Diag> errors, notes;
    const bool read = CodeToGraph(
        "a = merge#a(points(1), points(1) |> circle(count: 3))\n"
        "b = a |> circle(count: 4, radius: 0)\n"
        "p = b |> set_position(vec(index(level: a) * 10, count(level: a), 0), level: a)\n"
        "output(p)\n", Graph{}, &g, &errors, &notes);
    CHECK(read);
    if (!read) return;
    const auto result = Evaluate(g, {});
    CHECK(result.warnings.empty());
    CHECK(result.elements.size() == 16);
    for (size_t k = 0; k < result.elements.size(); ++k) {
        CHECK_NEAR(result.elements[k].pos[0], static_cast<double>(k % 4) * 10, 1e-9);
        CHECK_NEAR(result.elements[k].pos[1], 4, 1e-9);
    }
}

TEST(level_set_key_refused)
{
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("p = points(2)\ns = p |> set_opacity(0.5)\n"
                       "r = s |> set_position(vec(0, 0, 0), level: s)\noutput(r)\n",
                       Graph{}, &g, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("not a level upstream") != std::string::npos);
}
