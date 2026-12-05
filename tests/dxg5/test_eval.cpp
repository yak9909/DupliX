// Task 3: evaluation (geometry nodes, fields evaluated over the geometry of the node they feed, ids).
#include <chrono>
#include <cmath>
#include <string>

#include "dxg5/edit.h"
#include "dxg5/eval.h"
#include "dxg5/graph.h"
#include "dxg5/lang.h"
#include "graph/eval.h"
#include "test.h"

using namespace dx5;

namespace {

struct B {
    Graph g;
    uint32_t Add(const char* type, const char* key = "") { return AddNode(g, type, key, 0, 0); }
    void Wire(uint32_t from, uint32_t to, const char* input, int output = 0) { g.Find(to)->In(input)->link = {from, output}; }
    void Set(uint32_t n, const char* input, Value v) { g.Find(n)->In(input)->value = v; }
};

EvalContext Ctx()
{
    EvalContext c;
    c.macro = [](int, double) { return 0.0; };
    c.intMacro = [](int, double) { return (int64_t)0; };
    return c;
}

// points(n) -> set_position(position + vec(0, sin(index * 0.3) * 20, 0)) -> output
B SinGraph(int n)
{
    B b;
    const uint32_t p = b.Add("points", "pts");
    b.Set(p, "count", Value::I(n));
    const uint32_t idx = b.Add("index"), k = b.Add("math_mul"), s = b.Add("math_sin"), a = b.Add("math_mul");
    b.Wire(idx, k, "a");
    b.Set(k, "b", Value::F(0.3));
    b.Wire(k, s, "a");
    b.Wire(s, a, "a");
    b.Set(a, "b", Value::F(20));
    const uint32_t v = b.Add("combine_xyz");
    b.Wire(a, v, "y");
    const uint32_t pos = b.Add("position"), add = b.Add("math_add");
    b.Wire(pos, add, "a");
    b.Wire(v, add, "b");
    const uint32_t sp = b.Add("set_position");
    b.Wire(p, sp, "geometry");
    b.Wire(add, sp, "position");
    const uint32_t o = b.Add("output", "out");
    b.Wire(sp, o, "geometry");
    return b;
}

}  // namespace

TEST(float3_macro_drives_spacing)
{
    B b;
    const uint32_t grid = b.Add("grid"), out = b.Add("output");
    b.Set(grid, "count_x", Value::I(2));
    b.Set(grid, "count_y", Value::I(2));
    const uint32_t axes = b.Add("separate_xyz");
    CHECK(LinkMacroK(b.g, axes, "vector", MacroKind::Float3, 2));
    b.Wire(axes, grid, "spacing_x", 0);
    b.Wire(axes, grid, "spacing_y", 1);
    b.Wire(grid, out, "geometry");
    EvalContext ctx;
    ctx.macro3 = [](int k, double) { return k == 2 ? Vec3{50, 60, 70} : Vec3{}; };
    const auto r = Evaluate(b.g, ctx);
    CHECK(r.elements.size() == 4 && r.warnings.empty());
    if (r.elements.size() == 4) {
        CHECK_NEAR(r.elements.back().pos[0] - r.elements.front().pos[0], 50, 1e-9);
        CHECK_NEAR(r.elements.back().pos[1] - r.elements.front().pos[1], 60, 1e-9);
    }
}

TEST(int_macros_drive_grid_counts)
{
    B b;
    const uint32_t grid = b.Add("grid"), out = b.Add("output");
    CHECK(LinkMacro(b.g, grid, "count_x", true, 2));
    CHECK(LinkMacro(b.g, grid, "count_y", true, 3));
    b.Wire(grid, out, "geometry");
    EvalContext ctx;
    ctx.intMacro = [](int k, double) { return k == 2 ? 3 : 2; };
    const auto r = Evaluate(b.g, ctx);
    CHECK(r.elements.size() == 6 && r.warnings.empty());
}

TEST(float3_macro_drives_rotation)
{
    B b;
    const uint32_t points = b.Add("points"), rotate = b.Add("set_rotation"), out = b.Add("output");
    b.Wire(points, rotate, "geometry");
    b.Wire(rotate, out, "geometry");
    CHECK(LinkMacroK(b.g, rotate, "rotation", MacroKind::Float3, 0));
    CHECK(!LinkMacroK(b.g, rotate, "rotation", MacroKind::Int, 0));
    EvalContext ctx;
    ctx.macro3 = [](int k, double) { return k == 0 ? Vec3{0, 90, 0} : Vec3{}; };
    const auto r = Evaluate(b.g, ctx);
    CHECK(r.elements.size() == 1 && r.warnings.empty());
    if (r.elements.size() != 1) return;
    const Rot expected = RotXYZ(0, 90, 0);
    for (int k = 0; k < 9; k++) CHECK_NEAR(r.elements[0].basis[k], expected.m[k], 1e-12);
}

TEST(vector_into_rotation)
{
    Graph g;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph("r = set_rotation(geometry: points(1), vec(0, 0, 90))\noutput(r)\n", Graph(), &g, &errors, &notes));
    const Node* rotation = g.FindKey("r");
    if (!rotation) return;
    const auto result = Evaluate(g, Ctx());
    CHECK(result.elements.size() == 1);
    const Rot expected = RotXYZ(0, 0, 90);
    if (result.elements.size() == 1)
        for (int i = 0; i < 9; ++i) CHECK_NEAR(result.elements[0].basis[i], expected.m[i], 1e-12);

    const uint32_t target = rotation->id;
    const uint32_t vector = AddNode(g, "combine_xyz", "angles", 0, 0);
    CHECK(SetConst(g, vector, "z", 90));
    CHECK(SetConst(g, target, "rotation.z", 0));
    CHECK(Connect(g, vector, 0, target, "rotation", nullptr));
    CHECK(g.Find(target)->In("rotation")->link.from == vector);
    const auto linked = Evaluate(g, Ctx());
    CHECK(linked.elements.size() == 1);
    if (linked.elements.size() == 1)
        for (int i = 0; i < 9; ++i) CHECK_NEAR(linked.elements[0].basis[i], expected.m[i], 1e-12);
}

TEST(float_not_into_rotation)
{
    CHECK(!TypeFits(Type::Float, Type::Rotation));
    CHECK(!TypeFits(Type::Int, Type::Rotation));
    B b;
    const uint32_t f = b.Add("macro");
    b.g.Find(f)->setting = 1;
    const uint32_t r = b.Add("set_rotation");
    CHECK(!Connect(b.g, f, 0, r, "rotation", nullptr));
    b.Wire(f, r, "rotation");
    CHECK(!LinkActive(b.g, *b.g.Find(r), 1));
}

TEST(rotation_parts_build_rot)
{
    B b;
    const uint32_t p = b.Add("points"), r = b.Add("set_rotation"), o = b.Add("output");
    const uint32_t f = b.Add("macro");
    b.g.Find(f)->setting = 1;
    b.Wire(p, r, "geometry");
    b.Wire(r, o, "geometry");
    CHECK(Connect(b.g, f, 0, r, "rotation.z", nullptr));
    CHECK(HasAdapter(*b.g.Find(r)->In("rotation")));
    EvalContext c = Ctx();
    c.macro = [](int, double) { return 45.0; };
    const auto result = Evaluate(b.g, c);
    CHECK(result.elements.size() == 1);
    const Rot expected = RotXYZ(0, 0, 45);
    if (result.elements.size() == 1)
        for (int i = 0; i < 9; ++i) CHECK_NEAR(result.elements[0].basis[i], expected.m[i], 1e-12);

    CHECK(SetConst(b.g, r, "rotation.x", 10));
    CHECK(SetConst(b.g, r, "rotation.y", 20));
    const std::string saved = Serialize(b.g);
    CHECK(saved.find("rotation const quat(") != std::string::npos);
    CHECK(saved.find("rotation.z link ") != std::string::npos);
    Graph loaded, fromCode;
    std::vector<Diag> errors, notes;
    CHECK(Parse(saved, &loaded));
    CHECK(Serialize(loaded) == saved);
    const std::string code = GraphToCode(b.g);
    CHECK(code.find("rotation: vec(10, 20, m1") != std::string::npos);
    CHECK(CodeToGraph(code, b.g, &fromCode, &errors, &notes));
    const Node* fromCodeRotation = fromCode.FindKey(b.g.Find(r)->key);
    CHECK(fromCodeRotation && HasAdapter(*fromCodeRotation->In("rotation")));
    const Rot expectedWithDefaults = RotXYZ(10, 20, 45);
    for (const Graph* g : {&b.g, &loaded, &fromCode}) {
        const auto withDefaults = Evaluate(*g, c);
        CHECK(withDefaults.elements.size() == 1);
        if (withDefaults.elements.size() == 1)
            for (int i = 0; i < 9; ++i) CHECK_NEAR(withDefaults.elements[0].basis[i], expectedWithDefaults.m[i], 1e-12);
    }

    CHECK(Disconnect(b.g, r, "rotation.z"));
    CHECK(SetConst(b.g, r, "rotation.z", 30));
    CHECK(Connect(b.g, f, 0, r, "rotation.z", nullptr));
    CHECK(SetConstText(b.g, r, "rotation.y", "90", nullptr));
    const Rot locked = RotXYZ(10, 90, 45);
    const auto atLock = Evaluate(b.g, c);
    CHECK(atLock.elements.size() == 1);
    if (atLock.elements.size() == 1)
        for (int i = 0; i < 9; ++i) CHECK_NEAR(atLock.elements[0].basis[i], locked.m[i], 1e-12);
    const std::string beforeRefusal = Serialize(b.g);
    CHECK(!SetConst(b.g, r, "rotation.y", 120));
    CHECK(Serialize(b.g) == beforeRefusal);
}

TEST(rotation_noncanonical_vec_keeps_whole_wire)
{
    EvalContext ctx = Ctx();
    ctx.macro = [](int, double) { return 10.0; };
    for (const Vec3 angles : {Vec3{10, 120, 0}, Vec3{10, 90, 30}}) {
        Graph g;
        const std::string code = "r = set_rotation(geometry: points(1), vec(m1, " + Num(angles.y) + ", " + Num(angles.z) + "))\noutput(r)\n";
        CHECK(CodeToGraph(code, Graph(), &g, nullptr, nullptr));
        const Node* output = g.OutputNode();
        const Node* node = output ? g.Find(output->In("geometry")->link.from) : nullptr;
        CHECK(node && node->type == "set_rotation");
        if (!node || node->type != "set_rotation") continue;
        const InputSlot& rotation = *node->In("rotation");
        CHECK(!HasAdapter(rotation));
        const Node* source = g.Find(rotation.link.from);
        CHECK(source && source->type == "expr");
        const auto result = Evaluate(g, ctx);
        CHECK(result.elements.size() == 1);
        const Rot expected = RotXYZ(angles.x, angles.y, angles.z);
        if (result.elements.size() == 1)
            for (int i = 0; i < 9; ++i) CHECK_NEAR(result.elements[0].basis[i], expected.m[i], 1e-12);
    }
}

TEST(rotation_rejects_named_axis_arguments)
{
    Graph g;
    std::vector<Diag> errors;
    CHECK(!CodeToGraph("r = set_rotation(geometry: points(1), rotation.x: m1)\noutput(r)\n",
                       Graph(), &g, &errors, nullptr));
    CHECK(!errors.empty() && errors[0].msg.find("found ':'") != std::string::npos);
}

TEST(rotation_vec_parts_at_gimbal_lock)
{
    Graph g;
    CHECK(CodeToGraph("r = set_rotation(geometry: points(1), vec(10, 90, m1))\noutput(r)\n",
                      Graph(), &g, nullptr, nullptr));
    const Node* output = g.OutputNode();
    const Node* r = output ? g.Find(output->In("geometry")->link.from) : nullptr;
    CHECK(r && r->type == "set_rotation" && HasAdapter(*r->In("rotation")));
    EvalContext ctx = Ctx();
    ctx.macro = [](int, double) { return 45.0; };
    const auto result = Evaluate(g, ctx);
    CHECK(result.elements.size() == 1);
    const Rot expected = RotXYZ(10, 90, 45);
    if (result.elements.size() == 1)
        for (int i = 0; i < 9; ++i) CHECK_NEAR(result.elements[0].basis[i], expected.m[i], 1e-12);
}

TEST(field_sin_index)
{
    B b = SinGraph(5);
    const dxg::EvalResult r = Evaluate(b.g, Ctx());
    CHECK(r.hasOutput);
    CHECK(r.elements.size() == 5);
    if (r.elements.size() == 5) {
        CHECK_NEAR(r.elements[3].pos[1], std::sin(0.9) * 20, 1e-12);
        CHECK_NEAR(r.elements[3].pos[0], 0, 0);
        CHECK(r.elements[3].index == 3);
    }
    CHECK_NEAR(r.copyScale, 1, 0);
}

TEST(field_context_differs)
{
    // one Index node feeds Set Opacity on a list of 3 and on a list of 5 (merged through the Output of each run)
    B b;
    const uint32_t p3 = b.Add("points", "a"), p5 = b.Add("points", "b");
    b.Set(p3, "count", Value::I(3));
    b.Set(p5, "count", Value::I(5));
    const uint32_t idx = b.Add("index"), div = b.Add("math_div");
    b.Wire(idx, div, "a");
    b.Set(div, "b", Value::F(10));
    const uint32_t s3 = b.Add("set_opacity"), s5 = b.Add("set_opacity");
    b.Wire(p3, s3, "geometry");
    b.Wire(p5, s5, "geometry");
    b.Wire(div, s3, "opacity");
    b.Wire(div, s5, "opacity");
    const uint32_t o = b.Add("output");
    b.Wire(s5, o, "geometry");
    dxg::EvalResult r = Evaluate(b.g, Ctx());
    CHECK(r.elements.size() == 5);
    if (r.elements.size() == 5) CHECK_NEAR(r.elements[4].opacity, 0.4, 1e-12);
    b.Wire(s3, o, "geometry");
    r = Evaluate(b.g, Ctx());
    CHECK(r.elements.size() == 3);
    if (r.elements.size() == 3) CHECK_NEAR(r.elements[2].opacity, 0.2, 1e-12);
}

TEST(selection_filters_elements)
{
    B b;
    const uint32_t p = b.Add("points");
    b.Set(p, "count", Value::I(4));
    const uint32_t idx = b.Add("index"), mod = b.Add("math_mod"), eq = b.Add("math_eq");
    b.Wire(idx, mod, "a");
    b.Set(mod, "b", Value::I(2));
    b.Wire(mod, eq, "a");
    b.Set(eq, "b", Value::I(0));
    const uint32_t sp = b.Add("set_position");
    b.Wire(p, sp, "geometry");
    b.Set(sp, "position", Value::V({7, 0, 0}));
    b.Wire(eq, sp, "selection");
    const uint32_t o = b.Add("output");
    b.Wire(sp, o, "geometry");
    const dxg::EvalResult r = Evaluate(b.g, Ctx());
    CHECK(r.elements.size() == 4);
    if (r.elements.size() == 4) {
        CHECK(r.elements[0].pos[0] == 7 && r.elements[1].pos[0] == 0 && r.elements[2].pos[0] == 7 && r.elements[3].pos[0] == 0);
    }
}

TEST(points_cap)
{
    B b;
    const uint32_t p = b.Add("points");
    const uint32_t m = b.Add("macro", "m1");
    b.g.Find(m)->setting = 1;
    b.Wire(m, p, "count");
    const uint32_t o = b.Add("output");
    b.Wire(p, o, "geometry");
    EvalContext c = Ctx();
    c.macro = [](int, double) { return 1e9; };
    const auto t0 = std::chrono::steady_clock::now();
    const dxg::EvalResult r = Evaluate(b.g, c);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(r.elements.size() == 100000);
    bool warned = false;
    for (const std::string& w : r.warnings) warned |= w == "cut to 100000 elements";
    CHECK(warned);
    CHECK(ms < 1000);
}

TEST(ids_from_key)
{
    B a, b, c;
    for (B* x : {&a, &b, &c}) {
        const uint32_t p = x->Add("points", x == &b ? "other" : "same");
        x->Set(p, "count", Value::I(3));
        const uint32_t o = x->Add("output");
        x->Wire(p, o, "geometry");
    }
    const auto ra = Evaluate(a.g, Ctx()), rb = Evaluate(b.g, Ctx()), rc = Evaluate(c.g, Ctx());
    CHECK(ra.elements.size() == 3 && rb.elements.size() == 3 && rc.elements.size() == 3);
    CHECK(ra.elements[1].id == rc.elements[1].id);
    CHECK(ra.elements[1].id != rb.elements[1].id);
    CHECK(ra.elements[0].id != ra.elements[1].id);
    CHECK(ra.elements[1].id == dxg::MixId(HashStr("same"), 1));
}

TEST(accumulate_and_at)
{
    B b;
    const uint32_t p = b.Add("points");
    b.Set(p, "count", Value::I(4));
    // x = accumulate(1) (1, 2, 3, 4)
    const uint32_t acc = b.Add("accumulate");
    b.Set(acc, "value", Value::F(1));
    const uint32_t v = b.Add("combine_xyz");
    b.Wire(acc, v, "x");
    const uint32_t s1 = b.Add("set_position");
    b.Wire(p, s1, "geometry");
    b.Wire(v, s1, "position");
    // y = at(s1, index - 1).position.x  (the one before; the first reads itself)
    const uint32_t idx = b.Add("index"), sub = b.Add("math_sub");
    b.Wire(idx, sub, "a");
    b.Set(sub, "b", Value::I(1));
    const uint32_t at = b.Add("at"), pos = b.Add("position"), sx = b.Add("separate_xyz");
    b.Wire(s1, at, "geometry");
    b.Wire(sub, at, "index");
    b.Wire(pos, at, "value");
    b.Wire(at, sx, "vector");
    const uint32_t pos2 = b.Add("position"), x2 = b.Add("separate_xyz"), v2 = b.Add("combine_xyz");
    b.Wire(pos2, x2, "vector");
    b.Wire(x2, v2, "x");
    b.Wire(sx, v2, "y");
    const uint32_t s2 = b.Add("set_position");
    b.Wire(s1, s2, "geometry");
    b.Wire(v2, s2, "position");
    const uint32_t o = b.Add("output");
    b.Wire(s2, o, "geometry");
    const auto r = Evaluate(b.g, Ctx());
    CHECK(r.elements.size() == 4);
    if (r.elements.size() == 4) {
        for (int k = 0; k < 4; k++) CHECK_NEAR(r.elements[k].pos[0], k + 1, 0);
        CHECK_NEAR(r.elements[0].pos[1], 1, 0);  // clamped to the first
        CHECK_NEAR(r.elements[1].pos[1], 1, 0);
        CHECK_NEAR(r.elements[3].pos[1], 3, 0);
    }
}

TEST(capture_rides_along)
{
    B b;
    const uint32_t p = b.Add("points");
    b.Set(p, "count", Value::I(4));
    // position.x = index; capture it; move all to 0; delete element 0; store the capture as x again
    const uint32_t idx = b.Add("index"), v = b.Add("combine_xyz");
    b.Wire(idx, v, "x");
    const uint32_t s1 = b.Add("set_position");
    b.Wire(p, s1, "geometry");
    b.Wire(v, s1, "position");
    const uint32_t cap = b.Add("capture", "old"), pos = b.Add("position");
    b.Wire(s1, cap, "geometry");
    b.Wire(pos, cap, "value");
    const uint32_t s2 = b.Add("set_position");
    b.Wire(cap, s2, "geometry");
    b.Set(s2, "position", Value::V({0, 0, 0}));
    const uint32_t idx2 = b.Add("index"), eq = b.Add("math_eq"), del = b.Add("delete");
    b.Wire(idx2, eq, "a");
    b.Set(eq, "b", Value::I(0));
    b.Wire(s2, del, "geometry");
    b.Wire(eq, del, "selection");
    const uint32_t s3 = b.Add("set_position");
    b.Wire(del, s3, "geometry");
    b.Wire(cap, s3, "position", 1);
    const uint32_t o = b.Add("output");
    b.Wire(s3, o, "geometry");
    const auto r = Evaluate(b.g, Ctx());
    CHECK(r.elements.size() == 3);
    if (r.elements.size() == 3) {
        CHECK_NEAR(r.elements[0].pos[0], 1, 0);
        CHECK_NEAR(r.elements[2].pos[0], 3, 0);
    }
}
