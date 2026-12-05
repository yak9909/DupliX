// Fixed values of the ids and the random numbers (design 02 "path ids", 04 Weighted Random): the formulas are fixed by
// the implementation, and these tests keep them. A change here changes every saved picture.
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext FixedCtx()
{
    EvalContext c;
    c.layersSet = 0xff;
    c.macro = [](int k, double) { return MacroDefault(k); };
    c.intMacro = [](int k, double) { return IntMacroDefault(k); };
    return c;
}

std::vector<dxg::Element> Run(const std::string& code)
{
    Graph g;
    std::vector<Diag> errs, notes;
    if (!ApplyCode(g, code, &errs, &notes)) {
        std::printf("  cannot read: %s\n", errs.empty() ? "?" : errs[0].msg.c_str());
        return {};
    }
    return Evaluate(g, FixedCtx()).elements;
}

std::vector<uint64_t> Ids(const std::vector<dxg::Element>& e)
{
    std::vector<uint64_t> v;
    for (const auto& x : e) v.push_back(x.id);
    return v;
}

void Dump(const char* what, const std::vector<uint64_t>& v)
{
    for (uint64_t x : v) std::printf("  %s 0x%016" PRIX64 "ULL\n", what, x);
}

}  // namespace

TEST(fixed_ids_merge_second_input)
{
    const auto ids = Ids(Run("a = grid(count_x: 2, count_y: 1)\nb = circle(count: 2)\nm = merge(a, b)\noutput(m)\n"));
    const std::vector<uint64_t> want = {0x76CC519ED10F8B98ULL, 0x0D43297536E0F324ULL, 0x9D20E4FC8DF876CDULL,
                                        0xE660C5942379241AULL};
    if (ids != want) Dump("merge", ids);
    CHECK(ids == want);
}

TEST(fixed_ids_nested_and_flatten)
{
    const auto nested = Ids(Run("c = circle(count: 2)\ng = grid(count_x: 2, count_y: 1, geometry: c)\noutput(g)\n"));
    const auto flat = Ids(Run("c = circle(count: 2)\ng = grid(count_x: 2, count_y: 1, geometry: c)\nf = g |> flatten()\noutput(f)\n"));
    const std::vector<uint64_t> want = {0x96C9BFF6BB739341ULL, 0x15B91608B96898A7ULL, 0x8FA6B4A3A12865C9ULL,
                                        0x0FCF885A14E5CB0FULL};
    if (nested != want) Dump("nested", nested);
    CHECK(nested == want);
    CHECK(flat == nested);
}

TEST(fixed_random_values)
{
    const auto e = Run("p = points(4)\ns = p |> set_position(vec(random() * 1000, random(salt: 0x10) * 1000, 0))\noutput(s)\n");
    const double want[4][2] = {{833.363362535, 125.714377032},
                                {236.021498213, 335.714170465},
                                {843.841700680, 784.448861336},
                                {817.295946508, 512.300113549}};
    bool ok = e.size() == 4;
    for (size_t k = 0; ok && k < 4; k++)
        ok = std::fabs(e[k].pos[0] - want[k][0]) < 1e-6 && std::fabs(e[k].pos[1] - want[k][1]) < 1e-6;
    if (!ok)
        for (const auto& x : e) std::printf("  random {%.9f, %.9f},\n", x.pos[0], x.pos[1]);
    CHECK(ok);
}

TEST(fixed_weighted_random_picks)
{
    const auto e = Run("m = merge(layer(1), layer(2), layer(3))\ng = grid(count_x: 12, count_y: 1, geometry: m)\n"
                       "p = g |> pick(weighted_random(\"3 1 2\", seed: 7))\noutput(p)\n");
    std::string s;
    for (const auto& x : e) s += std::to_string(x.source + 1);
    if (s != "132311121111") std::printf("  weighted %s\n", s.c_str());
    CHECK(s == "132311121111");
}
