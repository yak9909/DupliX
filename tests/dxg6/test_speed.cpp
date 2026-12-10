// Plan E Task 11, plan E2: how long a typical graph takes (design 03 "速さの目安"); the mixed one is a gate.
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
    // plan E2: the shortest of 10 against about 2 times what the speed work reached (62-74 ms on 12/11, Task 7 took it to
    // about 0.6 of that measured side by side; the runs vary by up to 2 times on this machine, more when other programs
    // are busy); design 03's 10 ms is not reached (the report in the plan's ledger)
    CHECK(ms.front() < 150);
}

// plan E2: each kind of unit alone, 20 of them on 10 000 elements (the median of 5; printed for the report)
TEST(speed_per_unit)
{
    const char* units[] = {"@{ @y = 1 }", "@{ @y = @y + 1 }", "@{ @y = @y + sin(@index * 0.1) * 10 }",
                           "move(position: vec(1, 2, 0))", "fade(opacity: 90)", "rotate(rotation: vec(0, 0, 30))",
                           "rotate(rotation: vec(0, 0, @index % 360))"};
    for (const char* u : units) {
        std::string code = "grid(count_x: 100, count_y: 100)";
        for (int k = 0; k < 20; k++) code += std::string("\n  |> ") + u;
        const Graph g = Read(code + ";");
        std::vector<double> ms;
        for (int run = 0; run < 5; run++) {
            const auto t0 = std::chrono::steady_clock::now();
            Evaluate(g, TestCtx());
            ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        }
        std::sort(ms.begin(), ms.end());
        std::printf("  20 x %s: %.1f ms (%.2f ms each)\n", u, ms[2], ms[2] / 20);
    }
}
