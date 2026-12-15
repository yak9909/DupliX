// Plan E Task 8: map and iterate (design 02 "map", "iterate").
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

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
// the angle of the copy's x axis around z, in degrees
double TurnZ(const dxg::Element& e) { return std::atan2(e.basis[3], e.basis[0]) * 180 / 3.14159265358979323846; }

}  // namespace

TEST(map_count_reads_outer_copy)
{
    const auto e = Run("layer[0] |> points(3) |> map(points(@index));");
    CHECK(e.size() == 3);
    for (const auto& x : e) CHECK(x.source == 0);
}

TEST(map_inner_reads_received_copies)
{
    const auto e = Run("points(3) |> map(points(2) |> move(position: vec(@index * 20, 0, 0)));");
    CHECK(e.size() == 6);
    for (size_t k = 0; k < e.size(); k++) CHECK(e[k].pos[0] == (k % 2) * 20.0);
    // a unit that writes each copy, then one inside it
    const auto r = Run("grid(count_x: 2, count_y: 1, spacing_x: 100) |> map(rotate(rotation: vec(0, 0, 90)) |> points(2));");
    CHECK(r.size() == 4);
    if (r.size() == 4) CHECK_NEAR(r[0].pos[0], -50, 1e-9);
}

TEST(map_set_equals_plain_set)
{
    const auto a = Run("grid(count_x: 3, count_y: 2) |> map(@{ @y = @y + @index });");
    const auto b = Run("grid(count_x: 3, count_y: 2) |> @{ @y = @y + @index };");
    CHECK(a.size() == 6 && b.size() == 6);
    for (size_t k = 0; k < a.size() && k < b.size(); k++) {
        CHECK(a[k].id == b[k].id);
        for (int i = 0; i < 3; i++) CHECK(a[k].pos[i] == b[k].pos[i]);
    }
}

TEST(map_rotate_in_place)
{
    const auto plain = Run("grid(count_x: 3, count_y: 1);");
    const auto in = Run("grid(count_x: 3, count_y: 1) |> map(rotate(rotation: vec(0, 0, 30)));");
    const auto out = Run("grid(count_x: 3, count_y: 1) |> rotate(rotation: vec(0, 0, 30));");
    CHECK(in.size() == 3 && out.size() == 3 && plain.size() == 3);
    for (size_t k = 0; k < in.size() && k < plain.size(); k++) {
        CHECK_NEAR(in[k].pos[0], plain[k].pos[0], 1e-9);
        CHECK_NEAR(in[k].pos[1], plain[k].pos[1], 1e-9);
        CHECK_NEAR(TurnZ(in[k]), 30, 1e-9);
    }
    if (out.size() == 3) {
        CHECK_NEAR(TurnZ(out[2]), 30, 1e-9);
        CHECK_NEAR(out[2].pos[1], 50, 1e-9);  // (100, 0) turned 30 degrees
    }
}

TEST(map_value_from_body)
{
    const auto e = Run("tilt = @index * 15;\ngrid(count_x: 3, count_y: 1) |> map(rotate(rotation: vec(0, 0, tilt)));");
    CHECK(e.size() == 3);
    for (size_t k = 0; k < e.size(); k++) CHECK_NEAR(TurnZ(e[k]), 15.0 * k, 1e-9);
    // read in a merge's lane too
    const auto m = Run("tilt = @index * 15;\nmerge(grid(count_x: 3, count_y: 1) |> rotate(rotation: vec(0, 0, tilt)), points(1));");
    CHECK(m.size() == 4);
    if (m.size() == 4) CHECK_NEAR(TurnZ(m[2]), 30, 1e-9);
}

TEST(map_level_leaves_and_number)
{
    const auto base = Run("circle(count: 3) |> grid(count_x: 2, count_y: 1);");
    const auto a = Run("circle(count: 3) |> grid(count_x: 2, count_y: 1) |> map(level: 2, @{ @x = @x + @index.0 * 1000 });");
    const auto b = Run("circle(count: 3) |> grid(count_x: 2, count_y: 1) |> map(level: leaves, @{ @x = @x + @index.0 * 1000 });");
    CHECK(base.size() == 6 && a.size() == 6 && b.size() == 6);
    for (size_t k = 0; k < a.size() && k < base.size() && k < b.size(); k++) {
        CHECK_NEAR(a[k].pos[0] - base[k].pos[0], (k / 3) * 1000.0, 1e-9);
        CHECK_NEAR(b[k].pos[0], a[k].pos[0], 1e-9);
        CHECK(a[k].id == base[k].id);
    }
}

TEST(map_order_changes_index_not_order)
{
    const auto e = Run("points(3) |> map(order: -@index, @{ @x = @index });");
    CHECK(e.size() == 3);
    if (e.size() == 3) CHECK(e[0].pos[0] == 2 && e[1].pos[0] == 1 && e[2].pos[0] == 0);
}

TEST(map_selection_skips)
{
    const auto e = Run("points(4) |> map(selection: @index < 2, points(3));");
    CHECK(e.size() == 8);
    const auto s = Run("points(4) |> map(selection: @index >= 2, @{ @x = 5 });");
    CHECK(s.size() == 4);
    if (s.size() == 4) CHECK(s[0].pos[0] == 0 && s[1].pos[0] == 0 && s[2].pos[0] == 5 && s[3].pos[0] == 5);
}

TEST(map_this)
{
    const auto e = Run("points(3) |> @{ @x = @index * 10 } |> map(@{ @y = at(this, @index - 1).x });");
    CHECK(e.size() == 3);
    if (e.size() == 3) CHECK(e[0].pos[1] == 0 && e[1].pos[1] == 0 && e[2].pos[1] == 10);
}

TEST(iterate_branches)
{
    const auto e = Run("points(1) |> iterate(count: 4, map(level: leaves, points(2) |> move(position: vec(@iteration * 10, 0, 0))));");
    CHECK(e.size() == 16);
    std::set<uint64_t> ids;
    for (const auto& x : e) ids.insert(x.id);
    CHECK(ids.size() == 16);
    // @iteration counts the rounds from 0
    const auto r = Run("points(1) |> iterate(count: 3, @{ @x = @x + @iteration });");
    CHECK(r.size() == 1);
    if (r.size() == 1) CHECK(r[0].pos[0] == 0 + 1 + 2);
}

// final review C2: a merge inside map or iterate: its lanes receive the copy's content (or the round's input), each copy
// and each round its own
TEST(map_merge_lanes_receive_content)
{
    CHECK(Run("circle(count: 2) |> points(3) |> map(merge(ident, ident));").size() == 12);
    CHECK(Run("circle(count: 2) |> points(3) |> map(points(2) |> merge(ident, ident));").size() == 24);
    const auto e = Run("layer[0] |> points(3) |> map(merge(points(@index), ident));");
    CHECK(e.size() == 6);
    for (const auto& x : e) CHECK(x.source == 0);
}

TEST(iterate_merge_each_round)
{
    CHECK(Run("points(1) |> iterate(count: 3, merge(ident, points(2)));").size() == 27);
    CHECK(Run("points(1) |> iterate(count: 3, points(2) |> merge(ident, ident));").size() == 64);
}

// final review C1: content that does not read the copy is made once; content that does is counted while it is made,
// and the copies past the cap are not made (the shortest of 3 runs, as geo_cap)
TEST(map_cap_counted_before_expanding)
{
    for (const char* code : {"grid(count_x: 60, count_y: 50) |> map(grid(count_x: 100, count_y: 100));",
                             "grid(count_x: 60, count_y: 50) |> map(grid(count_x: 100 + @index * 0, count_y: 100));"}) {
        double sec = 1e9;
        std::vector<dxg::Element> e;
        std::vector<std::string> w;
        for (int run = 0; run < 3; ++run) {
            const auto t0 = std::chrono::steady_clock::now();
            e = Run(code, TestCtx(), &w);
            sec = std::min(sec, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        }
        std::printf("  %s %.3f s (shortest of 3)\n", code, sec);
        CHECK(e.size() == 100000);
        CHECK(Has(w, "cut to"));
        CHECK(sec < 1.5);
    }
}

// final review I2: rounds times the elements a round works on, past the cap, stops (design 02 "iterate")
TEST(iterate_cap_counts_rounds_times_elements)
{
    std::vector<std::string> w;
    const auto t0 = std::chrono::steady_clock::now();
    const auto e = Run("points(1000) |> iterate(count: 20000, @{ @x = @x + 1 });", TestCtx(), &w);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  iterate 20000 x 1000: %.3f s\n", sec);
    CHECK(e.size() == 1000);
    if (!e.empty()) CHECK(e[0].pos[0] == 100);  // 100 rounds of 1000 elements reach the cap
    CHECK(Has(w, "cut to"));
}

// final review I7: @iteration and bare @count are single values: a structural input can read them. @count is the number
// of entries the unit receives (inside map too)
TEST(structural_reads_iteration_and_count)
{
    CHECK(Run("points(1) |> iterate(count: 3, grid(count_x: @iteration + 1, count_y: 1));").size() == 6);
    CHECK(Run("points(4) |> grid(count_x: @count, count_y: 1);").size() == 16);
    CHECK(Run("points(3) |> map(points(2) |> grid(count_x: @count, count_y: 1));").size() == 12);
}

TEST(iterate_cap)
{
    std::vector<std::string> w;
    const auto e = Run("points(10) |> iterate(count: 10, map(level: leaves, points(10)));", TestCtx(), &w);
    CHECK(e.size() == 100000);
    int cuts = 0;
    for (const std::string& s : w)
        if (s.find("cut to") != std::string::npos) cuts++;
    CHECK(cuts == 1);
    CHECK(Has(w, "cut to"));
}

// map's units inside each copy read @id as the path from the outermost (02 "経路の ID", 121 and 247): the copies of a
// grid get different random numbers inside, and @id read inside is the drawn element's id
TEST(map_id_inside_is_the_path)
{
    const auto e = Run("grid(count_x: 2, count_y: 1, spacing_x: 100) |> map(points(3) |> @{ @x = random() * 10 });");
    CHECK(e.size() == 6);
    if (e.size() == 6) {
        // the three points of each copy: their x without the grid's offset
        double a[3], b[3];
        for (int k = 0; k < 3; k++) a[k] = e[k].pos[0] + 50, b[k] = e[3 + k].pos[0] - 50;
        CHECK(!(a[0] == b[0] && a[1] == b[1] && a[2] == b[2]));
    }
    const auto f = Run("grid(count_x: 2, count_y: 1) |> map(points(3) |> @{ @opacity = ((@id % 1000) + 1000) % 1000 / 1000 });");
    for (const auto& x : f) {
        const int64_t id = static_cast<int64_t>(x.id);
        const double want = static_cast<double>(((id % 1000) + 1000) % 1000) / 1000;
        CHECK(std::abs(x.opacity - want) < 1e-12);
    }
}

// the same through a group called inside the copy, and through a map inside a map's copy
namespace {
void CheckIdsRead(const char* code)
{
    const auto f = Run(code);
    CHECK(!f.empty());
    int wrong = 0;
    for (const auto& x : f) {
        const int64_t id = static_cast<int64_t>(x.id);
        const double want = static_cast<double>(((id % 1000) + 1000) % 1000) / 1000;
        wrong += std::abs(x.opacity - want) >= 1e-12;
    }
    if (wrong) std::printf("  %d of %zu wrong: %s\n", wrong, f.size(), code);
    CHECK(wrong == 0);
}
}  // namespace

TEST(map_id_inside_group)
{
    CheckIdsRead("g = () => points(3) |> @{ @opacity = ((@id % 1000) + 1000) % 1000 / 1000 };\n"
                 "grid(count_x: 2, count_y: 1) |> map(g());");
}

TEST(map_id_inside_nested_map)
{
    CheckIdsRead("grid(count_x: 2, count_y: 1) |> map(grid(count_x: 2, count_y: 1) |> map(points(2) |> "
                 "@{ @opacity = ((@id % 1000) + 1000) % 1000 / 1000 }));");
}
