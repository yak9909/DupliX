// The debug window's core (docs/superpowers/plans/2026-12-17-debug-window.md): Inspect, the tree's text, the signatures.
#include <string>
#include <vector>

#include "dxg6/edit.h"
#include "dxg6/inspect.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

// the node of `type` (its nth) in `code`, inspected at `copy`
Inspection At(const std::string& code, const std::string& type, std::vector<int> copy = {}, int nth = 0)
{
    const Graph g = Read(code);
    Inspection r;
    InspectAt at;
    at.node = TypeId(g, type, nth);
    at.copy = std::move(copy);
    Inspect(g, TestCtx(), at, &r);
    return r;
}

size_t Count(const GeoIn& g) { return g.layerValue ? 1 : g.geo ? g.geo->count : 0; }

bool SameElements(const dxg::EvalResult& a, const dxg::EvalResult& b)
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

TEST(inspect_same_picture)
{
    for (const char* code : {"merge(layer |> grid(count_x: 2, count_y: 2), layer[0] |> grid(count_x: 3, count_y: 1));",
                             "merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 1\"));",
                             "points(3) |> map(points(@index + 1));", "points(3) |> map(points(2) |> @{ @x = random() * 9 });",
                             "points(1) |> iterate(count: 3, map(level: leaves, points(2) |> move(position: vec(10, 0, 0))));",
                             "grid(count_x: 3, count_y: 2) |> @{ @x = @x + random(seed: 3) * 50 };"}) {
        const Graph g = Read(code);
        const dxg::EvalResult plain = Evaluate(g, TestCtx());
        for (const Node& n : g.nodes) {
            Inspection r;
            dxg::EvalResult drawn;
            InspectAt at;
            at.node = n.id;
            at.copy = {1, 1};
            Inspect(g, TestCtx(), at, &r, &drawn);
            CHECK(SameElements(drawn, plain));
        }
    }
}

TEST(inspect_merge_concatenates)
{
    const Inspection r = At("merge(layer |> grid(count_x: 2, count_y: 2), layer[0] |> grid(count_x: 3, count_y: 1));", "merge");
    CHECK(r.found && Count(r.out) == 7);
    CHECK(r.lanes.size() == 2);
    if (r.lanes.size() != 2) return;
    CHECK(r.lanes[0].first == 0 && r.lanes[0].count == 4 && r.lanes[0].ignoresInput);
    CHECK(r.lanes[1].first == 4 && r.lanes[1].count == 3 && r.lanes[1].ignoresInput);
    const Inspection f = At("points(2) |> merge(ident, circle(count: 3));", "merge");
    CHECK(f.lanes.size() == 2 && !f.lanes[0].ignoresInput && Count(f.lanes[0].received) == 2);
}

TEST(inspect_points1_wraps)
{
    const Inspection r = At("layer |> grid(count_x: 2, count_y: 2) |> points(1);", "points");
    CHECK(r.found && Count(r.in) == 4 && Count(r.out) == 1);
    CHECK(r.out.geo && !r.out.geo->subs.empty() && r.out.geo->subs[0]->count == 4);
}

TEST(inspect_pick)
{
    const Inspection r = At("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 1\"));", "pick");
    CHECK(r.found && r.out.geo && r.out.geo->count == 4);
    if (!r.out.geo || r.out.geo->count != 4) return;
    const Geometry& g = *r.out.geo;
    CHECK(g.cand.size() == 4);
    for (size_t k = 0; k < 4 && k < g.cand.size(); k++) {
        CHECK(g.cand[k] >= 0 && g.subs[(size_t)g.cand[k]]->count == 2);
        // a leaf candidate chosen: the copy itself becomes that leaf (its Layer value on the copy)
        CHECK(LayerOf(g, k) == (int)(k % 2));
    }
}

TEST(inspect_map_copy)
{
    const char* code = "points(3) |> map(points(@index + 1));";
    const Inspection two = At(code, "points", {2}, 1);
    CHECK(two.found && Count(two.out) == 3);
    CHECK((two.copyCount == std::vector<int>{3}));
    const Inspection zero = At(code, "points", {0}, 1);
    CHECK(zero.found && Count(zero.out) == 1);
}

TEST(inspect_map_shared_copy)
{
    const Inspection r = At("points(3) |> map(points(2));", "points", {1}, 1);
    CHECK(r.found && Count(r.out) == 2);
}

TEST(inspect_each_copy_whole)
{
    const Inspection r = At("points(3) |> map(rotate(rotation: vec(0, 0, 30)));", "rotate", {1});
    CHECK(r.found && r.wholeLevel && Count(r.in) == 3);
}

TEST(inspect_iterate_round)
{
    // round 2 receives the leaves of two rounds of doubling: 4
    const Inspection r = At("points(1) |> iterate(count: 3, map(level: leaves, points(2)));", "points", {2, 0}, 1);
    CHECK(r.found);
    CHECK((r.copyCount.size() >= 1 && r.copyCount[0] == 3));
}

TEST(inspect_value_node)
{
    Graph g = Read("grid(count_x: 3, count_y: 1) |> move();");
    const uint32_t attr = AddNodeAt(g, "attr", -300, 0);
    g.Find(attr)->text = "index";
    std::string why;
    CHECK(Connect(g, attr, 0, TypeId(g, "move"), "position.x", &why));
    Inspection r;
    InspectAt at;
    at.node = attr;
    Inspect(g, TestCtx(), at, &r);
    CHECK(r.found && r.value && r.readBy == TypeId(g, "move"));
    CHECK(r.values.size() == 3);
    if (r.values.size() == 3)
        for (size_t k = 0; k < 3; k++) CHECK(AsFloat(r.values.Get(k)) == (double)k);
}

TEST(inspect_unreached)
{
    const Inspection r = At("points(3) |> map(selection: false, points(2));", "points", {0}, 1);
    CHECK(!r.found && r.why == "not evaluated");
}

TEST(inspect_copy_out_of_range)
{
    const Inspection r = At("points(3) |> map(points(@index + 1));", "points", {5}, 1);
    CHECK(!r.found && r.why == "no copy 5 (0..2)");
}
