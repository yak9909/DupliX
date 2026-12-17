// The debug window's core (docs/superpowers/plans/2026-12-17-debug-window.md): Inspect, the tree's text, the signatures.
#include <algorithm>
#include <cstdio>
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

// final review I1: a value read inside a map's copy is read by the unit map applies there, not by the map. The attr
// node is in the body (owner 0): it is taken the first time it is read, whatever `copy` says (design: the first unit
// that reads it)
TEST(inspect_value_node_inside_map)
{
    Graph g = Read("points(3) |> map(points(2) |> move());");
    const uint32_t attr = AddNodeAt(g, "attr", -300, 0);
    g.Find(attr)->text = "index";
    std::string why;
    CHECK(Connect(g, attr, 0, TypeId(g, "move"), "position.x", &why));
    Inspection r;
    InspectAt at;
    at.node = attr;
    Inspect(g, TestCtx(), at, &r);
    CHECK(r.found && r.value && r.readBy == TypeId(g, "move"));
    CHECK(r.values.size() == 2);
}

// final review M14: an iterate of 0 rounds
TEST(inspect_iterate_no_rounds)
{
    const Inspection r = At("points(1) |> iterate(count: 0, points(2));", "points", {0}, 1);
    CHECK(!r.found && r.why == "no copies here (0)");
}

TEST(inspect_unreached)
{
    const Inspection r = At("points(3) |> map(selection: false, points(2));", "points", {0}, 1);
    CHECK(!r.found && r.why == "not evaluated");
}

namespace {
GeoIn OutOf(const std::string& code, const std::string& type, int nth = 0) { return At(code, type, {}, nth).out; }
std::vector<std::string> Lines(const std::string& s)
{
    std::vector<std::string> out;
    size_t a = 0;
    while (a < s.size()) {
        const size_t b = s.find('\n', a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}
bool Starts(const std::string& s, const std::string& p) { return s.rfind(p, 0) == 0; }
bool Ends(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }
}  // namespace

TEST(describe_summary)
{
    CHECK(DescribeSummary(OutOf("grid(count_x: 2, count_y: 2);", "grid")) == "1 level, 4 copies");
    CHECK(DescribeSummary(OutOf("circle(count: 3) |> grid(count_x: 2, count_y: 1);", "grid")) ==
          "2 levels, 2 copies; level 1 holds 3 copies each");
    CHECK(DescribeSummary(OutOf("points(3) |> map(points(@index + 1));", "map")) ==
          "2 levels, 3 copies; level 1 holds 1-3 copies");
    CHECK(DescribeSummary(GeoIn{}) == "empty");
}

TEST(describe_layer_value)
{
    CHECK(DescribeSummary(OutOf("layer[2] |> grid();", "layer")) == "layer value: Layer 3");
    CHECK(DescribeSummary(OutOf("layer |> grid();", "layer")) == "layer value: This Layer");
    CHECK(DescribeTree(OutOf("layer[2] |> grid();", "layer")) == "layer value: Layer 3");
}

TEST(describe_tree_lines)
{
    const auto l = Lines(DescribeTree(OutOf("layer[0] |> points(2);", "points")));
    CHECK(l.size() == 2);
    if (l.size() == 2) {
        CHECK(Starts(l[0], "[0] id=") && Ends(l[0], " leaf: Layer 1"));
        CHECK(Starts(l[1], "[1] id=") && Ends(l[1], " leaf: Layer 1"));
    }
    const auto n = Lines(DescribeTree(OutOf("circle(count: 2) |> points(1);", "points")));
    CHECK(n.size() == 3);
    if (n.size() == 3) CHECK(Ends(n[0], " -> 2 copies") && Starts(n[1], "  [0] id=") && Ends(n[2], " leaf: This Layer"));
}

TEST(describe_pick)
{
    const auto l = Lines(DescribeTree(OutOf("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 1\"));", "pick")));
    // final review I3: under each picked copy its candidates (the content as placed) and the row before the pick
    //   [0] id=.. leaf: Layer 1 pick=0 of 2 candidates
    //     candidates: 2 copies
    //       [0] id=.. leaf: Layer 1
    //       [1] id=.. leaf: Layer 2
    //     before the pick: 1 copy
    //       [0] id=.. leaf: This Layer
    CHECK(l.size() == 4 * 6);
    if (l.size() == 4 * 6) {
        CHECK(Ends(l[0], " leaf: Layer 1 pick=0 of 2 candidates"));
        CHECK(l[1] == "  candidates: 2 copies");
        CHECK(Starts(l[2], "    [0] id=") && Ends(l[2], " leaf: Layer 1"));
        CHECK(Starts(l[3], "    [1] id=") && Ends(l[3], " leaf: Layer 2"));
        CHECK(l[4] == "  before the pick: 1 copy");
        CHECK(Starts(l[5], "    [0] id=") && Ends(l[5], " leaf: This Layer pick=0 (no candidates here)"));
        CHECK(Ends(l[6], " leaf: Layer 2 pick=1 of 2 candidates"));
    }
    // the rows say what is nested under them
    const auto rows = TreeRows(OutOf("merge(layer[0], layer[1]) |> grid(count_x: 4, count_y: 1) |> pick(index_table(\"0 1\"));", "pick"));
    CHECK(rows.size() == 24 && rows[0].nested && rows[1].nested && rows[1].tag == "candidates" && !rows[2].nested);
}

TEST(describe_caps_at_200)
{
    const auto l = Lines(DescribeTree(OutOf("points(250);", "points")));
    CHECK(l.size() == 201);
    if (l.size() == 201) CHECK(l[200] == "\xE2\x80\xA6 and 50 more");
}

TEST(describe_columns)
{
    const GeoIn g = OutOf("grid(count_x: 2, count_y: 1);", "grid");
    CHECK(g.geo != nullptr);
    if (!g.geo) return;
    const auto c = DescribeColumns(*g.geo);
    auto has = [&](const std::string& s) { return std::find(c.begin(), c.end(), s) != c.end(); };
    CHECK(has("position : float3") && has("rotation : rotation") && has("ix : int"));
    for (const std::string& s : c)
        if (s[0] == '#') CHECK(Ends(s, " (internal)"));
}

TEST(signatures_cover_units)
{
    for (const NodeDef& d : AllDefs()) {
        if (d.category == "Hidden" || d.outputs.empty() || d.outputs[0].type != Type::Geometry) continue;
        const UnitSignature* s = SignatureOf(d.name);
        if (!s) std::printf("   no signature: %s\n", d.name.c_str());
        CHECK(s != nullptr);
    }
    for (const char* g : {"grid", "circle", "polar", "fibonacci", "sphere", "point", "line", "modify", "orbit", "rotate",
                          "scale", "move", "fade", "align_outward"}) {
        CHECK(GroupSource(g) != nullptr);
        CHECK(SignatureOf(g) != nullptr);
    }
    for (const UnitSignature& s : Signatures()) CHECK(!s.signature.empty() && !s.depth.empty() && !s.effect.empty() && !s.source.empty());
}

TEST(signatures_merge_pick)
{
    const UnitSignature* m = SignatureOf("merge");
    CHECK(m && m->signature == "merge<T>(fs...: (T -> G)) -> (T -> G)" && m->source == "original 103-112");
    const UnitSignature* p = SignatureOf("pick");
    CHECK(p && p->effect.find("candidates") != std::string::npos);
}

TEST(inspect_output)
{
    const Inspection r = At("grid(count_x: 2, count_y: 2) |> points(3);", "output");
    CHECK(r.found && Count(r.in) == 3 && Count(r.out) == 3);
}

TEST(inspect_copy_out_of_range)
{
    const Inspection r = At("points(3) |> map(points(@index + 1));", "points", {5}, 1);
    CHECK(!r.found && r.why == "no copy 5 (0..2)");
}
