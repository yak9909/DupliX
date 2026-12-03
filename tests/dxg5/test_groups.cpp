// Task 7: the built-in groups: their code definitions and the C++ that stands in for them give the same elements;
// version 1 graphs make P1's elements.
#include <cmath>
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "graph/edit.h"
#include "graph/eval.h"
#include "graph/graph.h"
#include "test.h"

using namespace dx5;

namespace {

EvalContext Ctx(bool byDefinition, uint32_t layers = 0, int seed = 0)
{
    EvalContext c;
    c.macro = [](int k, double) { return k == 0 ? 4.0 : k == 1 ? 120.0 : k == 2 ? 100.0 : 0.0; };
    c.intMacro = [](int k, double) { return k == 0 ? (int64_t)3 : (int64_t)0; };
    c.groupsByDefinition = byDefinition;
    c.layersSet = layers;
    c.seed = seed;
    return c;
}

bool Read(const std::string& code, Graph* g)
{
    std::vector<Diag> errs, notes;
    if (CodeToGraph(code, Graph(), g, &errs, &notes)) return true;
    std::printf("  cannot read: %s (line %d)\n", errs.empty() ? "?" : errs[0].msg.c_str(), errs.empty() ? 0 : errs[0].pos.line);
    return false;
}

void Same(const std::string& code, uint32_t layers = 0, int seed = 0)
{
    Graph g;
    if (!Read(code, &g)) {
        CHECK(false);
        return;
    }
    const auto a = Evaluate(g, Ctx(true, layers, seed)), b = Evaluate(g, Ctx(false, layers, seed));
    for (const auto& w : a.warnings) std::printf("  definition warning: %s\n", w.c_str());
    for (const auto& w : b.warnings) std::printf("  native warning: %s\n", w.c_str());
    CHECK(a.warnings.empty() && b.warnings.empty());
    CHECK(a.elements.size() == b.elements.size());
    if (a.elements.size() != b.elements.size()) {
        std::printf("  %s: %zu vs %zu elements\n", code.c_str(), a.elements.size(), b.elements.size());
        return;
    }
    CHECK(!a.elements.empty());
    bool same = true;
    for (size_t k = 0; k < a.elements.size(); k++) {
        const dxg::Element &x = a.elements[k], &y = b.elements[k];
        bool s = x.id == y.id && x.source == y.source && std::fabs(x.opacity - y.opacity) <= 1e-9;
        for (int i = 0; i < 3; i++) s &= std::fabs(x.pos[i] - y.pos[i]) <= 1e-9 && std::fabs(x.scale[i] - y.scale[i]) <= 1e-9;
        for (int i = 0; i < 9; i++) s &= std::fabs(x.basis[i] - y.basis[i]) <= 1e-9;
        if (!s && same) {
            std::printf("  %s\n  element %zu: def pos %.9g %.9g %.9g src %d op %.6g / native pos %.9g %.9g %.9g src %d op %.6g\n", code.c_str(),
                        k, x.pos[0], x.pos[1], x.pos[2], x.source, x.opacity, y.pos[0], y.pos[1], y.pos[2], y.source, y.opacity);
        }
        same &= s;
    }
    CHECK(same);
}

}  // namespace

TEST(group_matches_native)
{
    Same("g = grid()\noutput(g)\n");
    Same("g = grid(cx: 4, cy: 3, cz: 2, sx: 30, sy: 45.5, sz: 7)\noutput(g)\n");
    Same("g = grid(cx: i1, cy: 1, sx: m2)\noutput(g)\n");
    Same("c = circle()\noutput(c)\n");
    Same("c = circle(count: 7, radius: 90, start_angle: 30, sweep: 180, align: 1)\noutput(c)\n");
    Same("c = circle(count: 1, sweep: -400, align: 1)\noutput(c)\n");
    Same("p = polar()\noutput(p)\n");
    Same("p = polar(rings: 4, count: 7, radius: 35.5, step: 60)\noutput(p)\n");
    Same("p = polar(rings: 1, count: 1, radius: 0)\noutput(p)\n");
    Same("p = point()\noutput(p)\n");
    Same("c = circle(count: 3)\np = point(count: 4, elm: c)\noutput(p)\n");
    Same("s = sphere()\noutput(s)\n");
    Same("s = sphere(rows: 3, cols: 5, radius: 77)\noutput(s)\n");
    Same("f = fibonacci()\noutput(f)\n");
    Same("f = fibonacci(count: 57, radius: 120, shape: 1)\noutput(f)\n");
    Same("f = fibonacci(count: 1, shape: 1)\noutput(f)\n");
    Same("l = line()\noutput(l)\n");
    Same("l = line(count: 5, length: 300, angle: 33)\noutput(l)\n");
    Same("l = line(count: 1)\noutput(l)\n");
    Same("g = grid(cx: 3, cy: 2)\nt = transform(g, position: vec(10, -20, 5), rotation_x: 10, rotation_y: 20, rotation_z: 30, scale: 150)\noutput(t)\n");
    Same("g = grid(cx: 3, cy: 2)\nt = transform(g, position: vec(1, 2, 3), rotation_z: 45, scale: 50, pivot: 1)\noutput(t)\n");
    Same("c = circle(count: 5, align: 1)\nm = modify(c, position: vec(0, 5, 0), rotation_z: 20, scale: -50, opacity: -30)\noutput(m)\n");
    Same("c = circle(count: 5)\nc = set_weight(c, index / 4)\nm = modify(c, position: vec(10, 0, 0), scale: 100, opacity: 50)\noutput(m)\n");
    // (Source is gone: Layer + Choose, tests/dxg5/test_choose.cpp)
}

TEST(transform_scale_xy)
{
    const NodeDef* def = FindDef("transform");
    const int scaleIndex = def ? def->Input("scale") : -1;
    CHECK(scaleIndex >= 0);
    if (scaleIndex < 0) return;
    const InputDef& input = def->inputs[scaleIndex];
    CHECK(input.type == Type::Vector && input.dims == 2 && InputLabel(input) == "Scale");
    CHECK(input.dflt.type == Type::Vector && input.dflt.v.x == 100 && input.dflt.v.y == 100 && input.dflt.v.z == 100);
    CHECK(def->inputs[def->Input("position")].dims == 3);

    const struct { const char* arg; double x, y, z; bool linked; } cases[] = {
        {"vec(200, 50, 100)", 200, 50, 100, false},
        {"50", 50, 50, 50, false},
        {"vec(m2, 50, 25)", 120, 50, 25, true},
    };
    for (const auto& [arg, x, y, z, linked] : cases) {
        Graph g;
        CHECK(Read(std::string("g = points(1)\nt = transform(g, scale: ") + arg + ")\noutput(t)\n", &g));
        Graph saved;
        CHECK(Parse(Serialize(g), &saved));
        const Node* t = saved.FindKey("t");
        const InputSlot* scale = t ? t->In("scale") : nullptr;
        CHECK(scale && scale->value.type == Type::Vector);
        if (!scale || scale->value.type != Type::Vector) continue;
        CHECK(!scale->part[0].from && !scale->part[1].from && !scale->part[2].from);
        CHECK((scale->link.from != 0) == linked);
        if (!linked) {
            CHECK(scale->value.v.x == x && scale->value.v.y == y && scale->value.v.z == z);
        }
        const auto r = Evaluate(saved, Ctx(false));
        CHECK(r.warnings.empty());
        CHECK(r.elements.size() == 1);
        if (r.elements.size() != 1) continue;
        const auto& s = r.elements[0].scale;
        CHECK(s[0] == x / 100 && s[1] == y / 100 && s[2] == 1);
    }
}

TEST(transform_scale_old_float)
{
    for (const char* data : {"DupliX graph 4\nrevision 1\nnextid 2\nnode 1 transform 0 0 t\nin 1 scale const f:50\n",
                             "DupliX graph 1\nnextid 2\nnode 1 Transform 0 0\nparam 1 scale 50\n"}) {
        Graph g;
        CHECK(Parse(data, &g));
        const Node* t = g.Find(1);
        const InputSlot* scale = t ? t->In("scale") : nullptr;
        CHECK(scale && scale->value.type == Type::Vector &&
              scale->value.v.x == 50 && scale->value.v.y == 50 && scale->value.v.z == 100);
    }
}

TEST(transform_group_matches_native)
{
    Same("g = grid(cx: 3, cy: 2, cz: 2)\nt = transform(g, position: vec(10, -20, 5), rotation_x: 10, rotation_y: 20, "
         "rotation_z: 30, scale: vec(200, 50, 25))\noutput(t)\n");
    Same("g = points(1)\nt = transform(g, scale: m2)\noutput(t)\n");
}

// P2 Task 1: Polar's places (ring r at radius + r * step, 12 o'clock first, clockwise)
TEST(group_polar_places)
{
    Graph g;
    CHECK(Read("p = polar(rings: 2, count: 4, radius: 10, step: 5)\noutput(p)\n", &g));
    const dxg::EvalResult r = Evaluate(g, Ctx(false));
    CHECK(r.elements.size() == 8);
    if (r.elements.size() == 8) {
        CHECK_NEAR(r.elements[0].pos[0], 0, 1e-9);
        CHECK_NEAR(r.elements[0].pos[1], -10, 1e-9);
        CHECK_NEAR(r.elements[5].pos[0], 15, 1e-9);  // ring 1, the second: 90 degrees
        CHECK_NEAR(r.elements[5].pos[1], 0, 1e-9);
    }
}

TEST(group_field_input)
{
    Graph g;
    CHECK(Read("c = circle(count: 36, radius: 100 + index * 5)\noutput(c)\n", &g));
    const auto r = Evaluate(g, Ctx(false));
    CHECK(r.elements.size() == 36 && r.warnings.empty());
    if (r.elements.size() == 36) {
        const double r0 = std::hypot(r.elements[0].pos[0], r.elements[0].pos[1]);
        const double r9 = std::hypot(r.elements[9].pos[0], r.elements[9].pos[1]);
        CHECK_NEAR(r0, 100, 1e-9);
        CHECK_NEAR(r9, 145, 1e-9);
    }
    // the attributes the groups keep can be read after them
    Graph h;
    CHECK(Read("g = grid(cx: 3, cy: 2)\ng = set_position(g, vec(ix * 10, iy * 100, u))\noutput(g)\n", &h));
    const auto s = Evaluate(h, Ctx(false));
    CHECK(s.elements.size() == 6);
    if (s.elements.size() == 6) {
        CHECK_NEAR(s.elements[5].pos[0], 20, 0);
        CHECK_NEAR(s.elements[5].pos[1], 100, 0);
        CHECK_NEAR(s.elements[5].pos[2], 1, 0);
    }
}

TEST(v1_graphs_same_elements)
{
    struct LegacyCase {
        dxg::Graph graph;
        double transformSizeXY = 1;
    };
    std::vector<LegacyCase> graphs;
    graphs.push_back({dxg::DefaultPreset().graph});
    graphs.push_back({dxg::CirclePreset().graph});
    {
        dxg::Graph g;
        const uint32_t c = dxg::AddNode(g, dxg::NodeType::Circle, 0, 0);
        const uint32_t t = dxg::AddNode(g, dxg::NodeType::Transform, 0, 0);
        const uint32_t m = dxg::AddNode(g, dxg::NodeType::Modify, 0, 0);
        const uint32_t o = dxg::AddNode(g, dxg::NodeType::Output, 0, 0);
        dxg::Connect(g, c, t, 0), dxg::Connect(g, t, m, 0), dxg::Connect(g, m, o, 0);
        dxg::SetValue(g, c, "count", 9), dxg::SetValue(g, c, "align", 1);
        dxg::SetValue(g, t, "posX", 30), dxg::SetValue(g, t, "rotZ", 25), dxg::SetValue(g, t, "scale", 80);
        dxg::LinkMacro(g, t, "posY", 1, 0.5);
        dxg::SetValue(g, m, "rotX", 15), dxg::SetValue(g, m, "opacity", -40);
        dxg::SetValue(g, o, "copyScale", 50);
        graphs.push_back({g, 0.8});  // Transform now scales copy size as well as the layout.
    }
    {
        dxg::Graph g;
        const uint32_t l = dxg::AddNode(g, dxg::NodeType::Line, 0, 0);
        const uint32_t s = dxg::AddNode(g, dxg::NodeType::Source, 0, 0);
        const uint32_t o = dxg::AddNode(g, dxg::NodeType::Output, 0, 0);
        dxg::Connect(g, l, s, 0), dxg::Connect(g, s, o, 0);
        // Sequential: the same order (a Source is a Layer and a Choose now; Random's order may differ, Rack design 4.2)
        dxg::SetValue(g, s, "first", 2), dxg::SetValue(g, s, "count", 4), dxg::SetValue(g, s, "assign", 0);
        graphs.push_back({g});
    }
    // the copies as drawn: the Copy Scale (v1's, removed from v5 on 11/30) folded into each element's scale
    auto drawn = [](dxg::EvalResult r, double transformSizeXY = 1) {
        for (dxg::Element& e : r.elements) {
            e.scale[0] *= transformSizeXY * r.copyScale;
            e.scale[1] *= transformSizeXY * r.copyScale;
            e.scale[2] *= r.copyScale;
        }
        r.copyScale = 1;
        return dxg::FormatElements(r);
    };
    for (const auto& [v1, transformSizeXY] : graphs) {
        dxg::EvalContext c1;
        c1.macro = [](int k, double) { return k == 0 ? 4.0 : k == 1 ? 120.0 : k == 2 ? 100.0 : 0.0; };
        c1.layersSet = 0x5E;
        c1.seed = 3;
        const std::string want = drawn(dxg::Evaluate(v1, c1), transformSizeXY);
        Graph g;
        std::string err;
        CHECK(Parse(dxg::Serialize(v1), &g, &err));
        const std::string got = drawn(Evaluate(g, Ctx(false, 0x5E, 3)));
        if (got != want) std::printf("--- want:\n%s--- got:\n%s", want.substr(0, 600).c_str(), got.substr(0, 600).c_str());
        CHECK(got == want);
    }
}

TEST(grid_count_int3_rounds)
{
    Graph g;
    CHECK(Read("counts = combine_xyz(2.6, 2.4, 1)\na = grid(count: counts)\noutput(a)\n", &g));
    const Node* a = g.FindKey("a");
    const InputSlot* count = a ? a->In("count") : nullptr;
    CHECK(count && count->value.type == Type::Int3);
    if (!count) return;
    const Node* source = g.Find(count->link.from);
    CHECK(source && OutputType(g, *source, count->link.output) == Type::Vector);
    for (bool byDefinition : {false, true}) {
        const auto result = Evaluate(g, Ctx(byDefinition));
        CHECK(result.warnings.empty() && result.elements.size() == 6);
    }

    const uint32_t grid = a->id;
    const uint32_t macro = AddNode(g, "macro", "size", 0, 0);
    g.Find(macro)->setting = 1;
    CHECK(Connect(g, macro, 0, grid, "count.x", nullptr));
    count = g.Find(grid)->In("count");
    CHECK(HasAdapter(*count));
    CHECK(Connect(g, macro, 0, grid, "count", nullptr));
    CHECK(count->link.from == macro && !HasAdapter(*count));
    for (bool byDefinition : {false, true}) {
        EvalContext context = Ctx(byDefinition);
        context.macro = [](int, double) { return 2.5; };
        const auto result = Evaluate(g, context);
        CHECK(result.warnings.empty() && result.elements.size() == 27);
    }
}

TEST(old_vector_word_reads)
{
    Graph g;
    CHECK(Parse("DupliX graph 4\nrevision 1\nnextid 3\n"
                "node 1 grid 0 0 a\nin 1 count const v:2.6,2.4,1\n"
                "node 2 output 0 0 out\nin 2 geometry link 1 0\n"
                "group old_vector 0\ngparam value vector 0 0 v:2.6,2.4,1\n"
                "gout value vector 0\nnextid 1\nend\n", &g));
    const UserGroup* old = FindUserGroup(g, "old_vector");
    CHECK(old && old->def.outputs[0].type == Type::Vector);
    CHECK(old && old->def.inputs[0].type == Type::Vector && old->def.inputs[0].dflt.v.x == 2.6);
    const Node* a = g.Find(1);
    const InputSlot* count = a ? a->In("count") : nullptr;
    CHECK(count && count->value.type == Type::Int3 && count->value.v.x == 3 &&
          count->value.v.y == 2 && count->value.v.z == 1);
    const auto result = Evaluate(g, Ctx(false));
    CHECK(result.warnings.empty() && result.elements.size() == 6);
}
