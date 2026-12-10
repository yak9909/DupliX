// Plan E2 (speed): every element of these graphs, bit for bit, as the core gave them before the speed work. Making the
// evaluation faster must not change one bit (the drawing must match exactly).
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <string>

#include "dxg6/eval.h"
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
    struct Case {
        std::string code;
        uint64_t want;
    };
    const Case cases[] = {
        {SpeedGraph(), 0x6bf924aafe527e10ull},
        {"grid(count_x: 7, count_y: 5) |> rotate(rotation: vec(10 + @index, 20, 30 * @u));", 0x49369e6c8cf7a74dull},
        {"grid(count_x: 7, count_y: 5) |> rotate(rotation: vec(10, @index * 7, 30), local: true);", 0xe910b85e9a649858ull},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> map(rotate(rotation: vec(0, 0, @index * 15)));", 0xd382dbc64b9c4d79ull},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> scale(scale: vec(50, 200, 100));", 0x545391a44e438105ull},
        {"circle(count: 6) |> grid(count_x: 3, count_y: 2) |> map(scale(scale: vec(150, 80, 100), local: true));", 0x4800cc9eeae33f85ull},
        {"grid(count_x: 9, count_y: 9) |> @{ @x = @x + random(seed: 3) * 50; @opacity = random() ; @scale = vec(1, 2, 3) * random(seed: 5) };", 0xa1320e3d4fc30f8aull},
        {"merge(layer[0], layer[1], layer[2]) |> grid(count_x: 12, count_y: 1) |> pick(weighted_random(\"3 1 2\", seed: 7));", 0x9245f6bb69e7f25cull},
        {"grid(count_x: 4, count_y: 4) |> move(position: vec(@x * 0.5, sin(@y), 3)) |> fade(opacity: 50 + @index) |> orbit(rotation: vec(10, 20, 30)) |> align_outward();", 0xb816ef9c25315b99ull},
        {"points(3) |> iterate(count: 3, map(level: leaves, circle(count: 3, radius: 10 + @iteration * 5) |> rotate(rotation: vec(0, @index * 9, 0))));", 0x02848f47f9f65ab2ull},
    };
    for (const Case& c : cases) {
        const Graph g = Read(c.code);
        const uint64_t h = HashOf(Evaluate(g, TestCtx()));
        if (h != c.want) std::printf("  golden 0x%016" PRIx64 "ull: %s\n", h, c.code.substr(0, 60).c_str());
        CHECK(h == c.want);
    }
}
