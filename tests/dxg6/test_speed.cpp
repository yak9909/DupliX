// Plan E Task 11: how long a typical graph takes (design 03 "速さの目安" is to be checked; not a pass / fail).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "dxg6/eval.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

TEST(speed_grid_with_twenty_units)
{
    // a 100 x 100 grid and 20 units: @{ }, Rotate, Move and Fade in turn
    std::string code = "grid(count_x: 100, count_y: 100)";
    const char* units[] = {"@{ @y = @y + sin(@index * 0.1) * 10 }", "rotate(rotation: vec(0, 0, @index % 360))",
                           "move(position: vec(1, 2, 0))", "fade(opacity: 90)"};
    for (int k = 0; k < 20; k++) code += std::string("\n  |> ") + units[k % 4];
    code += ";";
    const Graph g = Read(code);
    std::vector<double> ms;
    size_t count = 0;
    for (int run = 0; run < 10; run++) {
        const auto t0 = std::chrono::steady_clock::now();
        const dxg::EvalResult r = Evaluate(g, TestCtx());
        ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        count = r.elements.size();
    }
    std::sort(ms.begin(), ms.end());
    std::printf("  100 x 100 grid + 20 units: median %.1f ms (min %.1f, max %.1f)\n", ms[5], ms.front(), ms.back());
    CHECK(count == 10000);
}
