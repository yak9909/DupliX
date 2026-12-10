// Plan E Task 11: fixed values. The ids, random values and Weighted Random picks of the current core's
// tests/dxg5/test_fixed.cpp scenes written in the new code; the values were taken from the first run and are kept
// (they differ from the current core's: the keys changed, plan E decision 4).
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "dxg6/lang.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

std::vector<uint64_t> Ids(const std::vector<dxg::Element>& e)
{
    std::vector<uint64_t> r;
    for (const auto& x : e) r.push_back(x.id);
    return r;
}

void Print(const char* what, const std::vector<uint64_t>& ids)
{
    std::printf("  %s:", what);
    for (uint64_t id : ids) std::printf(" 0x%016llXULL,", (unsigned long long)id);
    std::printf("\n");
}

}  // namespace

TEST(fixed_ids_merge_second_input)
{
    const auto ids = Ids(Run("merge(grid(count_x: 2, count_y: 1), circle(count: 2));"));
    const std::vector<uint64_t> want = {0xDF2B1133CD838229ULL, 0x158FEB8B0711E6E8ULL, 0x86EF70F98DD702A6ULL, 0xE8BE845CD162507BULL};
    if (ids != want) Print("merge", ids);
    CHECK(ids == want);
}

TEST(fixed_ids_nested_and_flatten)
{
    const auto nested = Ids(Run("circle(count: 2) |> grid(count_x: 2, count_y: 1);"));
    const auto flat = Ids(Run("circle(count: 2) |> grid(count_x: 2, count_y: 1) |> flatten();"));
    const std::vector<uint64_t> want = {0xACBCFA2C9304B94FULL, 0xED2EE3D8D8A9ABDDULL, 0x583F243AD5D51315ULL, 0x122637030AA6D5EDULL};
    if (nested != want) Print("nested", nested);
    CHECK(nested == want);
    CHECK(flat == nested);
}

TEST(fixed_random_values)
{
    const auto e = Run("points(4) |> @{ @x = random() * 1000; @y = random(seed: 16) * 1000 };");
    const double want[4][2] = {{141.14409212023617, 472.21846751532723},
                               {604.85021037714966, 632.53133086841331},
                               {395.27744091826287, 717.96930938310902},
                               {983.44569366683777, 77.37991011115075}};
    CHECK(e.size() == 4);
    bool ok = e.size() == 4;
    for (size_t k = 0; k < e.size() && k < 4; k++) ok = ok && e[k].pos[0] == want[k][0] && e[k].pos[1] == want[k][1];
    if (!ok)
        for (const auto& x : e) std::printf("  {%.17g, %.17g},\n", x.pos[0], x.pos[1]);
    CHECK(ok);
}

TEST(fixed_weighted_random_picks)
{
    // a Weighted Random node (its weights are the node's text) into the pick of a grid of 12 over 3 layers
    Graph g = Read("merge(layer[0], layer[1], layer[2]) |> grid(count_x: 12, count_y: 1) |> pick();");
    uint32_t pick = 0;
    for (const Node& n : g.nodes)
        if (n.type == "pick") pick = n.id;
    const uint32_t w = AddNode(g, "weighted_random", 0, 0);
    g.Find(w)->text = "3 1 2";
    g.Find(w)->In("seed")->value = Value::I(7);
    g.Find(pick)->In("value")->link = {w, 0, 0};
    std::string s;
    for (const auto& x : Evaluate(g, TestCtx()).elements) s += std::to_string(x.source + 1);
    const std::string want = "332121233111";
    if (s != want) std::printf("  weighted %s\n", s.c_str());
    CHECK(s == want);
}
