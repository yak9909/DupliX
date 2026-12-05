// The pick attribute, the pick Set, the visible content inside the tree, layer(k, count:) as a group (design v5 4.1,
// 20.6.2; Rack v2 5.1). The scenes of test_choose.cpp made again with Merge + a placement + pick.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx8()
{
    EvalContext c;
    c.layersSet = 0xff;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    return c;
}

bool Code(Graph* g, const std::string& code)
{
    std::vector<Diag> errs, notes;
    if (ApplyCode(*g, code, &errs, &notes)) return true;
    std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
    return false;
}

std::vector<dxg::Element> Elems(const std::string& code, const EvalContext& c = Ctx8())
{
    Graph g;
    if (!Code(&g, code)) return {};
    return Evaluate(g, c).elements;
}

// the layers the copies show, 1-based ("0" for this layer)
std::string Sources(const std::vector<dxg::Element>& e)
{
    std::string s;
    for (const auto& x : e) s += (s.empty() ? "" : " ") + std::to_string(x.source + 1);
    return s;
}
std::string Sources(const std::string& code, const EvalContext& c = Ctx8()) { return Sources(Elems(code, c)); }

// the same elements: ids, positions, sources
bool Same(const std::vector<dxg::Element>& a, const std::vector<dxg::Element>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t k = 0; k < a.size(); k++) {
        if (a[k].id != b[k].id || a[k].source != b[k].source) return false;
        for (int i = 0; i < 3; i++)
            if (std::fabs(a[k].pos[i] - b[k].pos[i]) > 1e-9 || std::fabs(a[k].scale[i] - b[k].scale[i]) > 1e-9) return false;
    }
    return true;
}

// two candidates of 3 and 4 points, each wrapped in one entry
const char* kRings = "merge(circle(count: 3, radius: 10) |> points(1), circle(count: 4, radius: 10) |> points(1))";

}  // namespace

TEST(pick_matches_choose_index_table)
{
    const auto c = Elems("c = choose(layer(1), layer(2), index: index_table(\"0 1\"))\ng = grid(count_x: 4, count_y: 1, geometry: c)\noutput(g)\n");
    const auto p = Elems("m = merge(layer(1), layer(2))\ng = grid(count_x: 4, count_y: 1, geometry: m)\np = g |> pick(index_table(\"0 1\"))\noutput(p)\n");
    CHECK(Sources(p) == "1 2 1 2");
    CHECK(Same(c, p));
    const auto c3 = Elems("c = choose(layer(1), layer(2), layer(3), index: index_table(\"0 0 1 2 2 2\", offset: 1))\n"
                          "g = grid(count_x: 7, count_y: 1, geometry: c)\noutput(g)\n");
    const auto p3 = Elems("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 7, count_y: 1, geometry: m)\n"
                          "p = g |> pick(index_table(\"0 0 1 2 2 2\", offset: 1))\noutput(p)\n");
    CHECK(Sources(p3) == "1 2 3 3 3 1 1");
    CHECK(Same(c3, p3));
}

TEST(pick_ids_as_empty_elm)
{
    const auto a = Elems("g = grid(count_x: 3, count_y: 2)\noutput(g)\n");
    const auto b = Elems("m = merge(layer(1), layer(2))\ng = grid(count_x: 3, count_y: 2, geometry: m)\np = g |> pick(index_table(\"0 1\"))\noutput(p)\n");
    CHECK(a.size() == 6 && b.size() == 6);
    for (size_t k = 0; k < a.size() && k < b.size(); k++) {
        CHECK(a[k].id == b[k].id);
        CHECK_NEAR(a[k].pos[0], b[k].pos[0], 1e-9);
    }
}

TEST(pick_merge_function_left_out)
{
    // the second input of the merge (its entries carry the merge's function): the ids are still the empty geometry's
    const auto a = Elems("g = grid(count_x: 3, count_y: 2)\noutput(g)\n");
    const auto b = Elems("m = merge(layer(1), layer(2))\ng = grid(count_x: 3, count_y: 2, geometry: m)\np = g |> pick(1)\noutput(p)\n");
    CHECK(b.size() == 6 && Sources(b) == "2 2 2 2 2 2");
    for (size_t k = 0; k < a.size() && k < b.size(); k++) CHECK(a[k].id == b[k].id);
}

TEST(pick_shared_subtree)
{
    const auto c = Elems("c = choose(layer(1), layer(2), index: index_table(\"0 1\"))\nr = circle(count: 6, radius: 10, geometry: c)\n"
                         "g = grid(count_x: 3, count_y: 3, geometry: r)\noutput(g)\n");
    const auto p = Elems("m = merge(layer(1), layer(2))\nr = circle(count: 6, radius: 10, geometry: m)\nq = r |> pick(index_table(\"0 1\"))\n"
                         "g = grid(count_x: 3, count_y: 3, geometry: q)\noutput(g)\n");
    CHECK(p.size() == 54);
    const std::string s = Sources(p);
    CHECK(s.find('1') != std::string::npos && s.find('2') != std::string::npos);
    CHECK(Same(c, p));
}

TEST(pick_weighted_random_matches)
{
    const auto c = Elems("c = choose(layer(1), layer(2), index: weighted_random(\"3 1\", seed: 7))\n"
                         "g = grid(count_x: 80, count_y: 50, geometry: c)\noutput(g)\n");
    const auto e = Elems("m = merge(layer(1), layer(2))\ng = grid(count_x: 80, count_y: 50, geometry: m)\n"
                         "p = g |> pick(weighted_random(\"3 1\", seed: 7))\noutput(p)\n");
    CHECK(e.size() == 4000 && Same(c, e));
    size_t first = 0;
    for (const auto& x : e) first += x.source == 0;
    const double share = (double)first / (double)std::max<size_t>(e.size(), 1);
    std::printf("  layer 1: %.3f\n", share);
    CHECK(share > 0.72 && share < 0.78);
    // a third row: a copy that changed went to it
    const auto f = Elems("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 80, count_y: 50, geometry: m)\n"
                         "p = g |> pick(weighted_random(\"3 1 1\", seed: 7))\noutput(p)\n");
    bool onlyToNew = f.size() == e.size();
    size_t moved = 0;
    for (size_t k = 0; k < e.size() && k < f.size(); k++)
        if (e[k].source != f[k].source) moved++, onlyToNew &= f[k].source == 2;
    CHECK(onlyToNew && moved > 0);
    // a weight of 0 is never taken
    CHECK(Sources("m = merge(layer(1), layer(2))\ng = grid(count_x: 20, count_y: 1, geometry: m)\np = g |> pick(weighted_random(\"0 1\"))\noutput(p)\n")
              .find('1') == std::string::npos);
}

TEST(pick_wraps_and_empty)
{
    CHECK(Sources("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(index_table(\"5 -1\"))\noutput(p)\n") ==
          "3 3");
    // no candidate: nothing is drawn
    CHECK(Elems("m = merge()\ng = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(0)\noutput(p)\n").empty());
    // layer(1, count: 3): three candidates; an empty field is left out
    const char* m = "m = layer(1, count: 3)\ng = grid(count_x: 3, count_y: 1, geometry: m)\np = g |> pick(index_table(\"0 1 2\"))\noutput(p)\n";
    CHECK(Sources(m) == "1 2 3");
    EvalContext hole = Ctx8();
    hole.layersSet = 0b101;
    CHECK(Sources(m, hole) == "1 3 1");
}

TEST(pick_empty_layer_field)
{
    EvalContext c = Ctx8();
    c.layersSet = 0x5;  // layers 1 and 3
    const char* seq = "m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 6, count_y: 1, geometry: m)\np = g |> pick(index_table(\"0 1 2\"))\noutput(p)\n";
    CHECK(Sources(seq, c) == "1 0 3 1 0 3");
    const char* rnd = "m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 60, count_y: 1, geometry: m)\n"
                      "p = g |> pick(weighted_random(\"30 40 30\", rows: \"1 2 3\", seed: 2))\noutput(p)\n";
    const std::string all = Sources(rnd), some = Sources(rnd, c);
    std::printf("  random: %s\n", some.substr(0, 40).c_str());
    CHECK(some.find('0') == std::string::npos && some.find('2') == std::string::npos);
    CHECK(some.find('1') != std::string::npos && some.find('3') != std::string::npos);
    for (size_t k = 0; k < all.size() && k < some.size(); k += 2)
        if (all[k] != '2') CHECK(some[k] == all[k]);
    // the same as the Choose
    const char* ch = "c = choose(layer(1), layer(2), layer(3), index: weighted_random(\"30 40 30\", seed: 2))\n"
                     "g = grid(count_x: 60, count_y: 1, geometry: c)\noutput(g)\n";
    CHECK(Sources(ch, c) == some && Sources(ch) == all);
    c.layersSet = 0;
    CHECK(Sources(seq, c) == "0 0 0 0 0 0" && Sources(rnd, c).find_first_not_of("0 ") == std::string::npos);
}

TEST(pick_once_a_frame)
{
    const char* code = "m = merge(layer(1), layer(2))\ng = grid(count_x: 4, count_y: 1, geometry: m)\np = g |> pick(floor(time) + index)\noutput(p)\n";
    EvalContext frame = Ctx8();
    frame.time = 0;
    const std::string at0 = Sources(code, frame);
    EvalContext later = Ctx8();
    later.time = 1.5;
    CHECK(Sources(code, later) != at0);
    EvalContext sample = later;
    sample.frameTime = 0;
    CHECK(Sources(code, sample) == at0);
    // the Selection too
    const char* sel = "m = merge(layer(1), layer(2))\ng = grid(count_x: 4, count_y: 1, geometry: m)\np = g |> pick(1, selection: floor(time) == 0)\noutput(p)\n";
    CHECK(Sources(sel, frame) == "2 2 2 2");
    CHECK(Sources(sel, later) == "1 2 1 2 1 2 1 2");  // not picked: the whole merge in each copy
    CHECK(Sources(sel, sample) == "2 2 2 2");
    std::printf("  %s / %s\n", at0.c_str(), Sources(code, later).c_str());
}

TEST(pick_none_is_whole_g)
{
    // no pick: each copy has the whole G (as before)
    const auto e = Elems("m = merge(layer(1), layer(2))\ng = grid(count_x: 2, count_y: 1, geometry: m)\noutput(g)\n");
    CHECK(Sources(e) == "1 2 1 2");
    const auto r = Elems("g = grid(count_x: 2, count_y: 1)\no = g |> set_opacity(pick == -1 ? 0.5 : 1)\noutput(o)\n");
    CHECK(r.size() == 2 && r[0].opacity == 0.5 && r[1].opacity == 0.5);
}

TEST(read_pick_value)
{
    const auto e = Elems("g = grid(count_x: 4, count_y: 1)\np = g |> pick(index % 2)\no = p |> set_opacity(pick * 0.5)\noutput(o)\n");
    CHECK(e.size() == 4);
    const double want[4] = {0, 0.5, 0, 0.5};
    for (size_t k = 0; k < e.size() && k < 4; k++) CHECK_NEAR(e[k].opacity, want[k], 1e-12);
    // pick is built in: store() and an Each's new name refuse it
    Graph g;
    std::vector<Diag> errs, notes;
    CHECK(!ApplyCode(g, "g = grid()\ns = g |> store(\"pick\", 1)\noutput(s)\n", &errs, &notes) && !errs.empty());
}

TEST(pick_on_leaf_does_nothing)
{
    const auto a = Elems("g = grid(count_x: 3, count_y: 1)\noutput(g)\n");
    const auto b = Elems("g = grid(count_x: 3, count_y: 1)\np = g |> pick(1)\no = p |> set_opacity(pick * 0.25)\noutput(o)\n");
    CHECK(Same(a, b));
    for (const auto& x : b) CHECK_NEAR(x.opacity, 0.25, 1e-12);
}

TEST(pick_nested)
{
    // a candidate with a pick of its own: its chosen content
    CHECK(Sources("a0 = merge(layer(1), layer(2))\na1 = points(1, geometry: a0)\na = a1 |> pick(1)\nm = merge(a, layer(3))\n"
                  "g = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(index)\noutput(p)\n") == "2 3");
}

TEST(pick_left_chain_ids)
{
    // the wrapping entry is left out of the path: the same leaves as a placed straight in the grid
    const auto a = Elems("a = circle(count: 3, radius: 10)\ng = grid(count_x: 2, count_y: 1, geometry: a)\noutput(g)\n");
    const auto b = Elems("a = circle(count: 3, radius: 10)\nb = circle(count: 4, radius: 10)\nm = merge(points(1, geometry: a), points(1, geometry: b))\n"
                         "g = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(0)\noutput(p)\n");
    CHECK(a.size() == 6 && Same(a, b));
}

TEST(repick_drops_inner_writes)
{
    const std::string head = std::string("m = ") + kRings + "\ng = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(0)\n"
                                                             "s = p |> set_scale(vec(2, 2, 2), level: leaves)\n";
    const auto e = Elems(head + "q = s |> pick(index % 2)\noutput(q)\n");
    CHECK(e.size() == 7);  // 3 + 4
    for (const auto& x : e) CHECK_NEAR(x.scale[0], 1, 1e-12);  // copy 0 picked 0 again: its inner writes went too
    const auto f = Elems(head + "q = s |> pick(index % 2, selection: index == 1)\noutput(q)\n");
    CHECK(f.size() == 7);
    for (size_t k = 0; k < f.size(); k++) CHECK_NEAR(f[k].scale[0], k < 3 ? 2 : 1, 1e-12);
}

// a leaf candidate is layered onto the copy's own row; choosing again takes that layer off first
TEST(repick_leaf_candidate_takes_its_layer_off)
{
    const std::string a = "a = set_opacity(geometry: points(1), 0.5)\nb = a |> set_visible(false)\nc = b |> set_position(vec(10, 0, 0))\n"
                          "m = merge(c, layer(2))\ng = grid(count_x: 2, count_y: 1, geometry: m)\n";
    const auto once = Elems(a + "p = g |> pick(0)\noutput(p)\n");
    const auto twice = Elems(a + "p = g |> pick(0)\nq = p |> pick(0)\noutput(q)\n");
    CHECK(once.size() == 2 && twice.size() == 2);
    CHECK(Same(once, twice));
    for (size_t k = 0; k < twice.size() && k < once.size(); k++) {
        CHECK_NEAR(twice[k].opacity, once[k].opacity, 1e-12);
        CHECK(twice[k].visible == once[k].visible);
    }
    // a layer row chosen first, then a ring: the ring does not draw the layer the first choice set
    const std::string r = std::string("m = merge(points(1, geometry: ") + "circle(count: 3, radius: 10)), layer(2))\n"
                          "g = grid(count_x: 2, count_y: 1, geometry: m)\n";
    CHECK(Same(Elems(r + "p = g |> pick(0)\noutput(p)\n"), Elems(r + "p = g |> pick(1)\nq = p |> pick(0)\noutput(q)\n")));
}

TEST(write_before_first_pick_stays)
{
    const auto e = Elems(std::string("m = ") + kRings + "\ng = grid(count_x: 2, count_y: 1, geometry: m)\n"
                                                        "s = g |> set_scale(vec(2, 2, 2), level: leaves)\np = s |> pick(0)\noutput(p)\n");
    CHECK(e.size() == 6);
    for (const auto& x : e) CHECK_NEAR(x.scale[0], 2, 1e-12);
}

TEST(inner_ops_see_visible_content)
{
    const std::string head = std::string("m = ") + kRings + "\ng = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(1)\n";
    // count over the levels inside: the chosen 4, not 3 + 4
    const auto c = Elems(head + "o = p |> set_opacity(count(levels: g..leaves) / 100, level: leaves)\noutput(o)\n");
    CHECK(c.size() == 8);
    for (const auto& x : c) CHECK_NEAR(x.opacity, 0.08, 1e-12);
    const auto f = Elems(head + "f = p |> flatten()\noutput(f)\n");
    CHECK(f.size() == 8);
    const auto s = Elems(head + "s = p |> set_position(vec(1, 2, 3), level: leaves)\noutput(s)\n");
    CHECK(s.size() == 8);
    for (const auto& x : s) CHECK_NEAR(x.pos[1], 2, 1e-9);  // the grid's y is 0
}

TEST(flatten_after_pick_keeps_ids)
{
    const std::string head = std::string("m = ") + kRings + "\ng = grid(count_x: 2, count_y: 1, geometry: m)\np = g |> pick(index)\n";
    const auto a = Elems(head + "output(p)\n");
    const auto b = Elems(head + "f = p |> flatten()\noutput(f)\n");
    CHECK(a.size() == 7 && Same(a, b));
}

TEST(pick_level_after_outer_placement)
{
    // the shared grid is opened down to its level: each ring's grid picks on its own
    const auto e = Elems(std::string("m = ") + kRings + "\ng = grid(count_x: 3, count_y: 1, geometry: m)\np = g |> pick(0)\n"
                                                        "c = circle(count: 3, radius: 1000, geometry: p)\n"
                                                        "q = c |> pick(floor(random() * 2), level: g)\noutput(q)\n");
    // each ring has 3 cells of 3 or 4 points
    std::vector<size_t> cells;
    for (size_t i = 0, k = 0; i < 9 && k < e.size(); i++) {
        size_t n = 0;
        const double x0 = e[k].pos[0], y0 = e[k].pos[1];
        while (k < e.size() && std::hypot(e[k].pos[0] - x0, e[k].pos[1] - y0) < 30) k++, n++;
        cells.push_back(n);
    }
    std::string s;
    for (size_t n : cells) s += std::to_string(n);
    std::printf("  cells: %s\n", s.c_str());
    CHECK(s.find('3') != std::string::npos && s.find('4') != std::string::npos);
    CHECK(s.size() == 9 && (s.substr(0, 3) != s.substr(3, 3) || s.substr(3, 3) != s.substr(6, 3)));  // the rings differ
}

TEST(pick_limit_counts_chosen)
{
    EvalContext c = Ctx8();
    c.maxElements = 1000;
    const std::string head = "a = circle(count: 100, radius: 10)\nm = merge(points(1, geometry: a), layer(1))\ng = grid(count_x: 20, count_y: 1, geometry: m)\n";
    Graph g;
    CHECK(Code(&g, head + "p = g |> pick(index % 2)\noutput(p)\n"));
    const auto r = Evaluate(g, c);
    CHECK(r.elements.size() == 1000 && !r.warnings.empty());  // 10 x 100 + 10 = 1010: cut
    Graph h;
    CHECK(Code(&h, head + "p = g |> pick(1)\noutput(p)\n"));
    const auto s = Evaluate(h, c);
    CHECK(s.elements.size() == 20 && s.warnings.empty());
    Graph w;
    CHECK(Code(&w, head + "output(g)\n"));
    CHECK(!Evaluate(w, c).warnings.empty());  // 20 x 101 = 2020
}

TEST(layer_group_rows)
{
    auto src = [](const std::vector<dxg::Element>& e) {
        std::string s;
        for (const auto& x : e) s += (s.empty() ? "" : " ") + std::to_string(x.source);
        return s;
    };
    CHECK(src(Elems("l = layer(2, count: 3)\noutput(l)\n")) == "1 2 3");
    EvalContext hole = Ctx8();
    hole.layersSet = 0xff & ~0b100;
    CHECK(src(Elems("l = layer(2, count: 3)\noutput(l)\n", hole)) == "1 3");
    hole.layersSet = 0xff & ~0b10;
    CHECK(src(Elems("l = layer(2)\noutput(l)\n", hole)) == "-1");
    CHECK(src(Elems("l = layer(-1)\noutput(l)\n")) == "-1");
    // the stored node reads as the group's call
    Graph g;
    CHECK(Code(&g, "l = layer(2, count: 3)\noutput(l)\n"));
    Graph back;
    std::string err;
    CHECK(Parse(Serialize(g), &back, &err));
    CHECK(src(Evaluate(back, Ctx8()).elements) == "1 2 3");
}

TEST(weighted_random_rows_match_choose)
{
    EvalContext c = Ctx8();
    for (uint32_t set : {0xffu, 0x5u}) {
        c.layersSet = set;
        const std::string a = Sources("c = choose(layer(1, count: 2), layer(3), index: weighted_random(\"3 1 1\", seed: 5))\n"
                                      "g = grid(count_x: 40, count_y: 1, geometry: c)\noutput(g)\n", c);
        const std::string b = Sources("m = merge(layer(1, count: 2), layer(3))\ng = grid(count_x: 40, count_y: 1, geometry: m)\n"
                                      "p = g |> pick(weighted_random(\"3 1 1\", rows: \"1-2 3\", seed: 5))\noutput(p)\n", c);
        CHECK(a == b);
        if (a != b) std::printf("  %s\n  %s\n", a.c_str(), b.c_str());
    }
}

// D24: each row's key is a number given when the row was added, stored with it
TEST(weighted_random_keys_reorder)
{
    const std::string a = Sources("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 60, count_y: 1, geometry: m)\n"
                                  "p = g |> pick(weighted_random(\"30 40 30\", seed: 3))\noutput(p)\n");
    // the rows reordered with their weights and keys: every copy keeps its layer
    const std::string b = Sources("m = merge(layer(3), layer(1), layer(2))\ng = grid(count_x: 60, count_y: 1, geometry: m)\n"
                                  "p = g |> pick(weighted_random(\"30 30 40\", keys: \"32 0 16\", seed: 3))\noutput(p)\n");
    CHECK(a == b);
}

TEST(weighted_random_keys_remove_row)
{
    const std::string a = Sources("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 60, count_y: 1, geometry: m)\n"
                                  "p = g |> pick(weighted_random(\"30 40 30\", seed: 3))\noutput(p)\n");
    const std::string b = Sources("m = merge(layer(1), layer(3))\ng = grid(count_x: 60, count_y: 1, geometry: m)\n"
                                  "p = g |> pick(weighted_random(\"30 30\", keys: \"0 32\", seed: 3))\noutput(p)\n");
    // only the copies that were Layer 2 change
    CHECK(a.size() == b.size() && b.find('2') == std::string::npos);
    size_t moved = 0;
    for (size_t k = 0; k < a.size() && k < b.size(); k += 2)
        if (a[k] != '2') CHECK(a[k] == b[k]);
        else moved++;
    CHECK(moved > 0);
}

TEST(weighted_random_keys_round_trip)
{
    for (const char* code : {"m = merge(layer(1), layer(3))\ng = grid(count_x: 6, count_y: 1, geometry: m)\n"
                             "p = g |> pick(weighted_random(\"30 30\", keys: \"0 32\", rows: \"1 3\", seed: 3))\noutput(p)\n",
                             "m = merge(layer(1), layer(3))\ng = grid(count_x: 6, count_y: 1, geometry: m)\n"
                             "p = g |> pick(weighted_random(\"30 30\", seed: 3))\noutput(p)\n"}) {
        Graph g;
        CHECK(Code(&g, code));
        const std::string text = GraphToCode(g);
        Graph back;
        CHECK(Code(&back, text));
        std::string why;
        CHECK(SameGraph(g, back, &why) && GraphToCode(back) == text);
        Graph stored;
        std::string err;
        CHECK(Parse(Serialize(g), &stored, &err) && GraphToCode(stored) == text);
        // the keys show only when they are not the rows' places
        CHECK((text.find("keys:") != std::string::npos) == (std::string(code).find("keys:") != std::string::npos));
        if (!why.empty()) std::printf("  %s\n%s", why.c_str(), text.c_str());
    }
}

TEST(pick_code_round_trip)
{
    Graph g;
    CHECK(Code(&g, "g = merge(layer(1), layer(2)) |> grid(count_x: 4, count_y: 3) |> pick(index % 2, level: g_grid)\noutput(g)\n"));
    const std::string text = GraphToCode(g);
    Graph back;
    CHECK(Code(&back, text));
    std::string why;
    CHECK(SameGraph(g, back, &why));
    CHECK(GraphToCode(back) == text);
    if (!why.empty()) std::printf("  %s\n%s", why.c_str(), text.c_str());
    CHECK(Sources(Evaluate(g, Ctx8()).elements) == Sources(Evaluate(back, Ctx8()).elements));
}

TEST(pick_from_merge)
{
    Graph g;
    if (!Code(&g, "layers = merge#layers(layer(1), layer(2))\n"
                  "g = layers |> circle(count: 3) |> circle(count: 4) "
                  "|> pick(index(level: g_circle_2) % 2, from: layers)\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    const auto result = Evaluate(g, Ctx8());
    CHECK(result.warnings.empty());
    CHECK(Sources(result.elements) == "1 1 1 2 2 2 1 1 1 2 2 2");

    // A later Merge may add rows, but they are not candidates of the named Merge.
    CHECK(Sources("layers = merge#layers(layer(1), layer(2))\n"
                  "extra = merge#extra(layers, layer(3))\n"
                  "g = extra |> points(2)\n"
                  "p = g |> pick(-1, from: layers)\noutput(p)\n") == "2 2");
}

TEST(pick_from_with_set_between)
{
    Graph g;
    if (!Code(&g, "layers = merge#layers(layer(1), layer(2))\n"
                  "c = layers |> circle(count: 3)\n"
                  "s = c |> set_position(vec(index * 10, 0, 0))\n"
                  "o = s |> circle(count: 4, radius: 0)\n"
                  "p = o |> pick(index(level: o) % 2, from: layers)\noutput(p)\n")) {
        CHECK(false);
        return;
    }
    const auto result = Evaluate(g, Ctx8());
    CHECK(result.warnings.empty());
    CHECK(Sources(result.elements) == "1 1 1 2 2 2 1 1 1 2 2 2");
    for (size_t k = 0; k < result.elements.size(); ++k)
        CHECK_NEAR(result.elements[k].pos[0], static_cast<double>(k % 3) * 10, 1e-9);
}

TEST(pick_from_repick)
{
    const std::string head = "layers = merge#layers(layer(1), layer(2))\n"
                             "g = layers |> points(4)\n"
                             "a = g |> pick(0, from: layers)\n";
    CHECK(Sources(head + "b = a |> pick(1, from: layers)\noutput(b)\n") == "2 2 2 2");
    CHECK(Sources(head + "b = a |> pick(1, selection: index % 2 == 0, from: layers)\noutput(b)\n") == "2 1 2 1");
    CHECK(Sources(head + "b = a |> set_source(7, level: layers)\noutput(b)\n") == "1 1 1 1");
}

TEST(pick_from_no_level)
{
    Graph g;
    if (!Code(&g, "layers = merge#layers(layer(1), layer(2))\n"
                  "p = layers |> pick(0, from: layers)\n"
                  "g = p |> points(2)\noutput(g)\n")) {
        CHECK(false);
        return;
    }
    const auto result = Evaluate(g, Ctx8());
    CHECK(Sources(result.elements) == "1 2 1 2");
    CHECK(std::any_of(result.warnings.begin(), result.warnings.end(), [](const std::string& warning) {
        return warning.find("no placement takes the candidates") != std::string::npos;
    }));
}

TEST(pick_from_and_level_refused)
{
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("layers = merge#layers(layer(1), layer(2))\ng = layers |> points(2)\n"
                       "p = g |> pick(0, from: layers, level: g)\noutput(p)\n",
                       Graph{}, &g, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("from: and level:") != std::string::npos);
}

TEST(save_from_round_trip)
{
    Graph g;
    if (!Code(&g, "layers = merge#layers(layer(1), layer(2))\ng = layers |> points(2)\n"
                  "p = g |> pick(1, from: layers)\noutput(p)\n")) {
        CHECK(false);
        return;
    }
    const std::string saved = Serialize(g);
    CHECK(saved.find(" from=layers") != std::string::npos);
    Graph back, read;
    CHECK(Parse(saved, &back));
    CHECK(Serialize(back) == saved);
    const std::string code = GraphToCode(back);
    CHECK(code.find("from: layers") != std::string::npos);
    CHECK(Code(&read, code));
    CHECK(Sources(Evaluate(read, Ctx8()).elements) == "2 2");
}
