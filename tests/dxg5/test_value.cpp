// Task 1: types, values, the geometry and the node table.
#include "dxg5/geometry.h"
#include "dxg5/graph.h"
#include "dxg5/nodes.h"
#include "dxg5/value.h"
#include "graph/eval.h"
#include "test.h"

using namespace dx5;

TEST(value_rot_matches_ae_order)
{
    double v1[9];
    dxg::RotationXYZ(10, 20, 30, v1);
    const Rot r = RotXYZ(10, 20, 30);
    for (int i = 0; i < 9; i++) CHECK_NEAR(r.m[i], v1[i], 1e-12);
    const Vec3 y = RotXYZ(0, 0, 90) * Vec3{1, 0, 0};
    CHECK_NEAR(y.x, 0, 1e-12);
    CHECK_NEAR(y.y, 1, 1e-12);
    CHECK_NEAR(y.z, 0, 1e-12);
    const Rot a = RotXYZ(0, 0, 30), b = RotXYZ(0, 0, 60);
    const Rot c = a * b, d = RotXYZ(0, 0, 90);
    for (int i = 0; i < 9; i++) CHECK_NEAR(c.m[i], d.m[i], 1e-12);
    const Rot e = Inverse(d) * d;
    for (int i = 0; i < 9; i++) CHECK_NEAR(e.m[i], (i % 4 == 0) ? 1 : 0, 1e-12);
}

TEST(value_convert)
{
    Value out;
    CHECK(Convert(Value::I(3), Type::Float, &out) && out.type == Type::Float && out.f == 3);
    CHECK(Convert(Value::F(2.5), Type::Int, &out) && out.i == 3);
    CHECK(Convert(Value::F(-2.5), Type::Int, &out) && out.i == -3);
    CHECK(Convert(Value::B(true), Type::Float, &out) && out.f == 1);
    CHECK(Convert(Value::F(2), Type::Vector, &out) && out.v.x == 2 && out.v.y == 2 && out.v.z == 2);
    CHECK(!Convert(Value::V({1, 2, 3}), Type::Float, &out));
    CHECK(AsInt(Value::F(1.49)) == 1);
    CHECK(AsFloat(Value::I(-7)) == -7);
}

TEST(points_defaults)
{
    const Geometry g = MakePoints(3);
    CHECK(g.count == 3);
    CHECK(g.id.size() == 3);
    const Column& vis = g.attrs.at("visible");
    CHECK(vis.type == Type::Bool && vis.i.size() == 3 && vis.i[2] == 1);
    CHECK(g.attrs.at("source").i[0] == kSourceUnset);  // unset: read and drawn as -1 (v5 20.3.2)
    CHECK(ReadBuiltin(g, "source").i[0] == -1);
    CHECK_NEAR(g.attrs.at("q").f[0], 0, 0);
    CHECK_NEAR(g.attrs.at("q").f[1], 0.5, 0);
    CHECK_NEAR(g.attrs.at("q").f[2], 1, 0);
    CHECK(g.attrs.at("s").i[2] == 2);
    CHECK(g.attrs.at("scale").v[1].x == 1);
    CHECK(g.attrs.at("rotation").r[0].m[4] == 1);
}

TEST(defs_have_points_and_set_position)
{
    const NodeDef* p = FindDef("points");
    CHECK(p != nullptr);
    if (p) {
        CHECK(p->inputs.size() == 2);
        CHECK(p->inputs[0].name == "count" && p->inputs[0].structural && p->inputs[0].type == Type::Int);
        CHECK(p->inputs[1].name == "elm" && p->inputs[1].type == Type::Geometry);
        CHECK(p->outputs.size() == 1 && p->outputs[0].type == Type::Geometry);
    }
    const NodeDef* s = FindDef("set_position");
    CHECK(s != nullptr);
    if (s) {
        CHECK(s->inputs.size() == 3);
        CHECK(s->inputs[0].name == "geometry" && s->inputs[0].type == Type::Geometry);
        CHECK(s->inputs[1].name == "position" && s->inputs[1].field && s->inputs[1].type == Type::Vector);
        CHECK(s->inputs[2].name == "selection" && s->inputs[2].field && s->inputs[2].type == Type::Bool && s->inputs[2].dflt.b());
    }
    CHECK(FindDef("nope") == nullptr);
    CHECK(FindDef("math_add") != nullptr);
    CHECK(FindDef("bounds") && FindDef("bounds")->outputs.size() == 3);
}

TEST(int3_converts)
{
    Value out;
    CHECK(Convert(Value::V({2.5, -2.5, 1.4}), Type::Int3, &out));
    CHECK(out.type == Type::Int3 && out.v.x == 3 && out.v.y == -3 && out.v.z == 1);
    CHECK(Convert(Value::I(4), Type::Int3, &out));
    CHECK(out.type == Type::Int3 && out.v.x == 4 && out.v.y == 4 && out.v.z == 4);
    CHECK(Convert(Value::F(-2.5), Type::Int3, &out));
    CHECK(out.type == Type::Int3 && out.v.x == -3 && out.v.y == -3 && out.v.z == -3);
    CHECK(Convert(Value::B(true), Type::Int3, &out));
    CHECK(out.type == Type::Int3 && out.v.x == 1 && out.v.y == 1 && out.v.z == 1);
    CHECK(Convert(Value::I3(1, 2, 3), Type::Vector, &out));
    CHECK(out.type == Type::Vector && out.v.x == 1 && out.v.y == 2 && out.v.z == 3);
    CHECK(!Convert(Value::I3(1, 2, 3), Type::Int, &out));
    CHECK(!Convert(Value::I3(1, 2, 3), Type::Float, &out));
}

TEST(int3_fits)
{
    CHECK(TypeFits(Type::Int3, Type::Vector));
    CHECK(TypeFits(Type::Vector, Type::Int3));
    CHECK(TypeFits(Type::Int, Type::Int3));
    CHECK(TypeFits(Type::Float, Type::Int3));
    CHECK(TypeFits(Type::Bool, Type::Int3));
    CHECK(!TypeFits(Type::Int3, Type::Int));
    CHECK(!TypeFits(Type::Int3, Type::Float));
}

TEST(type_words_float3_int3)
{
    CHECK(std::string(TypeWord(Type::Vector)) == "float3");
    CHECK(std::string(TypeWord(Type::Int3)) == "int3");
    CHECK(WordType("float3") == Type::Vector);
    CHECK(WordType("int3") == Type::Int3);
}

TEST(quat_matches_rotxyz)
{
    for (int i = 0; i < 50; ++i) {
        const double x = 13 * i - 360, y = 7 * i - 175, z = 280 - 11 * i;
        const Rot expected = RotXYZ(x, y, z);
        const Rot actual = ToRot(QuatXYZ(x, y, z));
        for (int j = 0; j < 9; ++j) CHECK_NEAR(actual.m[j], expected.m[j], 1e-12);
    }
}

TEST(quat_rot_round_trip)
{
    const Quat rotations[] = {Quat{}, QuatXYZ(180, 0, 0), QuatXYZ(0, 180, 0), QuatXYZ(0, 0, 180),
                              QuatXYZ(50, 90, -40), QuatXYZ(25, -60, 121)};
    for (const Quat& q : rotations) CHECK(SameRotation(ToQuat(ToRot(q)), q, 1e-12));
}

TEST(vector_converts_to_rotation)
{
    Value out;
    CHECK(TypeFits(Type::Vector, Type::Rotation));
    CHECK(Convert(Value::V({10, 20, 30}), Type::Rotation, &out));
    CHECK(out.type == Type::Rotation);
    const Rot actual = ToRot(out.q);
    const Rot expected = RotXYZ(10, 20, 30);
    for (int i = 0; i < 9; ++i) CHECK_NEAR(actual.m[i], expected.m[i], 1e-12);
}

TEST(rotation_euler_display)
{
    const Value rotation = Value::R(QuatXYZ(10, 20, 30));
    CHECK_NEAR(AsFloat(XYZComponent(rotation, 0)), 10, 1e-9);
    CHECK_NEAR(AsFloat(XYZComponent(rotation, 1)), 20, 1e-9);
    CHECK_NEAR(AsFloat(XYZComponent(rotation, 2)), 30, 1e-9);

    const Vec3 flipped = XYZComponents(Value::R(QuatXYZ(10, 120, 30)));
    CHECK_NEAR(flipped.x, -170, 1e-9);
    CHECK_NEAR(flipped.y, 60, 1e-9);
    CHECK_NEAR(flipped.z, -150, 1e-9);
    const Vec3 wrapped = XYZComponents(Value::R(QuatXYZ(190, 20, 30)));
    CHECK_NEAR(wrapped.x, -170, 1e-9);
    CHECK_NEAR(wrapped.y, 20, 1e-9);
    CHECK_NEAR(wrapped.z, 30, 1e-9);

    for (const double y : {-90.0, 90.0}) {
        const Value locked = Value::R(QuatXYZ(10, y, 30));
        const double x = AsFloat(XYZComponent(locked, 0));
        const double displayedY = AsFloat(XYZComponent(locked, 1));
        const double z = AsFloat(XYZComponent(locked, 2));
        CHECK_NEAR(displayedY, y, 1e-9);
        CHECK(z == 0);
        CHECK(SameRotation(QuatXYZ(x, displayedY, z), locked.q, 1e-12));
    }
}
