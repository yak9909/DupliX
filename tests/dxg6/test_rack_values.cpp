// Plan F4e: the rack's value fields (design 08 "値の欄"): constants, macros, formulas, fields and named values as shown,
// and text typed into a field.
#include <string>

#include "dxg6/edit.h"
#include "dxg6/lang.h"
#include "dxg6/rack2.h"
#include "helpers.h"
#include "test.h"

using namespace dx5;

namespace {

uint32_t TypeId(const Graph& g, const std::string& type, int nth = 0)
{
    for (const Node& n : g.nodes)
        if (n.type == type && nth-- == 0) return n.id;
    return 0;
}

// M2 = 40, M3 = 45
EvalContext Ctx(double time = 0)
{
    EvalContext c = TestCtx();
    c.time = time;
    c.macro = [](int k, double) { return k == 1 ? 40.0 : k == 2 ? 45.0 : 0.0; };
    return c;
}

}  // namespace

TEST(rack_value_constants)
{
    const Graph g = Read("grid(count_x: 3, spacing_x: 12.5) |> rotate(rotation: vec(0, 0, 30), local: true);");
    const uint32_t grid = TypeId(g, "grid"), rot = TypeId(g, "rotate");
    const RackValue c = RackValueOf(g, grid, "count_x", -1, Ctx());
    CHECK(c.text == "3" && c.editable && !c.macro && !c.formula);
    CHECK(RackValueOf(g, grid, "spacing_x", -1, Ctx()).text == "12.5");
    CHECK(RackValueOf(g, rot, "rotation", 2, Ctx()).text == "30");
    CHECK(RackValueOf(g, rot, "rotation", 0, Ctx()).text == "0");
    CHECK(RackValueOf(g, rot, "local", -1, Ctx()).text == "On");
}

TEST(rack_value_macro)
{
    Graph g = Read("grid(spacing_x: 12.5);");
    const uint32_t grid = TypeId(g, "grid");
    CHECK(LinkMacro(g, grid, "spacing_x", false, 1));
    CHECK(RenameMacro(g, false, 1, "Spread"));
    const RackValue v = RackValueOf(g, grid, "spacing_x", -1, Ctx());
    CHECK(v.text == "40" && v.macro == MacroColourCode(false, 2) && v.name == "Spread" && !v.formula);
    Graph f = Read("grid(spacing_x: m2);");
    const RackValue w = RackValueOf(f, TypeId(f, "grid"), "spacing_x", -1, Ctx());
    CHECK(w.text == "40" && w.macro == MacroColourCode(false, 2) && w.name == "M2" && !w.formula);
}

TEST(rack_value_component_macro)
{
    Graph g = Read("grid() |> rotate(rotation: vec(10, 0, 0));");
    const uint32_t rot = TypeId(g, "rotate");
    CHECK(LinkMacro(g, rot, "rotation.z", false, 2));
    const RackValue z = RackValueOf(g, rot, "rotation", 2, Ctx());
    CHECK(z.text == "45" && z.macro == MacroColourCode(false, 3) && z.name == "M3");
    const RackValue x = RackValueOf(g, rot, "rotation", 0, Ctx());
    CHECK(x.text == "10" && !x.macro && x.editable);
}

TEST(rack_value_vec_formula_rows)
{
    const Graph g = Read("grid() |> rotate(rotation: vec(0, 0, m3 * 2));");
    const uint32_t rot = TypeId(g, "rotate");
    const RackValue x = RackValueOf(g, rot, "rotation", 0, Ctx());
    CHECK(x.text == "0" && x.editable && !x.formula);
    const RackValue z = RackValueOf(g, rot, "rotation", 2, Ctx());
    CHECK(z.text == "90" && z.formula && !z.editable && z.macro == MacroColourCode(false, 3));
}

TEST(rack_value_formula_of_macros)
{
    const Graph g = Read("grid(spacing_x: m2 / 2);");
    const RackValue v = RackValueOf(g, TypeId(g, "grid"), "spacing_x", -1, Ctx());
    CHECK(v.text == "20" && v.formula && !v.editable && !v.field && v.macro == MacroColourCode(false, 2));
}

TEST(rack_value_field)
{
    const Graph g = Read("grid() |> fade(opacity: @index * 10);");
    const RackValue v = RackValueOf(g, TypeId(g, "fade"), "opacity", -1, Ctx());
    CHECK(v.field && v.formula && !v.editable && v.text == "\xC6\x92 @index * 10");
}

TEST(rack_value_named)
{
    const Graph g = Read("tilt = 15;\ngrid() |> rotate(rotation: vec(0, 0, tilt));");
    const RackValue z = RackValueOf(g, TypeId(g, "rotate"), "rotation", 2, Ctx());
    CHECK(z.text == "\xC6\x92 tilt" && z.formula && !z.editable);
    const Graph h = Read("half = 50;\ngrid() |> fade(opacity: half);");
    CHECK(RackValueOf(h, TypeId(h, "fade"), "opacity", -1, Ctx()).text == "\xC6\x92 half");
}

TEST(rack_value_at_time)
{
    const Graph g = Read("grid() |> fade(opacity: time * 10);");
    CHECK(RackValueOf(g, TypeId(g, "fade"), "opacity", -1, Ctx(2)).text == "20");
}

TEST(rack_value_level)
{
    const Graph a = Read("grid() |> circle() |> map(level: 2, rotate());");
    CHECK(RackValueOf(a, TypeId(a, "map"), "#level", -1, Ctx()).text == "2");
    const Graph b = Read("grid() |> map(rotate());");
    CHECK(RackValueOf(b, TypeId(b, "map"), "#level", -1, Ctx()).text == "1");
    CHECK(RackValueOf(b, TypeId(b, "grid"), "#level", -1, Ctx()).text.empty());
}

// review F4e I1: an editable field shows every digit (typing it back keeps the value)
TEST(rack_value_editable_digits)
{
    const Graph g = Read("grid(spacing_x: 1234567.5) |> rotate(rotation: vec(0.1234567, 0, 0));");
    CHECK(RackValueOf(g, TypeId(g, "grid"), "spacing_x", -1, Ctx()).text == "1234567.5");
    CHECK(RackValueOf(g, TypeId(g, "rotate"), "rotation", 0, Ctx()).text == "0.1234567");
}

// review F4e I2: a statement's member (p.y) is a named value
TEST(rack_value_named_member)
{
    const Graph g = Read("p = (x: 10, y: 20);\ngrid() |> fade(opacity: p.y);");
    const RackValue v = RackValueOf(g, TypeId(g, "fade"), "opacity", -1, Ctx());
    CHECK(v.text == "\xC6\x92 p.y" && v.formula && !v.editable);
}

// review 2 I1: a field of a group's body that reads the group's parameter shows the formula, not a made-up value
TEST(rack_value_group_parameter)
{
    const Graph g = Read("ring = (n: 6, a: 15) => circle(count: n) |> rotate(rotation: vec(0, 0, a * 2));\nring(n: 6);");
    Graph body;
    RackGroupBody(g, TypeId(g, "ring"), &body);
    const RackValue c = RackValueOf(body, TypeId(body, "circle"), "count", -1, Ctx());
    CHECK(c.text == "\xC6\x92 n" && c.formula && !c.editable);
    const RackValue z = RackValueOf(body, TypeId(body, "rotate"), "rotation", 2, Ctx());
    CHECK(z.text == "\xC6\x92 a * 2" && z.formula && !z.editable);
}

// review 2 I2: a statement written without spaces ("tilt=20") is a named value too
TEST(rack_value_named_unspaced)
{
    Graph g = Read("tilt = 15;\ngrid() |> fade(opacity: tilt);");
    std::string why;
    CHECK(SetFormula(g, TypeId(g, "expr"), "tilt=20", &why));
    CHECK(RackValueOf(g, TypeId(g, "fade"), "opacity", -1, Ctx()).text == "\xC6\x92 tilt");
}

TEST(rack_formula_shown)
{
    Graph g = Read("grid(spacing_x: m2 / 100);");
    const uint32_t grid = TypeId(g, "grid");
    CHECK(RackFormulaShown(g, grid, "spacing_x") == "M2 / 100");
    CHECK(RenameMacro(g, false, 1, "Spread"));
    CHECK(RackFormulaShown(g, grid, "spacing_x") == "Spread / 100");
    Graph w = Read("grid();");
    CHECK(LinkMacro(w, TypeId(w, "grid"), "spacing_x", false, 1));
    CHECK(RenameMacro(w, false, 1, "Spread"));
    CHECK(RackFormulaShown(w, TypeId(w, "grid"), "spacing_x") == "Spread");
    const Graph r = Read("grid() |> rotate(rotation: vec(0, 0, m3 * 2));");
    CHECK(RackFormulaShown(r, TypeId(r, "rotate"), "rotation", 2) == "M3 * 2");
}

// ---- typing into a field (Task 2) ----

TEST(rack_formula_typed_names)
{
    Graph g = Read("grid();");
    CHECK(RenameMacro(g, false, 1, "Spread") && RenameMacro(g, false, 2, "Spread X"));
    CHECK(RackFormulaTyped(g, "Spread X / 2 + Spread") == "m3 / 2 + m2");
    CHECK(RackFormulaTyped(g, "M3 / 100") == "m3 / 100");
    CHECK(RackFormulaTyped(g, "F3M1.x * I2") == "f3m1.x * i2");
    Graph x = Read("grid();");
    CHECK(RenameMacro(x, false, 0, "x"));
    CHECK(RackFormulaTyped(x, "F3M1.x + x") == "f3m1.x + m1");
    CHECK(RackFormulaTyped(x, "0..x") == "0..m1");
    // review 2 I3: an attribute, a named argument and a string keep their words
    Graph y = Read("grid();");
    CHECK(RenameMacro(y, false, 0, "index") && RenameMacro(y, false, 1, "seed") && RenameMacro(y, false, 2, "Spread"));
    CHECK(RackFormulaTyped(y, "@index * index") == "@index * m1");
    CHECK(RackFormulaTyped(y, "random(seed: 3) * seed") == "random(seed: 3) * m2");
    CHECK(RackFormulaTyped(y, "index_table(\"Spread\") + Spread") == "index_table(\"Spread\") + m3");
    CHECK(RackFormulaTyped(y, "seed > 0 ? seed : 1") == "m2 > 0 ? m2 : 1");
    const uint32_t grid = TypeId(g, "grid");
    std::string why;
    CHECK(RackSetValueText(g, grid, "spacing_x", "Spread / 2", &why));
    CHECK(g.Find(grid)->In("spacing_x")->expr == "m2 / 2");
    CHECK(RackFormulaShown(g, grid, "spacing_x") == "Spread / 2");
}

TEST(rack_set_value_number_and_formula)
{
    Graph g = Read("grid();");
    const uint32_t grid = TypeId(g, "grid");
    std::string why;
    CHECK(RackSetValueText(g, grid, "spacing_x", "360 / 12", &why));
    CHECK(g.Find(grid)->In("spacing_x")->expr.empty() && RackValueOf(g, grid, "spacing_x", -1, Ctx()).text == "30");
    CHECK(RackSetValueText(g, grid, "spacing_x", "M2 * 2", &why));
    CHECK(g.Find(grid)->In("spacing_x")->expr == "m2 * 2");
}

TEST(rack_set_value_row)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t rot = TypeId(g, "rotate");
    std::string why;
    CHECK(RackSetValueText(g, rot, "rotation.z", "M3", &why));
    CHECK(InputCode(g, rot, "rotation") == "vec(0, 0, m3)");
    CHECK(RackSetValueText(g, rot, "rotation.x", "10", &why));
    CHECK(InputCode(g, rot, "rotation") == "vec(10, 0, m3)");
    Graph c = Read("grid() |> rotate();");
    CHECK(RackSetValueText(c, TypeId(c, "rotate"), "rotation.y", "20", &why));
    CHECK(InputCode(c, TypeId(c, "rotate"), "rotation") == "vec(0, 20, 0)");
}

// review F4e I3: a formula typed into a row keeps the other rows' macro wires as their macros
TEST(rack_set_value_row_keeps_wired_macro)
{
    Graph g = Read("grid() |> rotate(rotation: vec(10, 0, 0));");
    const uint32_t rot = TypeId(g, "rotate");
    CHECK(LinkMacro(g, rot, "rotation.z", false, 2));
    std::string why;
    CHECK(RackSetValueText(g, rot, "rotation.x", "M2 * 2", &why));
    CHECK(InputCode(g, rot, "rotation") == "vec(m2 * 2, 0, m3)");
    const std::string code = GraphToCode(g);
    CHECK(code.find("vec(m2 * 2, 0, m3)") != std::string::npos);
    const Graph back = Read(code);
    CHECK(GraphToCode(back) == code);
    const RackValue z = RackValueOf(g, rot, "rotation", 2, Ctx());
    CHECK(z.text == "45" && z.macro == MacroColourCode(false, 3));
}

// review F4e (not yet checked): a number typed into a row of a vector wired whole (a Float3 Macro)
TEST(rack_set_value_row_of_wired_vector)
{
    Graph g = Read("grid() |> rotate();");
    const uint32_t rot = TypeId(g, "rotate");
    CHECK(LinkMacroK(g, rot, "rotation", MacroKind::Float3, 0));
    const std::string before = GraphToCode(g);
    CHECK(!RackValueOf(g, rot, "rotation", 0, Ctx()).editable);
    std::string why;
    CHECK(!RackSetValueText(g, rot, "rotation.x", "5", &why) && !why.empty());
    CHECK(GraphToCode(g) == before);
}

// review F4e advisor: a macro's value now is rounded (it is not typed back: typing replaces the wire)
TEST(rack_value_macro_rounded)
{
    Graph g = Read("grid(spacing_x: m1);");
    EvalContext c = Ctx();
    c.macro = [](int, double) { return 1.0 / 3; };
    CHECK(RackValueOf(g, TypeId(g, "grid"), "spacing_x", -1, c).text == "0.333333");
}

// review 2 I4: a row is one number: a Float3 macro or a vec(...) formula is refused
TEST(rack_set_value_row_refuses_three_numbers)
{
    Graph g = Read("grid() |> rotate(rotation: vec(1, 2, 3));");
    const uint32_t rot = TypeId(g, "rotate");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(!RackSetValueText(g, rot, "rotation.x", "F3M1", &why) && !why.empty());
    CHECK(!RackSetValueText(g, rot, "rotation.x", "F3M1 * 2", &why));
    CHECK(!RackSetValueText(g, rot, "rotation.x", "vec(M1, 0, 0)", &why));
    CHECK(GraphToCode(g) == before);
    CHECK(RackSetValueText(g, rot, "rotation.x", "F3M1.y", &why));
    CHECK(InputCode(g, rot, "rotation") == "vec(f3m1.y, 2, 3)");
}

TEST(rack_set_value_level)
{
    Graph g = Read("grid() |> circle() |> map(rotate());");
    const uint32_t map = TypeId(g, "map");
    std::string why;
    CHECK(RackSetValueText(g, map, "#level", "2", &why));
    CHECK(g.Find(map)->level == "2" && GraphToCode(g).find("level: 2") != std::string::npos);
    CHECK(RackSetValueText(g, map, "#level", "leaves", &why) && g.Find(map)->level == "leaves");
    CHECK(!RackSetValueText(g, map, "#level", "0", &why) && !RackSetValueText(g, map, "#level", "a", &why));
    CHECK(g.Find(map)->level == "leaves");
}

TEST(rack_set_value_refuses)
{
    Graph g = Read("grid(count_x: 3);");
    const uint32_t grid = TypeId(g, "grid");
    const std::string before = GraphToCode(g);
    std::string why;
    CHECK(!RackSetValueText(g, grid, "count_x", "@index", &why) && !why.empty());
    CHECK(!RackSetValueText(g, grid, "count_x", "spread * 2", &why));
    CHECK(!RackSetValueText(g, grid, "count_x", "(", &why));
    CHECK(GraphToCode(g) == before);
}
