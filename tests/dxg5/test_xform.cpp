#include "dxg5/edit.h"
#include "dxg5/eval_internal.h"
#include "dxg5/lang.h"
#include "dxg5/xform.h"
#include "test.h"

#include <cmath>
#include <limits>

using namespace dx5;

namespace {

void CheckMatrix(const Mat4& actual, const Mat4& expected)
{
    for (int k = 0; k < 16; ++k) CHECK_NEAR(actual.m[k], expected.m[k], 1e-9);
}

}  // namespace

TEST(xform_affine_pivot)
{
    const Mat4 m = Affine({10, 0, 0}, RotXYZ(0, 0, 90), {2, 2, 2}, {1, 0, 0});
    const Vec3 p = Apply(m, {1, 0, 0});
    CHECK_NEAR(p.x, 10, 1e-9);
    CHECK_NEAR(p.y, 0, 1e-9);
    CHECK_NEAR(p.z, 0, 1e-9);
}

TEST(xform_decompose_round_trip)
{
    const Mat4 m = Affine({1, 2, 3}, RotXYZ(10, 20, 30), {2, -3, 0.5}, {});
    const Trsl t = Decompose(m);
    CHECK_NEAR(t.scale.x, -2, 1e-9);
    CHECK_NEAR(t.scale.y, 3, 1e-9);
    CHECK_NEAR(t.scale.z, 0.5, 1e-9);
    CHECK(!t.hasL && !t.singularShear);
    CheckMatrix(Compose(t), m);
}

TEST(xform_decompose_shear)
{
    const Mat4 m = Mul(Affine({}, RotXYZ(0, 0, 30), {2, 1, 1}, {}),
                      Affine({}, RotXYZ(0, 0, -30), {1, 1, 1}, {}));
    const Trsl t = Decompose(m);
    CHECK(t.hasL && !t.singularShear);
    CheckMatrix(Compose(t), m);
}

TEST(xform_decompose_singular)
{
    const Mat4 m = Affine({}, Rot{}, {1, 0, 1}, {});
    const Trsl t = Decompose(m);
    CHECK(!t.hasL && !t.singularShear);
    CHECK(t.scale.x == 1 && t.scale.y == 0 && t.scale.z == 1);
    CheckMatrix(Compose(t), m);
    CheckMatrix(Compose({{}, t.rotation, {1, 1, 1}}), Mat4{});

    const Mat4 sheared = Mul(m, Affine({}, RotXYZ(0, 0, 45), {1, 1, 1}, {}));
    const Trsl singular = Decompose(sheared);
    CHECK(singular.singularShear && !singular.hasL);
    CHECK(singular.scale.y == 0);
}

TEST(xform_pow_negative_singular)
{
    Mat4 out;
    CHECK(!Pow(Affine({}, Rot{}, {1, 0, 1}, {}), -1, &out));
    const Mat4 step = Affine({5, 0, 0}, Rot{}, {1, 1, 1}, {});
    CHECK(Pow(step, 3, &out));
    CHECK_NEAR(out.m[3], 15, 1e-9);
    CHECK(Pow(step, -3, &out));
    CHECK_NEAR(out.m[3], -15, 1e-9);
    CHECK(Pow(Mat4{}, INT64_MIN, &out));
    CheckMatrix(out, Mat4{});
}

TEST(xform_pow_rejects_overflow)
{
    const double large = std::numeric_limits<double>::max();
    const Mat4 m = Affine({}, Rot{}, {large, 1, 1}, {});
    Mat4 out = Affine({5, 0, 0}, Rot{}, {1, 1, 1}, {});
    const Mat4 original = out;
    CHECK(!Pow(m, 2, &out));
    CheckMatrix(out, original);

    const Mat4 half = Affine({}, Rot{}, {0.5, 1, 1}, {});
    CHECK(!Pow(half, -1024, &out));
    CheckMatrix(out, original);

    const Mat4 growing = Affine({}, Rot{}, {1e105, 1, 1}, {});
    CHECK(!Pow(growing, 3, &out));
    CheckMatrix(out, original);

    const Value args[] = {Value::X(growing), Value::I(3)};
    Value value;
    std::string error;
    CHECK(!MathOp("xform_pow", args, 2, &value, &error));
    CHECK(error == "cannot compute transform power");

    CHECK(Pow(m, 1, &out));
    CHECK(out.m[0] == large);
}

TEST(xform_editor_rejects_scalar_edits)
{
    Graph g;
    const uint32_t set = AddNode(g, "set_conv", "set", 0, 0);
    const uint32_t split = AddNode(g, "decompose", "split", 0, 0);
    const uint32_t affine = AddNode(g, "affine", "a", 0, 0);
    for (const uint32_t id : {set, split}) {
        const size_t nodes = g.nodes.size();
        CHECK(!SetConst(g, id, "conv", 2));
        CHECK(!SetConstText(g, id, "conv", "2", nullptr));
        CHECK(!Expose(g, id, "conv", nullptr));
        CHECK(LinkRefusal(g, id, "conv", Type::Float).find("Xform") != std::string::npos);
        CHECK(!LinkMacro(g, id, "conv", false, 0));
        CHECK(!LinkMacro(g, id, "conv", true, 0));
        CHECK(g.nodes.size() == nodes);
        CHECK(g.macros[0].name.empty() && g.intMacros[0].name.empty());
        CHECK(g.Find(id)->In("conv")->value.type == Type::Xform);
        CHECK(g.Find(id)->In("conv")->link.from == 0);
        CHECK(LinkRefusal(g, id, "conv", Type::Xform).empty());
        CHECK(Connect(g, affine, 0, id, "conv", nullptr));
    }
}

TEST(affine_ignores_inactive_rotation_wire)
{
    Graph g;
    const uint32_t scalar = AddNode(g, "macro", "scalar", 0, 0);
    const uint32_t integer = AddNode(g, "int_macro", "integer", 0, 0);
    const uint32_t decompose = AddNode(g, "decompose", "d", 0, 0);
    const uint32_t affine = AddNode(g, "affine", "a", 0, 0);
    g.Find(scalar)->setting = g.Find(integer)->setting = 1;
    Node* node = g.Find(affine);
    InputSlot* rotation = node->In("rotation");
    rotation->value = Value::R(QuatXYZ(10, 20, 30));
    const auto expected = Affine({}, RotXYZ(10, 20, 30), {1, 1, 1}, {});
    const EvalContext ctx;
    const auto geometry = std::make_shared<Geometry>(MakePoints(1));
    for (const Link wire : {Link{scalar, 0}, Link{integer, 0}, Link{decompose, 3}}) {
        rotation->link = {};
        CHECK(!Connect(g, wire.from, wire.output, affine, "rotation", nullptr));
        rotation->link = wire;  // an invalid wire already present in the graph
        CHECK(!LinkActive(g, *node, int(rotation - node->inputs.data())));
        dxg::EvalResult result;
        Evaluator eval(g, ctx, result);
        const Column field = eval.Field(affine, 0, geometry);
        CHECK(field.type == Type::Xform && field.size() == 1);
        CheckMatrix(AsXform(field.Get(0)), expected);
        CHECK(result.warnings.empty());
    }
}

TEST(xform_set_conv_then_read)
{
    const std::string code =
        "a = affine(position: vec(1, 2, 3), rotation: rot(0, 0, 45))\n"
        "s = set_conv(geometry: points(1), conv: a)\n"
        "p = xform_apply(conv(), vec(2, 0, 0))\n"
        "g = s |> set_position(position: p)\n"
        "output(g)\n";
    Graph graph;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, Graph{}, &graph, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    if (!graph.OutputNode()) return;
    const Mat4 expected = Affine({1, 2, 3}, RotXYZ(0, 0, 45), {1, 1, 1}, {});
    const Node* set = graph.FindKey("s_set_conv");  // a chain (points nested in its geometry): v5 20.5.2
    CHECK(set != nullptr);
    if (!set) return;
    const uint32_t setId = set->id;
    const uint32_t conv = AddNode(graph, "conv", "read_conv", 0, 0);
    const EvalContext ctx;
    dxg::EvalResult result;
    Evaluator ev(graph, ctx, result);
    const GeoPtr geometry = ev.Geo(setId, 0);
    const Column read = ev.Field(conv, 0, geometry);
    CHECK(read.type == Type::Xform && read.size() == 1);
    CheckMatrix(AsXform(read.Get(0)), expected);

    const Vec3 point = Apply(expected, {2, 0, 0});
    auto checkOutput = [&](const Graph& g) {
        const auto r = Evaluate(g, ctx);
        CHECK(r.warnings.empty() && r.elements.size() == 1);
        if (r.elements.size() != 1) return;
        CHECK_NEAR(r.elements[0].pos[0], point.x, 1e-9);
        CHECK_NEAR(r.elements[0].pos[1], point.y, 1e-9);
        CHECK_NEAR(r.elements[0].pos[2], point.z, 1e-9);
    };
    checkOutput(graph);
    Graph saved, printed;
    CHECK(Parse(Serialize(graph), &saved));
    checkOutput(saved);
    CHECK(CodeToGraph(GraphToCode(graph), graph, &printed, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    checkOutput(printed);
}

TEST(xform_shear_reaches_output)
{
    Graph g;
    const std::string code =
        "a = affine(rotation: rot(0, 0, 30), scale: vec(2, 1, 1))\n"
        "b = affine(rotation: rot(0, 0, -30))\n"
        "m = xform_mul(a, b)\n"
        "d = decompose(m)\n"
        "p = points(1, geometry: points(1))\n"
        "s = p |> set_conv(conv: m)\n"
        "t = s |> set_rotation(rotation: d.rotation)\n"
        "trs = affine(position: d.position, rotation: d.rotation, scale: d.scale)\n"
        "u = set_conv(geometry: points(1), conv: xform_mul(trs, d.L))\n"
        "output(merge(t, u))\n";
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, Graph{}, &g, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    const Mat4 expected = Mul(Affine({}, RotXYZ(0, 0, 30), {2, 1, 1}, {}),
                             Affine({}, RotXYZ(0, 0, -30), {1, 1, 1}, {}));
    auto checkOutput = [&](const Graph& graph) {
        const auto result = Evaluate(graph, {});
        CHECK(result.elements.size() == 2 && result.warnings.empty());
        for (const auto& entry : result.elements)
            for (int i = 0; i < 9; ++i)
                CHECK_NEAR(entry.basis[i] * entry.scale[i % 3], expected.m[(i / 3) * 4 + i % 3], 1e-9);
    };
    checkOutput(g);
    Graph printed;
    CHECK(CodeToGraph(GraphToCode(g), g, &printed, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    checkOutput(printed);
}

TEST(xform_one_level_shear_to_output)
{
    const std::string code =
        "a = affine(position: vec(1, 2, 3), rotation: rot(0, 0, 30), scale: vec(2, 1, 1))\n"
        "b = affine(rotation: rot(0, 0, -30))\n"
        "m = xform_mul(a, b)\n"
        "s = set_conv(geometry: points(1), conv: m)\n"
        "output(s)\n";
    Graph graph;
    std::vector<Diag> errors, notes;
    const bool parsed = CodeToGraph(code, Graph{}, &graph, &errors, &notes);
    CHECK(parsed);
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    if (!parsed) return;

    const auto result = Evaluate(graph, {});
    CHECK(result.warnings.empty());
    CHECK(result.elements.size() == 1);
    if (result.elements.size() != 1) return;

    const Mat4 expected = Mul(Affine({1, 2, 3}, RotXYZ(0, 0, 30), {2, 1, 1}, {}),
                             Affine({}, RotXYZ(0, 0, -30), {1, 1, 1}, {}));
    const auto& entry = result.elements[0];
    for (int row = 0; row < 3; ++row) {
        CHECK_NEAR(entry.pos[row], expected.m[row * 4 + 3], 1e-9);
        CHECK_NEAR(entry.scale[row], 1, 1e-9);
        for (int col = 0; col < 3; ++col)
            CHECK_NEAR(entry.basis[row * 3 + col], expected.m[row * 4 + col], 1e-9);
    }
}

namespace {

dxg::EvalResult EvaluateCode(const std::string& code)
{
    Graph graph;
    std::vector<Diag> errors, notes;
    const bool parsed = CodeToGraph(code, Graph{}, &graph, &errors, &notes);
    CHECK(parsed);
    for (const auto& e : errors) std::printf("error: %s\n", e.msg.c_str());
    if (!parsed)
        for (const auto& e : notes) std::printf("note: %s\n", e.msg.c_str());
    return Evaluate(graph, {});
}

bool HasWarning(const dxg::EvalResult& r, const std::string& part)
{
    for (const auto& w : r.warnings)
        if (w.find(part) != std::string::npos) return true;
    return false;
}

}  // namespace

TEST(repeat_turtle)
{
    const auto result = EvaluateCode(
        "r = repeat(count: 4, step: affine(position: vec(10, 0, 0), rotation: rot(0, 0, 90)))\n"
        "output(r)\n");
    CHECK(result.warnings.empty());
    CHECK(result.elements.size() == 4);
    if (result.elements.size() != 4) return;
    const double want[4][3] = {{0, 0, 0}, {10, 0, 0}, {10, 10, 0}, {0, 10, 0}};
    for (int i = 0; i < 4; ++i)
        for (int a = 0; a < 3; ++a) CHECK_NEAR(result.elements[i].pos[a], want[i][a], 1e-9);
    const Rot half = RotXYZ(0, 0, 180);
    for (int k = 0; k < 9; ++k) CHECK_NEAR(result.elements[2].basis[k], half.m[k], 1e-9);
}

TEST(repeat_singular_negative_power)
{
    const auto result = EvaluateCode(
        "r = repeat(count: 3, offset: -1, step: affine(position: vec(10, 0, 0), scale: vec(1, 0, 1)))\n"
        "output(r)\n");
    CHECK(HasWarning(result, "has no inverse"));
    CHECK(result.elements.size() == 2);
    if (result.elements.size() != 2) return;
    const double want[2][3] = {{0, 0, 0}, {10, 0, 0}};
    for (int i = 0; i < 2; ++i)
        for (int a = 0; a < 3; ++a) {
            CHECK(std::isfinite(result.elements[i].pos[a]));
            CHECK_NEAR(result.elements[i].pos[a], want[i][a], 1e-9);
        }
}

TEST(affine_varies_only_with_its_inputs)
{
    Graph graph;
    std::vector<Diag> errors, notes;
    CHECK(!CodeToGraph("r = repeat(count: 2, step: affine(position: position))\noutput(r)\n", Graph{}, &graph, &errors, &notes));
    CHECK(!errors.empty() && errors.front().msg.find("cannot vary per element") != std::string::npos);

    Graph g;
    const uint32_t aff = AddNodeAt(g, "affine", 0, 0);
    const uint32_t pos = AddNodeAt(g, "position", 0, 0);
    const uint32_t rep = AddNodeAt(g, "repeat", 0, 0);
    CHECK(!IsField(g, aff, 0));
    std::string why;
    CHECK(Connect(g, aff, 0, rep, "step", &why));
    g.Find(rep)->In("step")->link = {};
    CHECK(Connect(g, pos, 0, aff, "position", &why));
    CHECK(IsField(g, aff, 0));
    CHECK(!Connect(g, aff, 0, rep, "step", &why));
}

TEST(xform_group_default_round_trip)
{
    const std::string code =
        "group apply_xform(geometry: geometry, transform: xform) {\n"
        "  g = geometry |> set_conv(conv: transform)\n"
        "  return g\n"
        "}\n"
        "g = apply_xform(geometry: points(1))\n"
        "output(g)\n";
    Graph graph, printed;
    std::vector<Diag> errors, notes;
    CHECK(CodeToGraph(code, Graph{}, &graph, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    CHECK(CodeToGraph(GraphToCode(graph), graph, &printed, &errors, &notes));
    if (!errors.empty()) std::printf("%s\n", errors.front().msg.c_str());
    const auto result = Evaluate(printed, {});
    CHECK(result.warnings.empty() && result.elements.size() == 1);
}
