#include <string>
#include <utility>
#include <vector>

#include "dxg5/eval.h"
#include "dxg5/lang.h"
#include "test.h"

using namespace dx5;

namespace {

const std::string kTwoLayers = "c = merge#c(layer(1), layer(2))\n";
const std::string kCentreAndRing =
    "a = merge#a(c |> points(1), c |> circle(count: 3))\n";
const std::string kRings = "p = c |> circle#inner(count: 3) |> circle#outer(count: 4)\n";
constexpr const char* kAlternatingRings = "1 1 1 2 2 2 1 1 1 2 2 2";
constexpr const char* kCentreAndRingSources = "1 2 2 1 1 2 2 1 1 2 2 1 1 2 2 1";

std::vector<dxg::Element> Scene(const std::string& code)
{
    Graph g;
    std::vector<Diag> errors, notes;
    const bool read = CodeToGraph(code, Graph{}, &g, &errors, &notes);
    if (!read)
        for (const auto& d : errors) std::printf("  cannot read: %s (line %d)\n", d.msg.c_str(), d.pos.line);
    CHECK(read);
    if (!read) return {};
    EvalContext ctx;
    ctx.layersSet = 0xff;
    auto result = Evaluate(g, ctx);
    for (const auto& w : result.warnings) std::printf("  evaluation warning: %s\n", w.c_str());
    CHECK(result.warnings.empty());
    return std::move(result.elements);
}

void CheckSources(const std::vector<dxg::Element>& scene, const std::string& expected)
{
    std::string actual;
    for (const auto& e : scene) actual += (actual.empty() ? "" : " ") + std::to_string(e.source + 1);
    if (actual != expected) std::printf("  sources: %s, want %s\n", actual.c_str(), expected.c_str());
    CHECK(actual == expected);
}

}  // namespace

TEST(figure_1)
{
    CheckSources(Scene(kTwoLayers + "g = c |> circle(count: 8) |> pick(index % 2)\noutput(g)\n"),
                 "1 2 1 2 1 2 1 2");
}

TEST(figure_2)
{
    CheckSources(Scene(kTwoLayers + "g = c |> circle(count: 3) |> pick(index == 2) |> circle(count: 4)\noutput(g)\n"),
                 "1 1 2 1 1 2 1 1 2 1 1 2");
}

TEST(figure_4)
{
    CheckSources(Scene(kTwoLayers + kCentreAndRing +
                       "g = a |> pick((index + 1) % 4 >= 2) |> circle#outer(count: 4)\noutput(g)\n"),
                 kCentreAndRingSources);
}

TEST(figure_4_from)
{
    const auto pickedFirst = Scene(kTwoLayers + kCentreAndRing +
                                   "g = a |> pick((index + 1) % 4 >= 2) |> circle#outer(count: 4)\noutput(g)\n");
    const auto pickedLast = Scene(kTwoLayers + kCentreAndRing +
                                  "g = a |> circle#outer(count: 4) |> pick((index(level: a) + 1) % 4 >= 2, from: c)\n"
                                  "output(g)\n");
    CheckSources(pickedLast, kCentreAndRingSources);
    CHECK(pickedFirst.size() == pickedLast.size());
    if (pickedFirst.size() != pickedLast.size()) return;
    for (size_t i = 0; i < pickedFirst.size(); ++i) {
        CHECK(pickedFirst[i].id == pickedLast[i].id);
        CHECK(pickedFirst[i].source == pickedLast[i].source);
    }
}

TEST(figure_5_level)
{
    CheckSources(Scene(kTwoLayers + kRings + "g = p |> pick(index(level: outer) % 2, level: inner)\noutput(g)\n"),
                 kAlternatingRings);
}

TEST(figure_5_from)
{
    CheckSources(Scene(kTwoLayers + kRings + "g = p |> pick(index(level: outer) % 2, from: c)\noutput(g)\n"),
                 kAlternatingRings);
}

TEST(figure_5_flatten)
{
    CheckSources(Scene(kTwoLayers + kRings + "g = p |> flatten(levels: outer..inner) |> pick(index % 6 >= 3)\noutput(g)\n"),
                 kAlternatingRings);
}

TEST(figure_3)
{
    CheckSources(Scene("c = merge#c(layer(1), layer(2), layer(3))\n" + kCentreAndRing +
                       "g = a |> circle#outer(count: 4) "
                       "|> pick(index(level: a) == 0 ? 2 : "
                       "((index(level: outer) % 2 == 0) == (index(level: a) <= 2) ? 0 : 1), from: c)\noutput(g)\n"),
                 "3 1 1 2 3 2 2 1 3 1 1 2 3 2 2 1");
}
